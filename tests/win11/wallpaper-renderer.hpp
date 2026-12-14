#pragma once
#include "../../utility/wallpaper-state.hpp"
#include <gdiplus.h>
#include <memory>
#include <atomic>
#include <thread>
#include <chrono>
#pragma comment(lib,"gdiplus.lib")
namespace WallpaperRender {
struct ImagePlacement {double x,y,width,height;};
inline ImagePlacement placement(int iw,int ih,int width,int height,int fit){
    double w=iw,h=ih;
    if(fit==2){w=width;h=height;}
    else if(fit==3||fit==4||fit==5){double x=double(width)/iw,y=double(height)/ih,scale=fit==3?(std::min)(x,y):(std::max)(x,y);w*=scale;h*=scale;}
    return {(width-w)/2,(height-h)/2,w,h};
}
struct Request {
    WallpaperState::State state;std::vector<WallpaperState::Monitor> monitors;
    std::wstring fallback,overridePicture,output;int fallbackFit=4,overrideFit=4;
    COLORREF color=0;RECT bounds={};
};
struct Layer {std::wstring path; RECT rect; int fit;};
inline std::vector<Layer> layers(const Request& r){
    std::vector<Layer> result;
    auto add=[&](const std::wstring& path,RECT rect,int fit){result.push_back({path,rect,fit});};
    std::vector<std::wstring> slides;
    if(r.overridePicture.empty()&&r.state.enabled&&r.state.slideshow)
        slides=WallpaperState::sequence(WallpaperState::images(r.state.sources),r.state);
    bool override=!r.overridePicture.empty();
    bool span=(override?r.overrideFit:r.fallbackFit)==5&&(override||r.state.pictures.empty())&&r.state.fits.empty();
    if(span){auto path=override?r.overridePicture:!r.state.enabled?L"":r.state.slideshow?(slides.empty()?L"":slides[WallpaperState::slideIndex(slides.size(),r.state.advance)]):r.fallback;add(path,r.bounds,5);}
    else for(size_t i=0;i<r.monitors.size();++i){auto& m=r.monitors[i];auto path=override?r.overridePicture:WallpaperState::picture(r.state,m.id,r.fallback);
        if(!override&&r.state.enabled&&r.state.slideshow)path=slides.empty()?L"":slides[WallpaperState::slideIndex(slides.size(),WallpaperState::slideStep(r.state,m.id,i))];
        add(path,m.rect,override?r.overrideFit:WallpaperState::fit(r.state,m.id,r.fallbackFit));
    }
    return result;
}
// Compare only the files actually selected for the current frame. Even a
// network directory scan for a slideshow happens on the worker thread.
inline std::wstring fileStamp(const std::wstring& path){
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if(path.empty()||!GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&data))return {};
    auto stamp=[](DWORD high,DWORD low){return std::to_wstring((ULONGLONG(high)<<32)|low);};
    return stamp(data.ftCreationTime.dwHighDateTime,data.ftCreationTime.dwLowDateTime)+L":"+
           stamp(data.ftLastWriteTime.dwHighDateTime,data.ftLastWriteTime.dwLowDateTime)+L":"+
           stamp(data.nFileSizeHigh,data.nFileSizeLow);
}
inline bool paint(const Request& r,const std::vector<Layer>& selected,std::wstring& error){
    const int width=r.bounds.right-r.bounds.left,height=r.bounds.bottom-r.bounds.top;
    if(width<=0||height<=0||static_cast<unsigned long long>(width)*height>64ULL*1024*1024){error=L"Desktop dimensions exceed the wallpaper limit.";return false;}
    ULONG_PTR token=0;Gdiplus::GdiplusStartupInput start;if(Gdiplus::GdiplusStartup(&token,&start,nullptr)!=Gdiplus::Ok)return false;
    bool ok=false;
    {
        Gdiplus::Bitmap canvas(width,height,PixelFormat32bppARGB);Gdiplus::Graphics g(&canvas);
        g.Clear(Gdiplus::Color(255,GetRValue(r.color),GetGValue(r.color),GetBValue(r.color)));
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        std::map<std::wstring,std::unique_ptr<Gdiplus::Bitmap>> decoded;
        auto draw=[&](const std::wstring& path,const RECT& rect,int fit){
            if(path.empty())return;
            auto& image=decoded[path];if(!image)image.reset(Gdiplus::Bitmap::FromFile(path.c_str()));
            if(!image||image->GetLastStatus()!=Gdiplus::Ok||!image->GetWidth()||!image->GetHeight()){error=L"An image could not be read; its monitor shows the background color.";return;}
            int w=rect.right-rect.left,h=rect.bottom-rect.top,x=rect.left-r.bounds.left,y=rect.top-r.bounds.top;
            auto saved=g.Save();g.SetClip(Gdiplus::Rect(x,y,w,h));
            if(fit==1){for(int dy=0;dy<h;dy+=image->GetHeight())for(int dx=0;dx<w;dx+=image->GetWidth())g.DrawImage(image.get(),x+dx,y+dy,image->GetWidth(),image->GetHeight());}
            else{auto p=placement(image->GetWidth(),image->GetHeight(),w,h,fit);g.DrawImage(image.get(),Gdiplus::RectF(float(x+p.x),float(y+p.y),float(p.width),float(p.height)),0,0,float(image->GetWidth()),float(image->GetHeight()),Gdiplus::UnitPixel);}
            g.Restore(saved);
        };
        for(auto& layer:selected)draw(layer.path,layer.rect,layer.fit);
        UINT bytes=0,count=0;Gdiplus::GetImageEncodersSize(&count,&bytes);std::vector<BYTE> codecs(bytes);auto enc=reinterpret_cast<Gdiplus::ImageCodecInfo*>(codecs.data());
        if(bytes&&Gdiplus::GetImageEncoders(count,bytes,enc)==Gdiplus::Ok)for(UINT i=0;i<count;++i)if(!wcscmp(enc[i].MimeType,L"image/bmp")){ok=canvas.Save(r.output.c_str(),&enc[i].Clsid)==Gdiplus::Ok;break;}
    }
    Gdiplus::GdiplusShutdown(token);return ok;
}
inline bool render(const Request& r,std::wstring& error){return paint(r,layers(r),error);}

