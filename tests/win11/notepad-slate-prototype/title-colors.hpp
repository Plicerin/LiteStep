#pragma once
#include <winrt/Windows.Foundation.h>
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Content.h>
#include <winrt/Microsoft.UI.Windowing.h>

namespace SlatePreview {
// Color-only transaction. No title-height, drag-region, presenter, window
// style or tab layout changes. Optional colors retain their original nulls.
struct TitleColors {
 using Color=winrt::Windows::UI::Color;
 using Optional=winrt::Windows::Foundation::IReference<Color>;
 winrt::Microsoft::UI::Windowing::AppWindowTitleBar bar{nullptr};
 Optional old[10]{};bool pending[10]{};
 HRESULT lastError=S_OK;
 static bool equal(Optional const& a,Optional const& b){
  if(!a||!b)return bool(a)==bool(b);auto x=a.Value(),y=b.Value();return x.A==y.A&&x.R==y.R&&x.G==y.G&&x.B==y.B;
 }
 Optional get(unsigned i){switch(i){
  case 0:return bar.BackgroundColor();case 1:return bar.InactiveBackgroundColor();
  case 2:return bar.ButtonBackgroundColor();case 3:return bar.ButtonInactiveBackgroundColor();
  case 4:return bar.ButtonHoverBackgroundColor();case 5:return bar.ButtonPressedBackgroundColor();
  case 6:return bar.ButtonForegroundColor();case 7:return bar.ButtonInactiveForegroundColor();
  case 8:return bar.ButtonHoverForegroundColor();default:return bar.ButtonPressedForegroundColor();}}
 void set(unsigned i,Optional const& v){switch(i){
  case 0:bar.BackgroundColor(v);break;case 1:bar.InactiveBackgroundColor(v);break;
  case 2:bar.ButtonBackgroundColor(v);break;case 3:bar.ButtonInactiveBackgroundColor(v);break;
  case 4:bar.ButtonHoverBackgroundColor(v);break;case 5:bar.ButtonPressedBackgroundColor(v);break;
  case 6:bar.ButtonForegroundColor(v);break;case 7:bar.ButtonInactiveForegroundColor(v);break;
  case 8:bar.ButtonHoverForegroundColor(v);break;default:bar.ButtonPressedForegroundColor(v);break;}}
 Optional replacement(unsigned i){return Color{static_cast<uint8_t>(i<6?255:0),32,42,53};}
 bool apply(winrt::Microsoft::UI::Xaml::XamlRoot const& root){
  if(bar){for(bool value:pending)if(!value)return false;return true;}
  try{
   auto app=winrt::Microsoft::UI::Windowing::AppWindow::GetFromWindowId(root.ContentIslandEnvironment().AppWindowId());
   if(!app){lastError=E_NOINTERFACE;return false;}bar=app.TitleBar();
   for(unsigned i=0;i<10;++i)old[i]=get(i);
   for(unsigned i=0;i<10;++i){set(i,replacement(i));pending[i]=true;}
   return true;
  }catch(winrt::hresult_error const& e){lastError=e.code();restore();return false;}
   catch(...){lastError=E_FAIL;restore();return false;}
 }
 bool restore(){
  bool ok=true;
  if(bar)for(int i=9;i>=0;--i)if(pending[i]){try{if(equal(get(i),replacement(i)))set(i,old[i]);pending[i]=false;}catch(...){ok=false;}}
  // Retain failed entries for a subsequent restore, rather than losing them.
  if(ok){bar=nullptr;for(auto& v:old)v=nullptr;}return ok;
 }
};
}
