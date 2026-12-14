#include "frame.hpp"
#include <gdiplus.h>
#include <cstdio>
#include <string>
#include <vector>
#include <stdexcept>
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
using SlateLocal::Frame;
constexpr wchar_t hostClass[]=L"LiteStepCooperativeFramePrototype";

struct Host {
 Frame frame;HWND window=nullptr,edit=nullptr,apply=nullptr,restore=nullptr;HFONT font=nullptr;HBRUSH body=nullptr;
 explicit Host(SlateLocal::Platform* platform=nullptr,COLORREF border=DWMWA_COLOR_DEFAULT):frame(platform,border){}
 unsigned paints=0;
 ~Host(){if(window&&IsWindow(window))DestroyWindow(window);if(font)DeleteObject(font);if(body)DeleteObject(body);}
 int px(int v)const{return MulDiv(v,GetDpiForWindow(window),96);}
 void refreshFont(){auto next=CreateFontW(-px(14),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");if(!next)return;auto previous=font;font=next;for(auto child:{apply,restore,edit})if(child)SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);if(previous)DeleteObject(previous);}
 void layout(){if(!edit)return;auto r=frame.contentRect(window);int pad=px(24),height=px(33);
  SlateLocal::ChildLayout batch;frame.queueLayout(batch);
  batch.add(apply,{r.left+pad,r.top+px(107),r.left+pad+px(160),r.top+px(107)+height});
  batch.add(restore,{r.left+pad+px(174),r.top+px(107),r.left+pad+px(359),r.top+px(107)+height});
  batch.add(edit,{r.left+pad,r.top+px(159),r.left+pad+(std::max)(px(100),int(r.right-r.left-2*pad)),r.top+px(159)+(std::max)(px(30),int(r.bottom-r.top-px(183)))});
  batch.commit();if(bool(IsWindowEnabled(apply))==frame.hasState())EnableWindow(apply,!frame.hasState());if(bool(IsWindowEnabled(restore))!=frame.hasState())EnableWindow(restore,frame.hasState());
  // All geometry is final before repainting. Include the edit's native border
  // and scrollbar, which SWP_NOREDRAW intentionally left pending.
  RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
  RedrawWindow(edit,nullptr,nullptr,RDW_INVALIDATE|RDW_FRAME);
 }
 void paint(HDC dc){RECT full{};GetClientRect(window,&full);SlateLocal::fill(dc,full,RGB(24,32,42));auto r=frame.contentRect(window);auto old=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(231,240,247));
  RECT text{r.left+px(24),r.top+px(22),r.right-px(24),r.top+px(50)};DrawTextW(dc,L"SLATE window frame",-1,&text,DT_SINGLELINE|DT_NOPREFIX);
  SetTextColor(dc,RGB(167,186,203));text.top=r.top+px(55);text.bottom=r.top+px(96);
  DrawTextW(dc,frame.attached()?L"Drag or resize this window. Its frame and controls belong to this application.\nUse Restore Windows frame to check that the original frame returns.":L"The Windows frame is restored. The document below is unchanged.\nUse Apply SLATE frame to attach the prototype again.",-1,&text,DT_WORDBREAK|DT_NOPREFIX);
  SelectObject(dc,old);frame.paint(dc,window);
 }
};
static LRESULT CALLBACK hostProc(HWND w,UINT m,WPARAM a,LPARAM b){
 auto h=reinterpret_cast<Host*>(GetWindowLongPtrW(w,GWLP_USERDATA));
 if(m==WM_NCCREATE){h=static_cast<Host*>(reinterpret_cast<CREATESTRUCTW*>(b)->lpCreateParams);h->window=w;SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(h));}
 if(!h)return DefWindowProcW(w,m,a,b);
 if(m==WM_CREATE){
  h->body=CreateSolidBrush(RGB(16,23,31));h->font=CreateFontW(-h->px(14),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
  h->apply=CreateWindowW(L"BUTTON",L"Apply SLATE frame",WS_CHILD|WS_VISIBLE|WS_TABSTOP,0,0,1,1,w,reinterpret_cast<HMENU>(101),GetModuleHandleW(nullptr),nullptr);
  h->restore=CreateWindowW(L"BUTTON",L"Restore Windows frame",WS_CHILD|WS_VISIBLE|WS_TABSTOP,0,0,1,1,w,reinterpret_cast<HMENU>(102),GetModuleHandleW(nullptr),nullptr);
  h->edit=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"Disposable test text.\r\n\r\nYou can type here, resize, minimize and restore this window.\r\nNo files are opened or saved by this prototype.",WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_VSCROLL|ES_MULTILINE|ES_AUTOVSCROLL,0,0,1,1,w,reinterpret_cast<HMENU>(103),GetModuleHandleW(nullptr),nullptr);
  if(!h->body||!h->font||!h->apply||!h->restore||!h->edit)return -1;
  for(auto c:{h->apply,h->restore,h->edit})SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(h->font),FALSE);h->layout();return 0;
 }
 LRESULT handled=0;if(h->frame.handle(w,m,a,b,handled))return handled;
 switch(m){
  case WM_SIZE:h->layout();return 0;
  case WM_DPICHANGED:{auto r=reinterpret_cast<RECT*>(b);SetWindowPos(w,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);h->refreshFont();h->layout();return 0;}
  case WM_GETMINMAXINFO:{auto p=reinterpret_cast<MINMAXINFO*>(b);p->ptMinTrackSize={h->px(520),h->px(340)};return 0;}
  case WM_ERASEBKGND:return 1;
  case WM_PAINT:{PAINTSTRUCT p{};auto dc=BeginPaint(w,&p);RECT r{};GetClientRect(w,&r);HDC buffered=nullptr;
   auto buffer=BeginBufferedPaint(dc,&r,BPBF_COMPATIBLEBITMAP,nullptr,&buffered);
   h->paint(buffer?buffered:dc);if(buffer)EndBufferedPaint(buffer,TRUE);
   EndPaint(w,&p);++h->paints;return 0;}
  case WM_WINDOWPOSCHANGED:{auto result=DefWindowProcW(w,m,a,b);auto pos=reinterpret_cast<WINDOWPOS*>(b);
   // Default processing sends WM_SIZE and completes the child layout first.
   // Flush that one completed tree before returning to the user's resize loop.
   // Attachment/restoration use the normal queued paint lifecycle instead.
   if(!(pos->flags&SWP_NOSIZE)&&h->frame.moving())RedrawWindow(w,nullptr,nullptr,RDW_UPDATENOW|RDW_ALLCHILDREN);
   return result;}
  case WM_PRINTCLIENT:h->paint(reinterpret_cast<HDC>(a));return 0;
  case WM_CTLCOLOREDIT:SetTextColor(reinterpret_cast<HDC>(a),RGB(218,231,240));SetBkColor(reinterpret_cast<HDC>(a),RGB(16,23,31));return reinterpret_cast<LRESULT>(h->body);
  case WM_COMMAND:if(HIWORD(a)==BN_CLICKED&&(LOWORD(a)==101||LOWORD(a)==102)){
   bool ok=LOWORD(a)==101?h->frame.attach(w):h->frame.detach();h->layout();
   if(!ok){wchar_t text[160];swprintf_s(text,L"The frame transition did not complete (error %lu). The current state has been retained.",h->frame.error());MessageBoxW(w,text,L"SLATE prototype",MB_OK|MB_ICONERROR);}return 0;}break;
  case WM_TIMER:if(a==2){DestroyWindow(w);return 0;}break;
  case WM_CLOSE:DestroyWindow(w);return 0;
  case WM_NCDESTROY:h->window=nullptr;h->edit=h->apply=h->restore=nullptr;SetWindowLongPtrW(w,GWLP_USERDATA,0);break;
 }return DefWindowProcW(w,m,a,b);
}
static void registerHost(){WNDCLASSW c{};c.style=CS_DBLCLKS;c.hInstance=GetModuleHandleW(nullptr);c.hCursor=LoadCursorW(nullptr,IDC_ARROW);c.lpfnWndProc=hostProc;c.lpszClassName=hostClass;if(!RegisterClassW(&c)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("register host");}
static HWND createHost(Host& h){return CreateWindowW(hostClass,L"SLATE — continuous frame preview 5",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,100,120,850,520,nullptr,nullptr,GetModuleHandleW(nullptr),&h);}
static void pump(unsigned ms=30){auto end=GetTickCount64()+ms;do{MSG m;while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}Sleep(2);}while(GetTickCount64()<end);}
static int checks=0;
static void check(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
struct PaintProbe {unsigned text=0,position=0,paint=0,erase=0;UINT positionFlags=0;};
static LRESULT CALLBACK probeProc(HWND w,UINT m,WPARAM a,LPARAM b,UINT_PTR id,DWORD_PTR data){auto p=reinterpret_cast<PaintProbe*>(data);if(m==WM_SETTEXT)++p->text;if(m==WM_WINDOWPOSCHANGED){++p->position;p->positionFlags=reinterpret_cast<WINDOWPOS*>(b)->flags;}if(m==WM_PAINT)++p->paint;if(m==WM_ERASEBKGND)++p->erase;if(m==WM_NCDESTROY)RemoveWindowSubclass(w,probeProc,id);return DefSubclassProc(w,m,a,b);}
static bool renderPng(HWND w,const wchar_t* path){
 RECT r{};GetClientRect(w,&r);auto dc=CreateCompatibleDC(nullptr);BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=r.right;bi.bmiHeader.biHeight=-r.bottom;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;void* data=nullptr;
 auto bitmap=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&data,nullptr,0);if(!bitmap){DeleteDC(dc);return false;}auto old=SelectObject(dc,bitmap);
 SendMessageW(w,WM_PRINT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT|PRF_CHILDREN|PRF_ERASEBKGND);GdiFlush();
 bool ok=false;UINT count=0,size=0;Gdiplus::GetImageEncodersSize(&count,&size);std::vector<BYTE> memory(size);auto codecs=reinterpret_cast<Gdiplus::ImageCodecInfo*>(memory.data());Gdiplus::GetImageEncoders(count,size,codecs);
 for(UINT i=0;i<count;++i)if(!wcscmp(codecs[i].MimeType,L"image/png")){Gdiplus::Bitmap image(bitmap,nullptr);ok=image.Save(path,&codecs[i].Clsid,nullptr)==Gdiplus::Ok;break;}
 SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);return ok;
}
static bool renderArtSheet(){
 using namespace Gdiplus;
 Bitmap bitmap(960,350,PixelFormat32bppARGB);Graphics canvas(&bitmap);canvas.Clear(Color(24,32,42));
 HDC dc=canvas.GetHDC();auto font=CreateFontW(-14,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");auto previous=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(231,240,247));
 const wchar_t* labels[]={L"Normal",L"Hover",L"Pressed",L"Disabled",L"Inactive"};bool ok=true;
 const UINT scales[]={96,120,144,192};int column=105;
 for(UINT dpi:scales){wchar_t title[32];swprintf_s(title,L"%u%%",dpi*100/96);TextOutW(dc,column,12,title,int(wcslen(title)));
  const int w=MulDiv(39,dpi,96),h=MulDiv(26,dpi,96),gap=MulDiv(5,dpi,96);
  for(int state=0;state<5;++state){const int y=44+state*59;if(dpi==96)TextOutW(dc,12,y+7,labels[state],int(wcslen(labels[state])));
   for(int i=0;i<3;++i){const int x=column+i*(w+gap);ok=SlateLocal::drawCaptionArt(dc,{x,y,x+w,y+h},i,state==2,state==1,state==3,state!=4,false,dpi)&&ok;}
  }column+=3*(w+gap)+16;
 }
 SelectObject(dc,previous);DeleteObject(font);canvas.ReleaseHDC(dc);
 UINT count=0,size=0;GetImageEncodersSize(&count,&size);std::vector<BYTE> memory(size);auto codecs=reinterpret_cast<ImageCodecInfo*>(memory.data());GetImageEncoders(count,size,codecs);
 for(UINT i=0;i<count;++i)if(!wcscmp(codecs[i].MimeType,L"image/png"))return ok&&bitmap.Save(L"caption-states.png",&codecs[i].Clsid,nullptr)==Ok;
 return false;
}
static int selfTest(){
 wchar_t deskName[100];swprintf_s(deskName,L"SlateCooperative-%lu",GetCurrentProcessId());auto original=GetThreadDesktop(GetCurrentThreadId());auto desktop=CreateDesktopW(deskName,nullptr,nullptr,0,GENERIC_ALL,nullptr);check(desktop&&SetThreadDesktop(desktop),"private desktop");
 HANDLE peer=nullptr,map=nullptr;HWND* shared=nullptr;int result=1;
 struct BorderTrace:SlateLocal::Platform{COLORREF lastBorder=DWMWA_COLOR_DEFAULT;HRESULT setBorder(HWND w,COLORREF value)override{auto hr=Platform::setBorder(w,value);if(SUCCEEDED(hr))lastBorder=value;return hr;}} native;
 try{registerHost();Host h(&native);auto w=createHost(h);check(w!=nullptr,"cooperative window created");ShowWindow(w,SW_SHOWNOACTIVATE);pump();
  auto style=GetWindowLongPtrW(w,GWL_STYLE),ex=GetWindowLongPtrW(w,GWL_EXSTYLE);RECT nativeClient{};GetClientRect(w,&nativeClient);DWORD corner=0;check(SUCCEEDED(DwmGetWindowAttribute(w,DWMWA_WINDOW_CORNER_PREFERENCE,&corner,sizeof(corner))),"snapshot native corner preference");
  for(int failure:{0,1,2}){check(!h.frame.attach(w,failure),"partial attach fails");check(!h.frame.attached(),"failed attach remains native");for(int i=0;i<3;++i)check(!h.frame.button(i),"partial child controls cleaned");}
  const COLORREF nativeBorder=DWMWA_COLOR_DEFAULT;
  check(h.frame.attach(w),"attach local frame");h.layout();pump();
  DWORD attachedCorner=0;
  check(SUCCEEDED(DwmGetWindowAttribute(w,DWMWA_WINDOW_CORNER_PREFERENCE,&attachedCorner,sizeof(attachedCorner)))&&attachedCorner==DWMWCP_ROUND,"request native rounded contour");
  check(native.lastBorder==Frame::borderColor,"compositor accepted the single SLATE border color");
  struct Faults:BorderTrace{bool failCorner=false,failFrame=false,failComposition=false,failBorder=false;HRESULT setBorder(HWND w,COLORREF value)override{if(failBorder){failBorder=false;return E_FAIL;}return BorderTrace::setBorder(w,value);}HRESULT setCorner(HWND w,DWORD value)override{if(failCorner){failCorner=false;return E_FAIL;}return Platform::setCorner(w,value);}bool reframe(HWND w)override{if(failFrame){failFrame=false;SetLastError(ERROR_NOT_ENOUGH_MEMORY);return false;}return Platform::reframe(w);}bool setComposited(HWND w,bool value)override{if(failComposition){failComposition=false;SetLastError(ERROR_NOT_ENOUGH_MEMORY);return false;}return Platform::setComposited(w,value);}} faults;
  {
   const COLORREF customNativeBorder=RGB(95,70,120);Host failureHost(&faults,customNativeBorder);auto failed=createHost(failureHost);check(failed!=nullptr,"restoration-fault fixture");
   check(SUCCEEDED(faults.setBorder(failed,customNativeBorder)),"fixture custom original border");
   faults.failBorder=true;check(!failureHost.frame.attach(failed)&&!failureHost.frame.hasState(),"failed border attachment rolls back all frame state");
   check(failureHost.frame.attach(failed),"attach before border restore fault");faults.failBorder=true;
   check(!failureHost.frame.detach()&&failureHost.frame.hasState()&&IsWindow(failureHost.frame.button(2)),"failed border restoration retains controls for retry");
   check(failureHost.frame.detach()&&!failureHost.frame.hasState(),"border restoration retry succeeds");
   check(faults.lastBorder==customNativeBorder,"restore host-supplied original custom border exactly");
   faults.failComposition=true;check(!failureHost.frame.attach(failed)&&!failureHost.frame.hasState(),"buffering failure rolls back attachment");
   check(failureHost.frame.attach(failed),"attach before buffering restore fault");faults.failComposition=true;
   check(!failureHost.frame.detach()&&failureHost.frame.hasState()&&IsWindow(failureHost.frame.button(2))&&(GetWindowLongPtrW(failed,GWL_EXSTYLE)&WS_EX_COMPOSITED),"failed buffering restore retains state and controls");
   check(failureHost.frame.detach()&&!failureHost.frame.hasState()&&!(GetWindowLongPtrW(failed,GWL_EXSTYLE)&WS_EX_COMPOSITED),"retry restores original buffering style");
   check(faults.setComposited(failed,true)&&failureHost.frame.attach(failed),"attach to already buffered host");
   check(failureHost.frame.detach()&&(GetWindowLongPtrW(failed,GWL_EXSTYLE)&WS_EX_COMPOSITED),"preserve preexisting host buffering on detach");
   check(faults.setComposited(failed,false),"reset fixture buffering");
   faults.failFrame=true;check(!failureHost.frame.attach(failed)&&!failureHost.frame.hasState(),"failed attach rolls back and acknowledges cleanup");
   check(failureHost.frame.attach(failed),"attach restoration-fault fixture");auto close=failureHost.frame.button(2);
   faults.failCorner=true;check(!failureHost.frame.detach()&&failureHost.frame.attached()&&failureHost.frame.hasState()&&IsWindow(close),"failed DWM restore retains state and controls for retry");
   check(failureHost.frame.detach()&&!failureHost.frame.hasState()&&!IsWindow(close),"retry completes restoration and removes children");
   check(failureHost.frame.attach(failed),"reattach before frame-change fault");faults.failFrame=true;
   check(!failureHost.frame.detach()&&failureHost.frame.attached()&&failureHost.frame.hasState(),"failed native reframe is not reported as successful detach");
   check(failureHost.frame.detach()&&!failureHost.frame.hasState(),"native reframe restore retry");
  }
  check(GetWindow(w,GW_OWNER)==nullptr,"frame host has no foreign owner");for(int i=0;i<3;++i)check(GetParent(h.frame.button(i))==w&&GetWindowThreadProcessId(h.frame.button(i),nullptr)==GetCurrentThreadId(),"caption child is local to host UI thread");
  PaintProbe probe;for(int i=0;i<3;++i)check(SetWindowSubclass(h.frame.button(i),probeProc,0x5A33,reinterpret_cast<DWORD_PTR>(&probe)),"attach local paint probe");
  RECT unchanged{};GetClientRect(w,&unchanged);for(int i=0;i<50;++i)SendMessageW(w,WM_SIZE,SIZE_RESTORED,MAKELPARAM(unchanged.right,unchanged.bottom));pump();
  for(int i=0;i<3;++i)RemoveWindowSubclass(h.frame.button(i),probeProc,0x5A33);
  printf("unchanged layout: text resets=%u position changes=%u\n",probe.text,probe.position);
  check(probe.text==0&&probe.position==0,"unchanged layout must not reset or reposition caption controls");
  check((GetWindowLongPtrW(w,GWL_EXSTYLE)&WS_EX_COMPOSITED)!=0,"frame and descendants use a shared buffered presentation");
  // Only child geometry in the private fixture: no native input/modal loop.
  RedrawWindow(w,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_UPDATENOW);
  PaintProbe editProbe;check(SetWindowSubclass(h.edit,probeProc,0x5A34,reinterpret_cast<DWORD_PTR>(&editProbe)),"attach content paint probe");
  RECT editRect{};GetWindowRect(h.edit,&editRect);MapWindowPoints(nullptr,w,reinterpret_cast<POINT*>(&editRect),2);OffsetRect(&editRect,1,0);
  SlateLocal::ChildLayout childBatch;childBatch.add(h.edit,editRect);childBatch.commit();
  RemoveWindowSubclass(h.edit,probeProc,0x5A34);
  printf("child layout: paints=%u erases=%u flags=%u\n",editProbe.paint,editProbe.erase,editProbe.positionFlags);
  check(editProbe.position==1&&editProbe.paint==0&&editProbe.erase==0&&(editProbe.positionFlags&SWP_NOREDRAW),"child layout defers painting and erasing until final redraw");
  h.layout();RedrawWindow(w,nullptr,nullptr,RDW_UPDATENOW|RDW_ALLCHILDREN);
  POINT origin{};ClientToScreen(w,&origin);RECT outer{};GetWindowRect(w,&outer);check(origin.x==outer.left&&origin.y==outer.top,"no extra native title row remains");
  POINT caption{h.px(80),h.px(20)},body{h.px(80),h.px(80)},cornerHit{0,0};check(h.frame.hit(caption)==HTCAPTION&&h.frame.hit(body)==HTCLIENT&&h.frame.hit(cornerHit)==HTTOPLEFT,"native hit-test zones");
  check(renderPng(w,L"slate-own-window.png"),"render attached fixture");
  check(renderArtSheet(),"render native-size caption states at four display scales");
  auto currentStyle=GetWindowLongPtrW(w,GWL_STYLE);SetWindowLongPtrW(w,GWL_STYLE,currentStyle&~WS_MAXIMIZEBOX);h.frame.layout();
  check(!IsWindowEnabled(h.frame.button(1)),"maximize child follows disabled native capability");SetWindowLongPtrW(w,GWL_STYLE,currentStyle);h.frame.layout();
  SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};map=CreateFileMappingW(INVALID_HANDLE_VALUE,&sa,PAGE_READWRITE,0,sizeof(HWND),nullptr);check(map!=nullptr,"create peer handshake");shared=static_cast<HWND*>(MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,sizeof(HWND)));check(shared!=nullptr,"map peer handshake");
  wchar_t exe[32768];GetModuleFileNameW(nullptr,exe,32768);auto command=L"\""+std::wstring(exe)+L"\" --peer "+std::to_wstring(reinterpret_cast<ULONG_PTR>(map));STARTUPINFOW si{sizeof(si)};si.lpDesktop=deskName;PROCESS_INFORMATION pi{};
  check(CreateProcessW(exe,command.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi)!=FALSE,"create independent decorated peer");peer=pi.hProcess;CloseHandle(pi.hThread);
  for(int i=0;i<200&&!*shared;++i)pump(10);check(*shared!=nullptr,"peer ready");
  Frame forbidden;check(!forbidden.attach(*shared)&&forbidden.error()==ERROR_ACCESS_DENIED,"foreign-process attachment refused");
  struct Count{int count=0;};Count tops;EnumDesktopWindows(nullptr,[](HWND window,LPARAM arg)->BOOL{wchar_t cls[100]{};GetClassNameW(window,cls,100);if(!wcscmp(cls,hostClass))++reinterpret_cast<Count*>(arg)->count;return TRUE;},reinterpret_cast<LPARAM>(&tops));check(tops.count==2,"only the two application top-level windows exist");
  // Native SC_MOVE/SC_SIZE tests removed: they affected the user cursor even
  // on a non-active desktop. Physical move/resize verification is manual only.
  SetWindowPos(w,nullptr,100,120,850,520,SWP_NOZORDER|SWP_NOACTIVATE);check(h.frame.detach(),"explicit detach acknowledged");h.layout();pump();
  RECT restoredClient{};GetClientRect(w,&restoredClient);DWORD restoredCorner=MAXDWORD;DwmGetWindowAttribute(w,DWMWA_WINDOW_CORNER_PREFERENCE,&restoredCorner,sizeof(restoredCorner));
  check(native.lastBorder==nativeBorder,"restore original default border exactly");
  check(GetWindowLongPtrW(w,GWL_STYLE)==style&&GetWindowLongPtrW(w,GWL_EXSTYLE)==ex&&EqualRect(&nativeClient,&restoredClient)&&corner==restoredCorner,"native styles, client geometry and corner preference restored exactly");
  wchar_t content[512]{};GetWindowTextW(h.edit,content,512);check(wcsstr(content,L"Disposable test text")!=nullptr,"document preserved");
  check(h.frame.attach(w),"reattach");h.layout();pump();UpdateWindow(w);GdiFlush();auto gdi=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS),user=GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS);
  for(int i=0;i<100;++i){check(h.frame.detach()&&h.frame.attach(w),"100 attach/detach cycles");h.layout();RedrawWindow(w,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_UPDATENOW);}pump();GdiFlush();
  auto afterGdi=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS),afterUser=GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS);printf("resources GDI=%lu->%lu USER=%lu->%lu\n",gdi,afterGdi,user,afterUser);check(afterGdi<=gdi&&afterUser<=user,"no repeated attach/detach resource growth");
  auto captionButton=h.frame.button(2);DestroyWindow(w);pump();check(!IsWindow(w)&&!IsWindow(captionButton)&&!h.frame.attached(),"host destruction removes caption children and local frame state");
  PostMessageW(*shared,WM_CLOSE,0,0);check(WaitForSingleObject(peer,3000)==WAIT_OBJECT_0,"peer exits without orphan worker");
  printf("PASS: cooperative frame lifecycle; checks=%d. Physical dragging/visual acceptance still requires manual review.\n",checks);result=0;
 }catch(std::exception const& e){printf("FAIL: %s (Win32 %lu)\n",e.what(),GetLastError());}
 if(peer){if(WaitForSingleObject(peer,0)==WAIT_TIMEOUT)TerminateProcess(peer,9);CloseHandle(peer);}if(shared)UnmapViewOfFile(shared);if(map)CloseHandle(map);SetThreadDesktop(original);CloseDesktop(desktop);return result;
}
int wmain(int argc,wchar_t** argv){
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);setvbuf(stdout,nullptr,_IONBF,0);INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_STANDARD_CLASSES};InitCommonControlsEx(&controls);
 struct PaintRuntime{HRESULT status=BufferedPaintInit();~PaintRuntime(){if(SUCCEEDED(status))BufferedPaintUnInit();}} paintRuntime;
 ULONG_PTR token=0;Gdiplus::GdiplusStartupInput startup;if(Gdiplus::GdiplusStartup(&token,&startup,nullptr)!=Gdiplus::Ok)return 2;
 int code=0;
 if(argc==2&&!wcscmp(argv[1],L"--self-test"))code=selfTest();
 else {registerHost();Host h;auto w=createHost(h);if(!w||!h.frame.attach(w))code=3;else{h.layout();
  if(argc==3&&!wcscmp(argv[1],L"--peer")){auto handle=reinterpret_cast<HANDLE>(_wcstoui64(argv[2],nullptr,10));auto mapped=static_cast<HWND*>(MapViewOfFile(handle,FILE_MAP_ALL_ACCESS,0,0,sizeof(HWND)));if(!mapped)code=4;else{SetTimer(w,2,30000,nullptr);ShowWindow(w,SW_SHOWNOACTIVATE);*mapped=w;UnmapViewOfFile(mapped);}CloseHandle(handle);}
  else ShowWindow(w,SW_SHOWNORMAL);
  if(!code){MSG m;while(IsWindow(w)&&GetMessageW(&m,nullptr,0,0)>0){if(!IsDialogMessageW(w,&m)){TranslateMessage(&m);DispatchMessageW(&m);}}}
 }}
 Gdiplus::GdiplusShutdown(token);return code;
}
