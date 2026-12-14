#pragma once
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <functiondiscoverykeys_devpkey.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Control.h>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <deque>
#include <chrono>
#include "microsoft-media-player.hpp"
#pragma comment(lib,"oleaut32.lib")
#pragma comment(lib,"user32.lib")

namespace DesktopAudioMedia {
enum class Action { Read, VolumeUp, VolumeDown, Mute, Previous, Stop, Pause, Play, Next, TogglePause };
struct State { int volume=-1; bool muted=false; unsigned completed=0; bool succeeded=true; std::wstring output; };
inline float volumeScalar(int percent){return (std::max)(0,(std::min)(100,percent))/100.0f;}
inline winrt::com_ptr<IAudioEndpointVolume> endpoint(std::wstring* name=nullptr) {
    auto devices=winrt::create_instance<IMMDeviceEnumerator>(__uuidof(MMDeviceEnumerator));
    winrt::com_ptr<IMMDevice> device;
    winrt::check_hresult(devices->GetDefaultAudioEndpoint(eRender,eMultimedia,device.put()));
    if(name){
        *name=L"Default output";winrt::com_ptr<IPropertyStore> properties;
        if(SUCCEEDED(device->OpenPropertyStore(STGM_READ,properties.put()))){
            PROPVARIANT value={};if(SUCCEEDED(properties->GetValue(PKEY_Device_FriendlyName,&value))&&value.vt==VT_LPWSTR&&value.pwszVal)*name=value.pwszVal;
            PropVariantClear(&value);
        }
    }
    winrt::com_ptr<IAudioEndpointVolume> volume;
    winrt::check_hresult(device->Activate(__uuidof(IAudioEndpointVolume),CLSCTX_ALL,nullptr,volume.put_void()));
    return volume;
}
inline float changedVolume(float volume,Action action) {
    float next=volume+(action==Action::VolumeUp?0.05f:-0.05f);
    return next<0?0:next>1?1:next;
}
inline void changeVolume(Action action) {
    auto volume=endpoint();
    if(action==Action::Mute){BOOL muted=FALSE;winrt::check_hresult(volume->GetMute(&muted));winrt::check_hresult(volume->SetMute(!muted,nullptr));}
    else {float level=0;winrt::check_hresult(volume->GetMasterVolumeLevelScalar(&level));winrt::check_hresult(volume->SetMasterVolumeLevelScalar(changedVolume(level,action),nullptr));}
}
template<typename T> auto boundedResult(T operation) {
    if(operation.wait_for(std::chrono::milliseconds(1500))!=winrt::Windows::Foundation::AsyncStatus::Completed){
        operation.Cancel();throw winrt::hresult_error(HRESULT_FROM_WIN32(ERROR_TIMEOUT));
    }
    return operation.GetResults();
}
template<typename Session> bool mediaSession(Session session,Action action) {
    if(!session)return false;
    auto controls=session.GetPlaybackInfo().Controls();
    switch(action){
    case Action::Previous:return controls.IsPreviousEnabled()&&boundedResult(session.TrySkipPreviousAsync());
    case Action::Stop:return controls.IsStopEnabled()&&boundedResult(session.TryStopAsync());
    case Action::Pause:return controls.IsPauseEnabled()&&boundedResult(session.TryPauseAsync());
    case Action::Play:return controls.IsPlayEnabled()&&boundedResult(session.TryPlayAsync());
    case Action::Next:return controls.IsNextEnabled()&&boundedResult(session.TrySkipNextAsync());
    case Action::TogglePause:return controls.IsPlayPauseToggleEnabled()&&boundedResult(session.TryTogglePlayPauseAsync());
    default:return false;
    }
}
template<typename Session> bool stopAtStart(Session& session){
    using namespace winrt::Windows::Media::Control;
    auto playback=session.GetPlaybackInfo();
    auto controls=playback.Controls();
    auto timeline=session.GetTimelineProperties();
    auto start=timeline.StartTime();
    if(!controls.IsPlaybackPositionEnabled()||timeline.EndTime()<=start||
       start<timeline.MinSeekTime()||start>timeline.MaxSeekTime())return false;
    auto status=playback.PlaybackStatus();
    if(status==GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing){
        if(!controls.IsPauseEnabled()||!boundedResult(session.TryPauseAsync()))return false;
        // Media Player can acknowledge Pause before it commits the paused playhead.
        auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(800);
        while(session.GetPlaybackInfo().PlaybackStatus()==GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing &&
              std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }else if(status!=GlobalSystemMediaTransportControlsSessionPlaybackStatus::Paused &&
             status!=GlobalSystemMediaTransportControlsSessionPlaybackStatus::Stopped)return false;
    auto current=session.GetPlaybackInfo().PlaybackStatus();
    if(current!=GlobalSystemMediaTransportControlsSessionPlaybackStatus::Paused &&
       current!=GlobalSystemMediaTransportControlsSessionPlaybackStatus::Stopped)return false;
    // Its published Position can retain the previous pause point until Play.
    return boundedResult(session.TryChangePlaybackPositionAsync(start.count()));
}
inline bool media(Action action) {
    using namespace winrt::Windows::Media::Control;
    auto manager=boundedResult(GlobalSystemMediaTransportControlsSessionManager::RequestAsync());
    auto session=manager.GetCurrentSession();
    if(session && !_wcsicmp(session.SourceAppUserModelId().c_str(),MicrosoftMediaPlayer::appId)){
        if(action==Action::Next||action==Action::Previous){
            MicrosoftMediaPlayer::ButtonResult result=MicrosoftMediaPlayer::ButtonResult::Unavailable;
            try{result=MicrosoftMediaPlayer::trackButton(action==Action::Next);}catch(const winrt::hresult_error&){}
            if(result!=MicrosoftMediaPlayer::ButtonResult::Unavailable)return result==MicrosoftMediaPlayer::ButtonResult::Invoked;
        }else if(action==Action::Stop&&!session.GetPlaybackInfo().Controls().IsStopEnabled()){
            return stopAtStart(session);
        }
    }
    return mediaSession(session,action);
}
// The UI never waits on an audio device or a media application. Reacquiring the
// endpoint each poll also handles unplugged devices and default-output changes.
class Worker {
    std::mutex mutex;std::condition_variable wake;std::deque<Action> queue;
    std::thread thread;bool stopping=false;State current;int pendingVolume=-1;
    void run() {
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            for(;;){
                Action action=Action::Read;State next;int requestedVolume=-1;
                {std::unique_lock<std::mutex> lock(mutex);if(stopping)break;
                    next=current;requestedVolume=pendingVolume;pendingVolume=-1;if(!queue.empty()){action=queue.front();queue.pop_front();}}
                if(requestedVolume>=0){
                    next.succeeded=false;
                    try{winrt::check_hresult(endpoint()->SetMasterVolumeLevelScalar(volumeScalar(requestedVolume),nullptr));next.succeeded=true;}catch(...){}
                    ++next.completed;
                }
                if(action!=Action::Read){
                    next.succeeded=false;
                    try {if(action<=Action::Mute){changeVolume(action);next.succeeded=true;}else next.succeeded=media(action);}catch(...){}
                    ++next.completed;
                }
                try {auto volume=endpoint(&next.output);float level=0;BOOL muted=FALSE;
                    winrt::check_hresult(volume->GetMasterVolumeLevelScalar(&level));winrt::check_hresult(volume->GetMute(&muted));
                    next.volume=static_cast<int>(level*100+0.5f);next.muted=muted!=FALSE;
                }catch(...){next.volume=-1;next.muted=false;next.output=L"No audio output available";}
                {std::unique_lock<std::mutex> lock(mutex);current=next;
                    wake.wait_for(lock,std::chrono::milliseconds(500),[this]{return stopping||!queue.empty()||pendingVolume>=0;});}
            }
            winrt::uninit_apartment();
        }catch(...){std::lock_guard<std::mutex> lock(mutex);current.volume=-1;current.succeeded=false;}
    }
public:
    ~Worker(){stop();}
    void start(){if(!thread.joinable()){stopping=false;thread=std::thread([this]{run();});}}
    void stop(){{std::lock_guard<std::mutex> lock(mutex);stopping=true;queue.clear();pendingVolume=-1;}wake.notify_one();if(thread.joinable())thread.join();}
    bool setVolume(int percent){
        {std::lock_guard<std::mutex> lock(mutex);if(stopping)return false;pendingVolume=(std::max)(0,(std::min)(100,percent));}
        wake.notify_one();return true;
    }
    bool submit(Action action){
        // Knobs can deliver many ticks in one message-pump turn. Keep those
        // bounded but leave room for a burst; retain the smaller transport
        // backlog because a slow player must not accumulate minutes of skips.
        {std::lock_guard<std::mutex> lock(mutex);
            const size_t limit=(action==Action::VolumeUp||action==Action::VolumeDown)?128:8;
            if(stopping||queue.size()>=limit)return false;
            queue.push_back(action);
        }
        wake.notify_one();return true;
    }
    State state(){std::lock_guard<std::mutex> lock(mutex);return current;}
};
}
