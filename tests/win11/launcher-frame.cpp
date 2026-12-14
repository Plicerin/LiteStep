// Cooperative bridge for the launcher's own WinForms WndProc. No hook,
// foreign subclass, popup overlay, worker, or DLL injection.
#include "lifecycle-decoration-prototype/frame.hpp"
#include <new>
extern "C" IMAGE_DOS_HEADER __ImageBase;
struct LauncherFrame {
 DWORD thread=GetCurrentThreadId();HWND window;ULONG_PTR graphics=0;
 SlateLocal::Frame frame;
 HICON mark=nullptr;
 int markSize=0;
 HICON titleMark(){
  const int size=frame.px(24);
  if(size!=markSize){
   if(mark)DestroyIcon(mark);
   mark=static_cast<HICON>(LoadImageW(reinterpret_cast<HMODULE>(&__ImageBase),MAKEINTRESOURCEW(101),IMAGE_ICON,size,size,LR_DEFAULTCOLOR));
   markSize=size;
  }
  return mark;
 }
 explicit LauncherFrame(HWND w):window(w){}
 ~LauncherFrame(){if(mark)DestroyIcon(mark);if(graphics)Gdiplus::GdiplusShutdown(graphics);}
 bool own()const{return thread==GetCurrentThreadId();}
};
#define API extern "C" __declspec(dllexport)
API LauncherFrame* __cdecl SlateFrameCreate(HWND window){
 DWORD process=0;if(GetWindowThreadProcessId(window,&process)!=GetCurrentThreadId()||process!=GetCurrentProcessId())return nullptr;
 auto context=new(std::nothrow) LauncherFrame(window);if(!context)return nullptr;
 Gdiplus::GdiplusStartupInput input;
 if(Gdiplus::GdiplusStartup(&context->graphics,&input,nullptr)!=Gdiplus::Ok){delete context;return nullptr;}
 return context;
}
API int __cdecl SlateFrameAttach(LauncherFrame* c){return c&&c->own()&&c->frame.attach(c->window);}
API int __cdecl SlateFrameDispatch(LauncherFrame* c,UINT message,WPARAM a,LPARAM b,LRESULT* result){return c&&c->own()&&result&&c->frame.handle(c->window,message,a,b,*result);}
API void __cdecl SlateFramePaint(LauncherFrame* c,HDC dc){if(c&&c->own())c->frame.paint(dc,c->window,false,c->titleMark());}
API void __cdecl SlateFrameLayout(LauncherFrame* c){if(c&&c->own())c->frame.layout();}
API int __cdecl SlateFrameContent(LauncherFrame* c,RECT* rect){if(!c||!c->own()||!rect)return 0;*rect=c->frame.contentRect(c->window);return 1;}
API int __cdecl SlateFrameMoving(LauncherFrame* c){return c&&c->own()&&c->frame.moving();}
API int __cdecl SlateFrameAttached(LauncherFrame* c){return c&&c->own()&&c->frame.attached();}
API int __cdecl SlateFrameRelease(LauncherFrame* c){
 if(!c)return 1;if(!c->own()||!c->frame.detach())return 0;
 // detach/destroy must finish before unloading renderer resources.
 delete c;return 1;
}
