#pragma once
#include <windows.h>
#include <psapi.h>
#include <gdiplus.h>
#include <array>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <memory>
#pragma comment(lib,"gdiplus.lib")
#pragma comment(lib,"psapi.lib")

// Read-only metrics for the single-desktop host. No Rainmeter binary or scripts.
namespace SystemMonitor {
inline int percentage(unsigned long long used,unsigned long long total){
    if(!total)return -1;
    return static_cast<int>(100.0*static_cast<double>((used>total)?total:used)/total+0.5);
}
struct Times {unsigned long long idle=0,kernel=0,user=0;};
inline int cpuPercentage(Times before,Times after){
    if(after.idle<before.idle||after.kernel<before.kernel||after.user<before.user)return -1;
    auto total=(after.kernel-before.kernel)+(after.user-before.user),idle=after.idle-before.idle;
    return idle>total?-1:percentage(total-idle,total);
}
inline unsigned long long ticks(FILETIME t){return (static_cast<unsigned long long>(t.dwHighDateTime)<<32)|t.dwLowDateTime;}
struct Snapshot {
    int cpu=-1,ram=-1,commit=-1,usedC=-1,usedD=-1;
    unsigned samples=0;
    std::array<int,57> history;
    Snapshot(){history.fill(-1);}
};
inline int diskUsage(unsigned long long total,unsigned long long free){
    return free>total?-1:percentage(total-free,total);
}
inline int driveUsed(LPCWSTR drive){
    // Never probe disconnected network shares or removable media on refresh.
    if(GetDriveTypeW(drive)!=DRIVE_FIXED)return -1;
    ULARGE_INTEGER total={},free={};
    return GetDiskFreeSpaceExW(drive,nullptr,&total,&free)?diskUsage(total.QuadPart,free.QuadPart):-1;
}
class Sampler {
    std::mutex lock;std::condition_variable wake;std::thread thread;bool stopping=false;
    Snapshot latest;
public:
    ~Sampler(){stop();}
    Snapshot state(){std::lock_guard<std::mutex> guard(lock);return latest;}
    void start(){
        if(thread.joinable())return;
        stopping=false;latest=Snapshot{};
        thread=std::thread([this]{
            Times previous={};bool havePrevious=false;unsigned sample=0;int c=-1,d=-1;
            for(;;){
                FILETIME idle={},kernel={},user={};int cpu=-1;
                if(GetSystemTimes(&idle,&kernel,&user)){
                    Times current={ticks(idle),ticks(kernel),ticks(user)};
                    if(havePrevious)cpu=cpuPercentage(previous,current);
                    previous=current;havePrevious=true;
                }else havePrevious=false;
                PERFORMANCE_INFORMATION info={sizeof(info)};
                bool memory=GetPerformanceInfo(&info,sizeof(info))!=FALSE;
                if(sample%30==0){c=driveUsed(L"C:\\");d=driveUsed(L"D:\\");}
                std::unique_lock<std::mutex> guard(lock);
                if(stopping)break;
                latest.cpu=cpu;
                latest.ram=memory?percentage(info.PhysicalTotal-info.PhysicalAvailable,info.PhysicalTotal):-1;
                latest.commit=memory?percentage(info.CommitTotal,info.CommitLimit):-1;
                latest.usedC=c;latest.usedD=d;latest.samples=++sample;
                for(size_t i=1;i<latest.history.size();++i)latest.history[i-1]=latest.history[i];
                latest.history.back()=cpu;
                if(wake.wait_for(guard,std::chrono::seconds(1),[this]{return stopping;}))break;
            }
        });
    }
    void stop(){
        {std::lock_guard<std::mutex> guard(lock);stopping=true;}wake.notify_all();
        if(thread.joinable()){CancelSynchronousIo(thread.native_handle());thread.join();}
    }
};
inline void paint(Gdiplus::Graphics& g,const Snapshot& state,Gdiplus::Image* ram,Gdiplus::Image* disk,float scale){
    using namespace Gdiplus;
    g.Clear(Color(0,0,0,0));g.ScaleTransform(scale,scale);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    Pen line(Color(255,0,198,255),1.0f);
    for(size_t i=1;i<state.history.size();++i){
        int a=state.history[i-1],b=state.history[i];
        if(a>=0&&b>=0)g.DrawLine(&line,23.0f+static_cast<float>(i),22.0f-a*0.12f,24.0f+static_cast<float>(i),22.0f-b*0.12f);
    }
    g.SetSmoothingMode(SmoothingModeNone);g.SetInterpolationMode(InterpolationModeNearestNeighbor);g.SetPixelOffsetMode(PixelOffsetModeHalf);
    auto bar=[&](Image* image,int percent,float x,float y,float height){
        if(!image||percent<=0)return;
        float width=37.0f*percent/100;
        g.DrawImage(image,RectF(x,y,width,height),0,0,image->GetWidth()*percent/100.0f,static_cast<float>(image->GetHeight()),UnitPixel);
    };
    bar(ram,state.ram,131,15,8);bar(ram,state.commit,222,15,8);
    bar(disk,state.usedC,296,13,2);bar(disk,state.usedD,296,20,2);
    // Rainmeter's original 7-point Tahoma = 9 1/3 pixels at 96 DPI.
    Font font(L"Tahoma",7.0f*96/72,FontStyleRegular,UnitPixel);
    SolidBrush cyan(Color(255,0,198,255));g.SetTextRenderingHint(TextRenderingHintSingleBitPerPixelGridFit);
    auto text=[&](int value,float x){wchar_t valueText[16];if(value<0)wcscpy_s(valueText,L"--");else swprintf_s(valueText,L"%d%%",value);
        g.DrawString(valueText,-1,&font,PointF(x,14),StringFormat::GenericTypographic(),&cyan);};
    text(state.cpu,81);text(state.ram,168);text(state.commit,259);
    // A missing fixed drive must not look like a disk with zero usage.
    if(state.usedC<0)g.DrawLine(&line,309.0f,14.0f,317.0f,14.0f);
    if(state.usedD<0)g.DrawLine(&line,309.0f,21.0f,317.0f,21.0f);
}
class Panel {
    HWND window=nullptr;ULONG_PTR graphicsToken=0;Sampler sampler;
    std::unique_ptr<Gdiplus::Image> ram,disk;unsigned lastSample=0;UINT lastDpi=0;
    static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){
        if(m==WM_NCHITTEST)return HTTRANSPARENT;
        if(m==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
        return DefWindowProcW(h,m,w,l);
    }
public:
    ~Panel(){stop();}
    HWND handle()const{return window;}
    bool start(LPCWSTR ramPath,LPCWSTR diskPath){
        Gdiplus::GdiplusStartupInput input;
        if(Gdiplus::GdiplusStartup(&graphicsToken,&input,nullptr)!=Gdiplus::Ok)return false;
        ram.reset(Gdiplus::Image::FromFile(ramPath));disk.reset(Gdiplus::Image::FromFile(diskPath));
        if(!ram||!disk||ram->GetLastStatus()!=Gdiplus::Ok||disk->GetLastStatus()!=Gdiplus::Ok){stop();return false;}
        WNDCLASSW wc={};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=proc;wc.lpszClassName=L"LiteStepSystemMonitor";
        if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS){stop();return false;}
        window=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,wc.lpszClassName,L"LiteStep system monitor",WS_POPUP,0,0,1,1,nullptr,nullptr,wc.hInstance,nullptr);
        if(!window){stop();return false;}sampler.start();return true;
    }
    bool sync(HWND taskbar,bool visible){
        if(!window)return false;
        if(!visible||!IsWindow(taskbar)){ShowWindow(window,SW_HIDE);return false;}
        UINT dpi=GetDpiForWindow(taskbar);if(!dpi)dpi=96;
        RECT bounds={};GetWindowRect(taskbar,&bounds);
        int left= bounds.right-MulDiv(532,dpi,96),width=MulDiv(352,dpi,96),height=MulDiv(29,dpi,96);
        // Very narrow taskbars cannot fit the authored strip without overlap.
        if(left<bounds.left+MulDiv(234,dpi,96)){ShowWindow(window,SW_HIDE);return false;}
        Snapshot value=sampler.state();
        if(value.samples!=lastSample||dpi!=lastDpi){
            HDC dc=CreateCompatibleDC(nullptr);BITMAPINFO info={};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
            void* pixels=nullptr;HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
            if(dc&&bitmap){
                HGDIOBJ old=SelectObject(dc,bitmap);
                {
                    Gdiplus::Bitmap surface(width,height,width*4,PixelFormat32bppPARGB,static_cast<BYTE*>(pixels));
                    Gdiplus::Graphics g(&surface);paint(g,value,ram.get(),disk.get(),dpi/96.0f);g.Flush(Gdiplus::FlushIntentionSync);
                }
                POINT position={left,bounds.top},origin={0,0};SIZE size={width,height};BLENDFUNCTION blend={AC_SRC_OVER,0,255,AC_SRC_ALPHA};
                if(UpdateLayeredWindow(window,nullptr,&position,&size,dc,&origin,0,&blend,ULW_ALPHA)){
                    lastSample=value.samples;lastDpi=dpi;
                    SetPropW(window,L"LiteStep.CPU",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(value.cpu+1)));
                    SetPropW(window,L"LiteStep.RAM",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(value.ram+1)));
                    SetPropW(window,L"LiteStep.DiskUsedC",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(value.usedC+1)));
                    SetPropW(window,L"LiteStep.DiskUsedD",reinterpret_cast<HANDLE>(static_cast<INT_PTR>(value.usedD+1)));
                    SetPropW(window,L"LiteStep.MonitorSamples",reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(value.samples)));
                }
                SelectObject(dc,old);
            }
            if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);
        }
        SetWindowPos(window,nullptr,left,bounds.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        return lastDpi!=0;
    }
    void stop(){
        sampler.stop();if(window){DestroyWindow(window);window=nullptr;}
        ram.reset();disk.reset();if(graphicsToken){Gdiplus::GdiplusShutdown(graphicsToken);graphicsToken=0;}
        lastSample=0;lastDpi=0;
    }
};
}
