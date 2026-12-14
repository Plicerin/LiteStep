#include "common.hpp"
#include <ocidl.h>
#include <xamlom.h>
#include <wrl.h>
#include <cstdio>
#include <share.h>
#include <mutex>
#include <map>
#include <vector>
#include <algorithm>
#include <fstream>
#include <dwmapi.h>
#include <commctrl.h>
#include <set>
#include <atomic>
#undef GetCurrentTime
#include "restoration.hpp"
#include "embedded-caption.hpp"
#include "title-colors.hpp"
#include "preview-status.hpp"
#if defined(SLATE_EXPLORER) && !defined(SLATE_FIXTURE)
#include "../explorer-slate-prototype/scope.hpp"

#endif
#if defined(SLATE_MANAGED) && !defined(SLATE_EXPLORER)
#include "../../../modules/SlateDecorations/controller-lease.hpp"

#endif
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Xaml.Media.Animation.h>
#include <winrt/Windows.Foundation.Collections.h>
namespace X=winrt::Microsoft::UI::Xaml;
namespace A=winrt::Microsoft::UI::Xaml::Media::Animation;
namespace M=winrt::Microsoft::UI::Xaml::Media;
using namespace Microsoft::WRL;
static std::mutex logMutex;
#ifdef SLATE_DIAGNOSTIC_TRACE
#define trace log
#else
static void trace(const wchar_t*,...){}
#endif
struct Chain {
 UINT ns=0,nv=0;PropertyChainSource* sources=nullptr;PropertyChainValue* values=nullptr;
 ~Chain(){for(UINT i=0;i<ns;++i){auto& s=sources[i];SysFreeString(s.TargetType);SysFreeString(s.Name);SysFreeString(s.SrcInfo.FileName);SysFreeString(s.SrcInfo.Hash);}CoTaskMemFree(sources);for(UINT i=0;i<nv;++i){auto& v=values[i];SysFreeString(v.Type);SysFreeString(v.DeclaringType);SysFreeString(v.ValueType);SysFreeString(v.ItemType);SysFreeString(v.Value);SysFreeString(v.PropertyName);}CoTaskMemFree(values);}
};
static winrt::Windows::UI::Color themeColor(COLORREF c,BYTE alpha=255){return {alpha,GetRValue(c),GetGValue(c),GetBValue(c)};}
struct Node{InstanceHandle parent;std::wstring type,name;};
struct Saved{InstanceHandle object;SlateRestore::Surface surface;};
#ifdef SLATE_EXPLORER
static constexpr wchar_t ControllerClass[]=L"LiteStep.Explorer.Slate.Prototype.1";
#else
static constexpr wchar_t ControllerClass[]=L"LiteStep.Notepad.Slate.Prototype.13";
#endif
class Watcher:public RuntimeClass<RuntimeClassFlags<ClassicCom>,IVisualTreeServiceCallback2,FtmBase>{
public:
std::wstring logPath;

HWND targetWindow=nullptr;DWORD targetThread=0;
bool competingFrame(HWND window){
#if defined(SLATE_AUTOMATIC) && defined(SLATE_EXPLORER)
 return GetWindowThreadProcessId(window,nullptr)==targetThread;
#else
 return true;
#endif
}
ULONGLONG siteTick=GetTickCount64(),firstTick=0,tickWorkMs=0,logMs=0,logCalls=0,startupTicks=0;bool timingReported=false;
// Keep only a paint-pass-scoped handle, never a process-lifetime log handle.
// Every record is flushed before returning, preserving the pre-crash trail.
// Diagnostics callbacks on other threads share the same locked writer.
FILE* passLog=nullptr;bool logPass=false;
~Watcher(){endLogPass();}
void beginTick(){std::lock_guard<std::mutex> lock(logMutex);logPass=true;}
void endLogPass(){std::lock_guard<std::mutex> lock(logMutex);logPass=false;if(passLog){fclose(passLog);passLog=nullptr;}}
void log(const wchar_t* format,...){auto start=GetTickCount64();std::lock_guard<std::mutex> lock(logMutex);if(logPath.empty())return;FILE* f=passLog;if(!f)f=_wfsopen(logPath.c_str(),L"a, ccs=UTF-8",_SH_DENYWR);if(!f)return;if(logPass)passLog=f;va_list args;va_start(args,format);vfwprintf(f,format,args);va_end(args);if(logPass)fflush(f);else fclose(f);logMs+=GetTickCount64()-start;++logCalls;}
void finishTick(ULONGLONG start){
 tickWorkMs+=GetTickCount64()-start;busy=false;
 if(reportedApplied&&!timingReported){timingReported=true;ULONGLONG elapsed,calls;{std::lock_guard<std::mutex> lock(logMutex);elapsed=logMs;calls=logCalls;}log(L"Startup timing site=%llu firstTick=%llu submitted=%llu workMs=%llu logMs=%llu logCalls=%llu ticks=%llu\n",siteTick,firstTick,GetTickCount64(),tickWorkMs,elapsed,calls,startupTicks);}
 endLogPass();
}
 std::atomic<bool> cleanupComplete{false};
#if defined(SLATE_EXPLORER) && !defined(SLATE_FIXTURE)
 SlateExplorer::Session explorerSession;
#endif
#if defined(SLATE_MANAGED) && !defined(SLATE_EXPLORER)
 SlateManaged::Lease managedLease;
#endif
 ComPtr<IVisualTreeService2> tree;
 ComPtr<IXamlDiagnostics> diagnostics;
 std::map<InstanceHandle,Node> nodes;
 std::vector<Saved> saved;
 std::map<std::wstring,InstanceHandle> brushes;
 std::vector<ComPtr<IInspectable>> retainedBrushes;
 struct KeyValue{InstanceHandle owner;A::ObjectKeyFrame frame;SlateRestore::StateBrush paint;};
 std::vector<KeyValue> keyValues;
 struct SetterValue{InstanceHandle owner;X::Setter setter;SlateRestore::StateBrush paint;};
 std::vector<SetterValue> setterValues;
 std::set<InstanceHandle> styledStates;
 std::set<InstanceHandle> styledBackgrounds, removed;
 SlatePreview::WindowClassLease<Watcher> controllerClass;
 HWND controller=nullptr;bool enabled=false,busy=false,finishing=false,reportedApplied=false,workPosted=false;std::atomic<bool> stopped{false};
 static constexpr UINT StopComplete=WM_APP+73;
 static constexpr UINT StartupWork=WM_APP+74;
 struct Mutation{InstanceHandle parent,handle;Node node;bool added;};
 std::vector<Mutation> pending;
 unsigned restoreFailures=0;
 std::wstring lastCommand;
 bool acknowledge(const char* state){
  if(lastCommand.empty())return false; // Never publish uncorrelated cleanup.
  auto path=logPath.substr(0,logPath.find_last_of(L"\\")+1)+L"preview-status.txt";
  std::string request;for(auto c:lastCommand){if(c>127)return false;request.push_back(static_cast<char>(c));}
  auto ok=SlatePreviewStatus::write(path,state,request);
  log(L"Acknowledgement %hs request=%s written=%d tick=%llu\n",state,lastCommand.c_str(),ok,GetTickCount64());return ok;
 }
 COLORREF oldBorder=DWMWA_COLOR_DEFAULT,oldCaption=DWMWA_COLOR_DEFAULT;bool dwmSaved=false,borderSaved=false,captionSaved=false;
 SlatePreview::EmbeddedCaption embedded;
 SlatePreview::TitleColors titleColors;
 X::FrameworkElement titleLayoutRoot{nullptr},titleAddButton{nullptr};
 winrt::event_token titleLayoutToken{};bool titleLayoutListening=false;
 void clearTitleLayout(){
  embedded.backdrop.titleControlsBounds={};
  if(titleLayoutListening&&titleLayoutRoot)try{titleLayoutRoot.LayoutUpdated(titleLayoutToken);log(L"Title layout observer removed\n");}catch(...){}
  titleLayoutListening=false;titleLayoutRoot=nullptr;titleAddButton=nullptr;
 }
 bool watchTitleLayout(X::FrameworkElement const& root){
  X::FrameworkElement add{nullptr};unsigned count=0;
  for(auto& pair:nodes)if(pair.second.name==L"AddButton"&&isTitleNode(pair.first)&&!isTabItemNode(pair.first)){
   ComPtr<IInspectable> native;if(FAILED(diagnostics->GetIInspectableFromHandle(pair.first,&native)))continue;
   winrt::Windows::Foundation::IInspectable object{nullptr};winrt::copy_from_abi(object,native.Get());
   auto element=object.try_as<X::FrameworkElement>();if(element){add=element;++count;}
  }
  if(count!=1){clearTitleLayout();if(embedded.backdrop.window)embedded.backdrop.layout(embedded.bridge,embedded.surface,embedded.dpi);return false;}
  if(root==titleLayoutRoot&&add==titleAddButton&&titleLayoutListening)return true;
  clearTitleLayout();titleLayoutRoot=root;titleAddButton=add;
  embedded.backdrop.titleControlsBounds=[this](RECT& rect){
   try{
    if(!titleAddButton||!IsWindow(embedded.bridge)||titleAddButton.Visibility()!=X::Visibility::Visible)return false;
    auto p=titleAddButton.TransformToVisual(nullptr).TransformPoint({0,0});
    double width=titleAddButton.ActualWidth(),height=titleAddButton.ActualHeight();
    if(width<=0||height<=0||!std::isfinite(p.X)||!std::isfinite(p.Y)||!std::isfinite(width)||!std::isfinite(height))return false;
    auto island=SlatePreview::EmbeddedCaption::clientRect(targetWindow,embedded.bridge);double scale=GetDpiForWindow(targetWindow)/96.0;
    rect={island.left+LONG(std::floor(p.X*scale)),island.top+LONG(std::floor(p.Y*scale)),island.left+LONG(std::ceil((p.X+width)*scale)),island.top+LONG(std::ceil((p.Y+height)*scale))};
    return rect.left>=island.left&&rect.right<=island.right&&rect.top>=island.top&&rect.bottom<=island.bottom;
   }catch(...){return false;}
  };
  titleLayoutToken=root.LayoutUpdated([this](auto&&,auto&&){
   if(stopped||!enabled||!embedded.surface||embedded.layoutBusy)return;
   // This event follows XAML arrangement, including changes after the native
   // WM_SIZE handler. No 250ms polling delay and no changes to native controls.
   try{embedded.layout();}catch(...){}
  });titleLayoutListening=true;
  log(L"AddButton bounds protected; following native XAML layout\n");return true;
 }
 bool startNativeChrome(){
  if(embedded.surface){if((GetWindowLongPtrW(targetWindow,GWL_STYLE)&WS_CAPTION)!=WS_CAPTION){log(L"Native caption layout contract changed; removing skin\n");return false;}return true;}
  struct Island{HWND parent,window=nullptr;RECT bounds{};} island{targetWindow};
  EnumChildWindows(targetWindow,[](HWND child,LPARAM context)->BOOL{
   auto& i=*reinterpret_cast<Island*>(context);if(GetParent(child)!=i.parent)return TRUE;
   wchar_t cls[100]{};GetClassNameW(child,cls,100);
   if(wcscmp(cls,L"Microsoft.UI.Content.DesktopChildSiteBridge"))return TRUE;
   RECT r{};GetWindowRect(child,&r);
   if(r.right>r.left&&r.bottom>r.top&&(!i.window||r.top<i.bounds.top)){i.window=child;i.bounds=r;}
   return TRUE;
  },reinterpret_cast<LPARAM>(&island));
  if(!island.window||!embedded.start(targetWindow,island.window)){
   log(L"Embedded geometry failed bridge=%p reason=%d rect=%ld,%ld..%ld,%ld client=%ld,%ld..%ld,%ld dpi=%u error=%lu\n",island.window,embedded.geometryError,embedded.rejected.left,embedded.rejected.top,embedded.rejected.right,embedded.rejected.bottom,embedded.measuredClient.left,embedded.measuredClient.top,embedded.measuredClient.right,embedded.measuredClient.bottom,embedded.dpi,GetLastError());return false;
  }
  if(embedded.show()){
   auto layout=SlatePreview::NativeCaptionLease::layout(targetWindow,island.window);
   log(L"Caption geometry client=%ld,%ld..%ld,%ld origin=%ld,%ld island=%ld,%ld..%ld,%ld slot=%ld,%ld..%ld,%ld style=%llx\n",layout.client.left,layout.client.top,layout.client.right,layout.client.bottom,layout.origin.x,layout.origin.y,layout.island.left,layout.island.top,layout.island.right,layout.island.bottom,embedded.slot.left,embedded.slot.top,embedded.slot.right,embedded.slot.bottom,static_cast<unsigned long long>(GetWindowLongPtrW(targetWindow,GWL_STYLE)));
   log(L"Native caption layout retained; current button bounds tracked\n");return true;
  }
  embedded.stop();return false;
 }
 static LRESULT CALLBACK WindowProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
  auto self=reinterpret_cast<Watcher*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
  if(msg==WM_NCCREATE){self=static_cast<Watcher*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
  if(self&&msg==StopComplete){self->finishStop(static_cast<HRESULT>(wp));return 0;}
  if(self&&msg==WM_NCDESTROY){
   SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);self->controller=nullptr;
   if(!self->finishing){self->stop();self->removeNativePaint();self->clearObjects();}
  }
  if(self&&(msg==WM_TIMER||msg==StartupWork)){if(msg==StartupWork)self->workPosted=false;try{self->tick();}catch(const winrt::hresult_error& e){self->log(L"Timer HRESULT=%08lx %s; restoring prototype\n",HRESULT(e.code()),e.message().c_str());try{self->restore();}catch(...){self->enabled=false;self->log(L"Restore also failed\n");}}catch(...){self->enabled=false;self->log(L"Unexpected exception; disabled\n");}return 0;}
  return DefWindowProcW(hwnd,msg,wp,lp);
 }
 void ensureController(){if(controller||stopped)return;WNDCLASSW wc={};wc.lpfnWndProc=WindowProc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=ControllerClass;if(!controllerClass.acquire(wc))return;controller=CreateWindowExW(0,ControllerClass,L"",0,0,0,0,0,HWND_MESSAGE,nullptr,wc.hInstance,this);if(controller)SetTimer(controller,1,250,nullptr);}
 // Coalesce initial tree notifications into work on the owning UI thread.
 // Never style inside a diagnostics callback or recursively during apply.
 // The existing timer remains the fallback and lifetime/cleanup watchdog.
 void queueStartup(){if(controller&&!stopped&&!busy&&!reportedApplied&&!workPosted)workPosted=PostMessageW(controller,StartupWork,0,0)!=FALSE;}
 HRESULT chain(InstanceHandle h,Chain& c){return tree->GetPropertyValuesChain(h,&c.ns,&c.sources,&c.nv,&c.values);}
 void dump(InstanceHandle h){Chain c;if(FAILED(chain(h,c)))return;for(UINT i=0;i<c.nv;++i){auto& v=c.values[i];if(!v.PropertyName)continue;std::wstring p=v.PropertyName;if(p!=L"Background"&&p!=L"Foreground"&&p!=L"BorderBrush"&&p!=L"IsSelected"&&p!=L"Color")continue;log(L"property h=%llu %s index=%u type=%s valueType=%s value=%s overridden=%d metadata=%lld source=%d\n",h,v.PropertyName,v.Index,v.Type?v.Type:L"",v.ValueType?v.ValueType:L"",v.Value?v.Value:L"",v.Overridden,v.MetadataBits,v.PropertyChainIndex<c.ns?c.sources[v.PropertyChainIndex].Source:-1);}}
 InstanceHandle brush(const wchar_t* color){auto found=brushes.find(color);if(found!=brushes.end())return found->second;InstanceHandle h=0;BSTR type=SysAllocString(L"Microsoft.UI.Xaml.Media.SolidColorBrush");HRESULT hr=tree->CreateInstance(type,nullptr,&h);SysFreeString(type);log(L"create brush hr=%08lx h=%llu\n",hr,h);if(FAILED(hr))return 0;
  // Color is a WinRT value type; obtain its exact runtime name from diagnostics.
  Chain c;if(FAILED(chain(h,c)))return 0;HRESULT set=E_FAIL;
  for(UINT i=0;i<c.nv;++i){auto& v=c.values[i];if(v.PropertyName&&!wcscmp(v.PropertyName,L"Color")&&!v.Overridden){InstanceHandle value=0;BSTR text=SysAllocString(color);hr=tree->CreateInstance(v.Type,text,&value);SysFreeString(text);log(L"create color type=%s hr=%08lx h=%llu\n",v.Type,hr,value);if(SUCCEEDED(hr))set=tree->SetProperty(h,value,v.Index);break;}}
  if(FAILED(set)){log(L"brush Color failed hr=%08lx\n",set);return 0;}ComPtr<IInspectable> keep;if(FAILED(diagnostics->GetIInspectableFromHandle(h,&keep)))return 0;retainedBrushes.push_back(keep);brushes[color]=h;return h;
 }
 bool titleRoot(Node const& n)const{
#if defined(SLATE_FIXTURE) && !defined(SLATE_EXPLORER)
  return n.type==L"Microsoft.UI.Xaml.Controls.TabView"&&n.name==L"SlateFixtureTabView";
#else
#ifdef SLATE_EXPLORER
  return n.type==L"Microsoft.UI.Xaml.Controls.TabView"&&n.name==L"TabView";
#else
  return n.type==L"NotepadXamlUI.TabsBar";
#endif
#endif
 }
 bool isTitleNode(InstanceHandle h){for(int depth=0;h&&depth<40;++depth){auto n=nodes.find(h);if(n==nodes.end())return false;if(titleRoot(n->second))return true;
#ifdef SLATE_FIXTURE
if(n->second.name==L"SlateFixtureTitleRoot")return true;
#endif
h=n->second.parent;}return false;}
 bool isTabItemNode(InstanceHandle h){
#ifdef SLATE_EXPLORER
  bool item=false;for(int depth=0;h&&depth<40;++depth){auto n=nodes.find(h);if(n==nodes.end())return false;
   if(n->second.type==L"Microsoft.UI.Xaml.Controls.TabViewItem"||n->second.type==L"Microsoft.UI.Xaml.Controls.ListViewItem")item=true;
   if(n->second.name==L"TabListView")return item&&isTitleNode(h);
   if(titleRoot(n->second))return false;h=n->second.parent;
  }return false;
#else
for(int depth=0;h&&depth<40;++depth){auto n=nodes.find(h);if(n==nodes.end())return false;if(n->second.type==L"NotepadXamlUI.TabsBarItem")return true;
#ifdef SLATE_FIXTURE
if(n->second.type==L"Microsoft.UI.Xaml.Controls.TabViewItem")return true;
#endif
h=n->second.parent;}return false;
#endif
 }
 bool selected(InstanceHandle h){for(int depth=0;h&&depth<15;++depth){auto n=nodes.find(h);if(n==nodes.end())break;if(n->second.type==L"NotepadXamlUI.TabsBarItem"){Chain c;if(SUCCEEDED(chain(h,c)))for(UINT i=0;i<c.nv;++i){auto& v=c.values[i];if(v.PropertyName&&!wcscmp(v.PropertyName,L"IsSelected")&&!v.Overridden&&v.Value)return !_wcsicmp(v.Value,L"true")||!wcscmp(v.Value,L"1");}return false;}h=n->second.parent;}return false;}
 void styleStates(InstanceHandle h){if(styledStates.count(h))return;ComPtr<IInspectable> object;if(FAILED(diagnostics->GetIInspectableFromHandle(h,&object)))return;winrt::Windows::Foundation::IInspectable inspectable{nullptr};winrt::copy_from_abi(inspectable,object.Get());auto element=inspectable.try_as<X::FrameworkElement>();if(!element)return;auto groups=X::VisualStateManager::GetVisualStateGroups(element);if(!groups||!groups.Size())return;styledStates.insert(h);
  for(auto group:groups){bool changed=false;for(auto state:group.States()){auto board=state.Storyboard();trace(L"state h=%llu group=%s state=%s setters=%u timelines=%u\n",h,group.Name().c_str(),state.Name().c_str(),state.Setters().Size(),board?board.Children().Size():0);
    for(auto sb:state.Setters()){auto setter=sb.try_as<X::Setter>();if(!setter)continue;auto original=setter.Value();auto originalBrush=original.try_as<M::SolidColorBrush>();if(!originalBrush)continue;auto originalColor=originalBrush.Color();trace(L"setter brush state=%s color=%02x%02x%02x%02x\n",state.Name().c_str(),originalColor.A,originalColor.R,originalColor.G,originalColor.B);
     // This dark-theme prototype changes dark surface brushes only. Text,
     // transparent cutouts, gradients, geometry and interaction setters stay native.
     if(!originalColor.A||originalColor.R>100||originalColor.G>100||originalColor.B>100)continue;
     std::wstring stateName=state.Name().c_str();bool sel=stateName.find(L"Selected")!=std::wstring::npos;bool hover=stateName.find(L"PointerOver")!=std::wstring::npos;auto color=sel?themeColor(DecorationTheme::current.selectedTab,originalColor.A):hover?themeColor(DecorationTheme::current.hoverTab,originalColor.A):themeColor(DecorationTheme::current.title,originalColor.A);SlateRestore::StateBrush paint;if(paint.capture(original,color)){setterValues.push_back({h,setter,paint});setter.Value(paint.replacement);changed=true;}
    }
    if(!board)continue;
    for(auto timeline:board.Children()){auto animation=timeline.try_as<A::ObjectAnimationUsingKeyFrames>();if(!animation)continue;std::wstring target=A::Storyboard::GetTargetName(timeline).c_str(),property=A::Storyboard::GetTargetProperty(timeline).c_str();trace(L"animation target=%s property=%s frames=%u\n",target.c_str(),property.c_str(),animation.KeyFrames().Size());
     if((target!=L"TabContainer"&&target.find(L"RadiusRender")==std::wstring::npos&&target!=L"BottomBorderLine")||(property!=L"Background"&&property!=L"Fill"&&property!=L"BorderBrush"))continue;
     std::wstring stateName=state.Name().c_str();bool isSelected=stateName.find(L"Selected")!=std::wstring::npos;bool hover=stateName.find(L"PointerOver")!=std::wstring::npos;
     auto color=isSelected?themeColor(DecorationTheme::current.selectedTab):hover?themeColor(DecorationTheme::current.hoverTab):themeColor(DecorationTheme::current.title);
     for(auto frame:animation.KeyFrames()){SlateRestore::StateBrush paint;if(paint.capture(frame.Value(),color)){keyValues.push_back({h,frame,paint});frame.Value(paint.replacement);changed=true;}}
    }
   }
   // Compiled TabView templates cache the currently active setter values.
   // Refresh only this tab's existing CommonStates once, synchronously, after
   // replacing brushes. Keep its exact native state; no selection, geometry,
   // input or template replacement. Inactive Normal needs no refresh.
   if(changed&&group.Name()==L"CommonStates")if(auto current=group.CurrentState()){
    auto state=current.Name();
    if(state!=L"Normal")if(auto owner=M::VisualTreeHelper::GetParent(element).try_as<X::Controls::Control>()){
     if(X::VisualStateManager::GoToState(owner,L"Normal",false))X::VisualStateManager::GoToState(owner,state,false);
    }
   }
  }
 }
 // Callbacks only append events. Apply them before a transaction, so setters
 // cannot invalidate the maps/vectors being iterated by restoration.
 void drainChanges(){auto changes=std::move(pending);pending.clear();for(auto& change:changes){if(change.added)nodes[change.handle]=std::move(change.node);else nodes.erase(change.handle);}}
 // Retain the transaction journal through temporary detach/reparent events.
 // A bounded prototype is safer than mutating a just-removed XAML element.
 // Every journal is released on this UI thread at restore/stop.
 HRESULT set(InstanceHandle h,const wchar_t* property,InstanceHandle value,bool captureOnly=false){
  if(wcscmp(property,L"Background")||!value)return E_INVALIDARG;
  try{
   ComPtr<IInspectable> native,brushObject;
   winrt::check_hresult(diagnostics->GetIInspectableFromHandle(h,&native));
   winrt::check_hresult(diagnostics->GetIInspectableFromHandle(value,&brushObject));
   winrt::Windows::Foundation::IInspectable object{nullptr},replacement{nullptr};
   winrt::copy_from_abi(object,native.Get());winrt::copy_from_abi(replacement,brushObject.Get());
   auto element=object.as<X::DependencyObject>();X::DependencyProperty dp{nullptr};
   if(object.try_as<X::Controls::Border>())dp=X::Controls::Border::BackgroundProperty();
   else if(object.try_as<X::Controls::Panel>())dp=X::Controls::Panel::BackgroundProperty();
   else if(object.try_as<X::Controls::ContentPresenter>())dp=X::Controls::ContentPresenter::BackgroundProperty();
   else if(object.try_as<X::Controls::Control>())dp=X::Controls::Control::BackgroundProperty();
   if(!dp)return E_NOTIMPL;
   auto existing=std::find_if(saved.begin(),saved.end(),[&](auto& s){return s.object==h;});
   if(existing==saved.end()){
    SlateRestore::Surface snapshot;bool localNull=false,opaque=false;Chain origin;
    winrt::check_hresult(chain(h,origin));
    for(UINT i=0;i<origin.nv;++i){auto& v=origin.values[i];if(v.PropertyName&&!wcscmp(v.PropertyName,L"Background")&&!v.Overridden){
     localNull=v.PropertyChainIndex<origin.ns&&origin.sources[v.PropertyChainIndex].Source==BaseValueSourceLocal;
     opaque=(v.MetadataBits&IsValueBindingExpression)!=0;break;
    }}
    if(!snapshot.capture(element,dp,localNull,opaque)){log(L"Preserving native binding h=%llu\n",h);return S_FALSE;}
    saved.push_back({h,std::move(snapshot)});existing=std::prev(saved.end());
   }
   if(!captureOnly)existing->surface.apply(replacement);return S_OK;
  }catch(const winrt::hresult_error& e){return e.code();}
 }
 void restoreSurface(Saved& s){try{s.surface.restore();}catch(const winrt::hresult_error& e){++restoreFailures;log(L"restore surface h=%llu hr=%08lx\n",s.object,HRESULT(e.code()));}}
 void apply(){if(GetCurrentThreadId()!=targetThread||!IsWindow(targetWindow))return;
  unsigned roots=0;for(auto& pair:nodes)if(titleRoot(pair.second))++roots;
  // Wait for the first complete tree enumeration; ambiguity is never styled.
  if(roots!=1){if(roots>1){log(L"Ambiguous native tab root; restoring\n");restore();}return;}
  for(auto& pair:nodes)if(titleRoot(pair.second)){
   ComPtr<IInspectable> native;if(FAILED(diagnostics->GetIInspectableFromHandle(pair.first,&native)))return;
   winrt::Windows::Foundation::IInspectable object{nullptr};winrt::copy_from_abi(object,native.Get());
   auto element=object.try_as<X::FrameworkElement>();if(!element)return;
   if(!watchTitleLayout(element))return;
#if defined(SLATE_EXPLORER) && !defined(SLATE_FIXTURE)
   auto origin=element.TransformToVisual(nullptr).TransformPoint({0,0});
   double bottom=origin.Y+element.ActualHeight();
   if(!std::isfinite(bottom)||element.ActualHeight()<=0||bottom<=0||bottom>64){log(L"Explorer title row not ready or out of range\n");return;}
   if(embedded.titleRowBottomDip!=bottom){embedded.titleRowBottomDip=bottom;log(L"Explorer title row bottom=%g DIP; caption faces centered without scaling\n",bottom);if(embedded.surface&&!embedded.layout()){restore();return;}}
#endif
  }
  auto base=brush(DecorationTheme::argb(DecorationTheme::current.title).c_str()),active=brush(DecorationTheme::argb(DecorationTheme::current.selectedTab).c_str());if(!base||!active){enabled=false;return;}
  // Snapshot handles before setters: tree callbacks may add/remove elements.
  std::vector<InstanceHandle> handles;for(auto& pair:nodes)handles.push_back(pair.first);
  // The tab template owns its corner paths, transparent cutouts, close
  // button and content presenters. Never put rectangular background paint
  // on those descendants. Recolor their existing state brushes instead.
  auto rail=[&](InstanceHandle h){
   auto it=nodes.find(h);if(it==nodes.end())return false;
#ifdef SLATE_FIXTURE
   if(it->second.name==L"SlateFixtureTitleRoot")return true;
#endif
   return isTitleNode(h)&&!isTabItemNode(h)&&
    (titleRoot(it->second)||it->second.type==L"Microsoft.UI.Xaml.Controls.TabView"||it->second.name==L"TabContainerGrid");
  };
  for(auto h:handles)if(rail(h)&&!styledBackgrounds.count(h)){
   auto hr=set(h,L"Background",base,true);if(FAILED(hr)){restore();return;}
  }
  for(auto h:handles)if(rail(h)&&!styledBackgrounds.count(h)){
   auto hr=set(h,L"Background",base);log(L"rail h=%llu Background hr=%08lx\n",h,hr);
   if(FAILED(hr)){restore();return;}styledBackgrounds.insert(h);
  }
  for(auto h:handles){auto it=nodes.find(h);if(it!=nodes.end()&&isTabItemNode(h)&&
#ifdef SLATE_EXPLORER
    isTitleNode(h)
#else
    it->second.name==L"LayoutRoot"
#endif
    )styleStates(h);}

  if(!startNativeChrome()){log(L"Embedded chrome could not initialize; restoring instead of partial skin\n");restore();return;}
  if(!reportedApplied){
   log(L"Title backdrop submitted bounds=%ld,%ld..%ld,%ld count=%u error=%lu; native outer contour unchanged\n",embedded.backdrop.bounds.left,embedded.backdrop.bounds.top,embedded.backdrop.bounds.right,embedded.backdrop.bounds.bottom,embedded.backdrop.submissions,embedded.backdrop.error);
   log(L"Caption pixels submitted build=3 counts=%u,%u,%u,%u error=%lu rail=%zu states=%zu\n",embedded.presentations[0],embedded.presentations[1],embedded.presentations[2],embedded.presentations[3],embedded.presentationError,styledBackgrounds.size(),styledStates.size());
   if(embedded.backdrop.error||!embedded.backdrop.submissions||embedded.presentationError||!embedded.presentations[0]||!embedded.presentations[1]||!embedded.presentations[2]||!embedded.presentations[3]||styledBackgrounds.empty()){
    log(L"Caption presentation failed; restoring instead of partial skin\n");restore();return;
   }
   log(L"Applied preview surfaces\n");reportedApplied=acknowledge("applied");
  }
 }
 void clearObjects(){
  // Only the target UI thread may release these apartment-affine references.
  saved.clear();setterValues.clear();keyValues.clear();styledStates.clear();styledBackgrounds.clear();
  retainedBrushes.clear();brushes.clear();pending.clear();nodes.clear();removed.clear();
 }
 void removeNativePaint(){
  clearTitleLayout();
  embedded.stop();
  // No AppWindowTitleBar calls: leave its compositor and colors untouched.
 }
 void restore(){
  enabled=false;reportedApplied=false;restoreFailures=0;removeNativePaint();
  for(auto it=keyValues.rbegin();it!=keyValues.rend();++it)try{it->paint.restorePaint();if(it->frame.Value()==it->paint.replacement)it->frame.Value(it->paint.original);}catch(...){++restoreFailures;}
  for(auto it=setterValues.rbegin();it!=setterValues.rend();++it)try{it->paint.restorePaint();if(it->setter.Value()==it->paint.replacement)it->setter.Value(it->paint.original);}catch(...){++restoreFailures;}
  // No GoToState: the replacement brush also reverts while held by a live state.
  for(auto it=saved.rbegin();it!=saved.rend();++it)restoreSurface(*it);
  if(IsWindow(targetWindow)){
   if(borderSaved&&FAILED(DwmSetWindowAttribute(targetWindow,DWMWA_BORDER_COLOR,&oldBorder,sizeof(oldBorder))))++restoreFailures;
   if(captionSaved&&FAILED(DwmSetWindowAttribute(targetWindow,DWMWA_CAPTION_COLOR,&oldCaption,sizeof(oldCaption))))++restoreFailures;
  }
  dwmSaved=borderSaved=captionSaved=false;
  saved.clear();keyValues.clear();setterValues.clear();styledStates.clear();styledBackgrounds.clear();retainedBrushes.clear();brushes.clear();
  log(L"Restoration completed failures=%u\n",restoreFailures);
  if(lastCommand.find(L"apply")==0)acknowledge("failed");
  else if(lastCommand.find(L"restore")==0)acknowledge(restoreFailures?"failed":"restored");
 }
 void finishStop(HRESULT hr){
  // Invoked by a posted message on the owning UI thread, after Unadvise.
  log(L"Unadvise completed hr=%08lx\n",hr);
  finishing=true;
  // Restoration already completed on the owning UI thread before Unadvise.
  removeNativePaint();clearObjects();
  if(SUCCEEDED(hr)){tree.Reset();diagnostics.Reset();}
  if(controller){auto w=controller;controller=nullptr;DestroyWindow(w);}
  if(!controllerClass.release())log(L"Controller class release error=%lu\n",GetLastError());
  log(L"Stopped on UI thread %lu; journal empty=%d\n",GetCurrentThreadId(),saved.empty()&&setterValues.empty()&&keyValues.empty());
  bool clean=SUCCEEDED(hr)&&!restoreFailures;
  acknowledge(clean?"stopped":"failed");
#if defined(SLATE_MANAGED) && !defined(SLATE_EXPLORER)
  managedLease.close();
#elif defined(SLATE_MANAGED) && defined(SLATE_EXPLORER) && !defined(SLATE_FIXTURE)
  if(explorerSession.controller){CloseHandle(explorerSession.controller);explorerSession.controller=nullptr;}
#endif
  cleanupComplete.store(clean,std::memory_order_release);
 }
 void stop(){
  if(stopped.exchange(true))return;
  // Lease/scope loss can happen before tick reads the prepublished apply.
  // Capture only the request identity here; never apply after scope ended.
  auto request=SlatePreviewStatus::cleanupRequest(logPath.substr(0,logPath.find_last_of(L"\\")+1)+L"command.txt");
  if(!request.empty())lastCommand=request;
  enabled=false;if(controller)KillTimer(controller,1);
  // Restore while diagnostics and native state machinery are still available.
  // Only after restoration may the worker disconnect its callback service.
  if(IsWindow(targetWindow))try{restore();}catch(...){++restoreFailures;log(L"Pre-unadvise restore failed\n");}
  log(L"Pre-unadvise restoration failures=%u\n",restoreFailures);
  // Callback gate is closed before Unadvise. Keep controller alive until its
  // completion, and never release XAML objects from the MTA worker.
  if(!tree){finishStop(S_OK);return;}
  struct StopWork{ComPtr<Watcher> owner;ComPtr<IVisualTreeService2> service;HWND reply;};
  auto work=new StopWork{this,tree,controller};
  auto worker=CreateThread(nullptr,0,[](void* p)->DWORD{
   auto job=static_cast<StopWork*>(p);auto init=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
   auto hr=SUCCEEDED(init)?job->service->UnadviseVisualTreeChange(job->owner.Get()):init;
   if(!PostMessageW(job->reply,StopComplete,static_cast<WPARAM>(hr),0))job->owner->log(L"Target UI thread ended before stop acknowledgement\n");
   delete job;if(SUCCEEDED(init))CoUninitialize();return 0;
  },work,0,nullptr);
  if(worker)CloseHandle(worker);else{delete work;log(L"Cannot start Unadvise worker; callback remains gated\n");finishStop(HRESULT_FROM_WIN32(GetLastError()));}
 }
 void tick(){if(busy||stopped)return;busy=true;auto start=GetTickCount64();if(!firstTick)firstTick=start;if(!reportedApplied)++startupTicks;struct Reset{Watcher* self;ULONGLONG start;~Reset(){self->finishTick(start);}} reset{this,start};beginTick();drainChanges();
#if defined(SLATE_MANAGED) && !defined(SLATE_EXPLORER)
  if(!managedLease.valid()){log(L"Decoration controller or target scope ended; removing adapter\n");stop();return;}
#endif
#if defined(SLATE_EXPLORER) && !defined(SLATE_FIXTURE)
  if(!explorerSession.valid()){log(L"Explorer scope or controller lifetime ended; removing adapter\n");stop();return;}
#endif
  if(!IsWindow(targetWindow)||GetWindowThreadProcessId(targetWindow,nullptr)!=targetThread){stop();return;}
  auto path=logPath.substr(0,logPath.find_last_of(L"\\")+1)+L"command.txt";std::wifstream file(path);std::wstring command;std::getline(file,command);
  if(!command.empty()&&command!=lastCommand){lastCommand=command;log(L"command %s\n",command.c_str());
   if(command.find(L"restore")==0)restore();else if(command.find(L"stop")==0){stop();return;}
   else if(command.find(L"dump")==0){std::vector<InstanceHandle> handles;for(auto& p:nodes)if(isTitleNode(p.first))handles.push_back(p.first);for(auto h:handles)dump(h);}
   else if(command.find(L"apply")==0){enabled=true;acknowledge("applying");}
  }
  if(saved.size()+setterValues.size()+keyValues.size()>2048){log(L"Prototype journal limit reached; restoring\n");restore();return;}
  if(enabled)apply();
 }
 HRESULT STDMETHODCALLTYPE OnVisualTreeChange(ParentChildRelation relation,VisualElement e,VisualMutationType mutation) override {
  if(GetCurrentThreadId()!=targetThread||stopped.load()||!IsWindow(targetWindow))return S_OK;
  try{pending.push_back({relation.Parent,e.Handle,{relation.Parent,e.Type?e.Type:L"",e.Name?e.Name:L""},mutation==Add});ensureController();queueStartup();trace(L"%d tid=%lu parent=%llu handle=%llu type=%s name=%s\n",int(mutation),GetCurrentThreadId(),relation.Parent,e.Handle,e.Type?e.Type:L"",e.Name?e.Name:L"");
#ifdef SLATE_EXPLORER
   if(mutation==Add&&e.Type&&wcsstr(e.Type,L"TabView"))log(L"Explorer tab structure type=%s templateName=%s\n",e.Type,e.Name?e.Name:L"");
#endif
  }catch(...){}return S_OK;
 }
 HRESULT STDMETHODCALLTYPE OnElementStateChanged(InstanceHandle,VisualElementState,LPCWSTR)override{return S_OK;}
};
// Each target owns its journal, geometry, lease and UI-thread callback. The
// registry retains failed cleanup; only fully disconnected entries can be reused.
static std::mutex registryMutex;
static std::vector<ComPtr<Watcher>> watchers;
static std::string themeBytes;
class Site:public RuntimeClass<RuntimeClassFlags<ClassicCom>,IObjectWithSite>{
 ComPtr<IUnknown> site;
public:
 HRESULT STDMETHODCALLTYPE SetSite(IUnknown* value)override{
  if(!value){site.Reset();return S_OK;}
  wchar_t exe[32768];GetModuleFileNameW(nullptr,exe,_countof(exe));auto name=wcsrchr(exe,L'\\');
  if(!name||_wcsicmp(name+1,TargetExe))return E_ACCESSDENIED;
  std::lock_guard<std::mutex> guard(registryMutex);
  watchers.erase(std::remove_if(watchers.begin(),watchers.end(),[](auto const& w){return w->cleanupComplete.load(std::memory_order_acquire);}),watchers.end());
  // Failed UI-thread cleanup stays retained rather than releasing apartment
  // objects unsafely. Bound that retention even across many closed windows.
  if(watchers.size()>=64)return HRESULT_FROM_WIN32(ERROR_TOO_MANY_SESS);
#if !defined(SLATE_AUTOMATIC) || !defined(SLATE_EXPLORER)
  if(!watchers.empty())return E_UNEXPECTED;
#endif
  HMODULE pinned=nullptr;if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,reinterpret_cast<LPCWSTR>(&registryMutex),&pinned))return HRESULT_FROM_WIN32(GetLastError());
  site=value;ComPtr<IXamlDiagnostics> diagnostics;HRESULT hr=site.As(&diagnostics);if(FAILED(hr))return hr;
  BSTR data=nullptr;hr=diagnostics->GetInitializationData(&data);if(FAILED(hr)||!data)return E_INVALIDARG;
  std::wstring config=data;SysFreeString(data);auto first=config.find(L'|'),second=config.find(L'|',first+1);if(first==std::wstring::npos||second==std::wstring::npos)return E_INVALIDARG;
  auto w=Make<Watcher>();
  w->targetWindow=reinterpret_cast<HWND>(_wcstoui64(config.c_str(),nullptr,10));w->targetThread=wcstoul(config.c_str()+first+1,nullptr,10);w->logPath=config.substr(second+1);
  DWORD pid=0;wchar_t title[256]={};GetWindowTextW(w->targetWindow,title,256);
  if(GetWindowThreadProcessId(w->targetWindow,&pid)!=w->targetThread||pid!=GetCurrentProcessId())return E_ACCESSDENIED;
  // One XAML root per title-bar thread remains mandatory. Other UI threads
  // receive their own callback and never share retained XAML references.
  for(auto const& active:watchers)if(active->targetThread==w->targetThread||active->targetWindow==w->targetWindow)return E_UNEXPECTED;