class Composer {
    struct Frame {std::wstring policy,sourceStamp,path,outputStamp;};
    struct Job {
        Request request;
        std::wstring key,error;
        Frame previous,frame;
        bool ok=false,unchanged=false;
        std::atomic<bool> done{false};
        void run(){
            auto selected=layers(request);
            for(auto& layer:selected){
                frame.sourceStamp+=std::to_wstring(layer.path.size())+L":"+layer.path+L":"+fileStamp(layer.path)+L";";
            }
            if(previous.policy==frame.policy&&previous.sourceStamp==frame.sourceStamp&&
               !previous.outputStamp.empty()&&fileStamp(previous.path)==previous.outputStamp){
                unchanged=ok=true;
                return;
            }
            if(!paint(request,selected,error))return;
            frame.path=request.output;
            // A transient decode failure should be retried at the next check.
            if(error.empty())frame.outputStamp=fileStamp(frame.path);
            ok=true;
        }
    };
    Frame current;
    std::shared_ptr<Job> job;
    std::wstring accepted,slideSettings;
    ULONGLONG nextSlide=0,nextRefresh=0,retryAt=0;
public:
    std::wstring image,error;
    unsigned generation=0;
    bool pending()const{return !!job;}
    void compose(Request r,const std::wstring& folder,ULONGLONG now){
        auto settings=r.state;settings.advance=0;
        auto field=[](const std::wstring& text){return std::to_wstring(text.size())+L":"+text;};
        auto policy=field(WallpaperState::encode(settings))+field(folder)+field(r.fallback)+field(r.overridePicture)
            +L":"+std::to_wstring(r.fallbackFit)+L":"+std::to_wstring(r.color)+L":"+std::to_wstring(r.overrideFit);
        bool first=true;
        for(auto& m:r.monitors){
            if(first){r.bounds=m.rect;first=false;}else UnionRect(&r.bounds,&r.bounds,&m.rect);
            policy+=L"|"+field(m.id)+L":"+std::to_wstring(m.rect.left)+L","+std::to_wstring(m.rect.top)+L","+std::to_wstring(m.rect.right)+L","+std::to_wstring(m.rect.bottom);
        }
        auto key=policy+L"/"+std::to_wstring(r.state.advance);
        if(job&&job->done){
            // Accept a completed slide even if the next is due. Never publish
            // a result from an obsolete display, workspace or wallpaper policy.
            if(job->frame.policy==policy){
                error=job->error;
                if(job->ok){
                    if(!job->unchanged){current=std::move(job->frame);image=current.path;++generation;}
                    accepted=job->key;nextRefresh=now+60000;retryAt=0;
                }else retryAt=now+5000;
            }
            job.reset();
        }
        if(job||(key==accepted&&now<nextRefresh)||now<retryAt)return;
        // Never overwrite the displayed cache file, including after stale jobs.
        auto firstPath=folder+L"\\wallpaper-1.bmp";
        r.output=image==firstPath?folder+L"\\wallpaper-0.bmp":firstPath;
        auto work=std::make_shared<Job>();work->request=std::move(r);work->key=key;
        work->previous=current;work->frame.policy=std::move(policy);
        std::thread([work,folder]{
            try{CreateDirectoryW(folder.c_str(),nullptr);work->run();}
            catch(...){work->error=L"Wallpaper could not be rendered.";}
            work->done=true;
        }).detach();
        job=work;
    }
    void tick(const std::wstring& overridePicture,int overrideFit,const std::wstring& folder,bool runSlideshow){
        auto state=WallpaperState::current();auto now=GetTickCount64();
        auto settings=state;settings.advance=0;auto settingsKey=WallpaperState::encode(settings);
        if(settingsKey!=slideSettings){slideSettings=settingsKey;nextSlide=0;}
        if(runSlideshow&&state.slideshow&&state.enabled&&overridePicture.empty()){
            if(!nextSlide)nextSlide=now+state.interval;
            if(now>=nextSlide){WallpaperState::update([](WallpaperState::State& s)->HRESULT{++s.advance;return S_OK;});state=WallpaperState::current();nextSlide=now+state.interval;}
        }else nextSlide=0;
        Request r;r.state=state;r.monitors=WallpaperState::monitors();r.fallback=WallpaperState::windowsPicture();r.fallbackFit=WallpaperState::windowsFit();r.color=WallpaperState::windowsColor();r.overridePicture=overridePicture;r.overrideFit=overrideFit;
        compose(std::move(r),folder,now);
    }
};
}