#ifdef SLATE_MANAGED
  try{
   auto path=w->logPath.substr(0,w->logPath.find_last_of(L'\\')+1)+L"decoration.ini";
   auto theme=DecorationTheme::load(path);std::ifstream file(path,std::ios::binary);std::string bytes((std::istreambuf_iterator<char>(file)),{});
   if(!watchers.empty()&&bytes!=themeBytes)return E_ACCESSDENIED;
   if(watchers.empty()){DecorationTheme::current=std::move(theme);themeBytes=bytes;}
   w->log(L"Decoration theme loaded: %hs\n",DecorationTheme::current.name.c_str());
  }catch(const std::exception& e){w->log(L"Decoration theme rejected: %hs\n",e.what());return E_INVALIDARG;}
#endif
#if defined(SLATE_MANAGED) && !defined(SLATE_EXPLORER)
  if(!w->managedLease.read(w->logPath.substr(0,w->logPath.find_last_of(L'\\')+1),w->targetWindow))return E_ACCESSDENIED;
#endif
#if defined(SLATE_EXPLORER) && !defined(SLATE_FIXTURE)
  if(!w->explorerSession.read(w->logPath.substr(0,w->logPath.find_last_of(L'\\')+1),w->targetWindow))return E_ACCESSDENIED;
#elif !defined(SLATE_AUTOMATIC)
  if(!wcsstr(title,L"SLATE-Notepad-Prototype-B.txt"))return E_ACCESSDENIED;
#endif
  struct Count{Watcher* self;bool shared=false;} count{w.Get()};
  EnumWindows([](HWND other,LPARAM context)->BOOL{auto& c=*reinterpret_cast<Count*>(context);DWORD owner=0;GetWindowThreadProcessId(other,&owner);wchar_t cls[100]={};GetClassNameW(other,cls,100);if(owner==GetCurrentProcessId()&&other!=c.self->targetWindow&&!wcscmp(cls,TargetClass)&&c.self->competingFrame(other))c.shared=true;return TRUE;},reinterpret_cast<LPARAM>(&count));
  if(count.shared)return E_ACCESSDENIED;
  w->log(L"Attached window-scoped adapter pid=%lu target=%p thread=%lu\n",GetCurrentProcessId(),w->targetWindow,w->targetThread);
  w->diagnostics=diagnostics;hr=site.As(&w->tree);if(FAILED(hr))return hr;
  watchers.push_back(w);
  w->AddRef();HANDLE thread=CreateThread(nullptr,0,[](void* context)->DWORD{auto callback=static_cast<Watcher*>(context);CoInitializeEx(nullptr,COINIT_MULTITHREADED);auto result=callback->tree->AdviseVisualTreeChange(callback);callback->log(L"Advise hr=%08lx\n",result);callback->Release();CoUninitialize();return 0;},w.Get(),0,nullptr);
  if(!thread){w->Release();watchers.pop_back();return HRESULT_FROM_WIN32(GetLastError());}CloseHandle(thread);return S_OK;
 }
 HRESULT STDMETHODCALLTYPE GetSite(REFIID iid,void** out)override{return site?site->QueryInterface(iid,out):E_FAIL;}
};
class Factory:public RuntimeClass<RuntimeClassFlags<ClassicCom>,IClassFactory>{public:
 HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer,REFIID iid,void** out)override{if(outer)return CLASS_E_NOAGGREGATION;auto object=Make<Site>();return object?object->QueryInterface(iid,out):E_OUTOFMEMORY;}
 HRESULT STDMETHODCALLTYPE LockServer(BOOL)override{return S_OK;}
};
STDAPI DllGetClassObject(REFCLSID cls,REFIID iid,void** out){if(cls!=SlatePrototypeClsid)return CLASS_E_CLASSNOTAVAILABLE;auto factory=Make<Factory>();return factory->QueryInterface(iid,out);}
// Notepad shares a process across windows. Pin this small prototype DLL for
// process lifetime; 'stop' restores values and unregisters its callback/timer.
// No persistence, registry changes or system-wide hooks.
STDAPI DllCanUnloadNow(){return S_FALSE;}
