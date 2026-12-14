#define SLATE_MANAGED
#include "../../tests/win11/notepad-slate-prototype/embedded-caption.hpp"
#include <cstdio>
#include <vector>
static unsigned checks=0;
static void check(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
static unsigned long long pixels(HDC dc,int w,int h){unsigned long long hash=1469598103934665603ULL;for(int y=0;y<h;++y)for(int x=0;x<w;++x){hash^=GetPixel(dc,x,y);hash*=1099511628211ULL;}return hash;}
int wmain(int argc,wchar_t**argv){
 try{
  if(argc==3&&!wcscmp(argv[1],L"--check")){auto t=DecorationTheme::load(argv[2]);printf("PASS: decoration v1 theme %s\n",t.name.c_str());return 0;}
  if(argc!=4||wcscmp(argv[1],L"--test"))return 2;
  std::filesystem::path themes=argv[2],out=argv[3];std::filesystem::create_directories(out);
  Gdiplus::GdiplusStartupInput init;ULONG_PTR token;check(Gdiplus::GdiplusStartup(&token,&init,nullptr)==Gdiplus::Ok,"GDI+ initialization");
  auto screen=GetDC(nullptr),dc=CreateCompatibleDC(screen);auto bitmap=CreateCompatibleBitmap(screen,840,530);auto old=SelectObject(dc,bitmap);
  SetDCBrushColor(dc,RGB(22,25,29));RECT area{0,0,840,530};FillRect(dc,&area,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(240,240,240));
  auto font=CreateFontW(-16,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe UI");auto oldFont=SelectObject(dc,font);
  const wchar_t* names[]={L"SLATE",L"EMBER",L"AERO"};unsigned long long designHash[3]{};
  for(int k=0;k<3;++k){auto t=DecorationTheme::load(themes/names[k]/L"decoration.ini");DecorationTheme::current=t;
   for(UINT dpi:{96u,120u,144u,192u}){RECT client{0,0,1800,700},native[3]{},faces[3]{},coverage{};for(int i=0;i<3;++i)native[i]={1800-(3-i)*MulDiv(48,dpi,96),0,1800-(2-i)*MulDiv(48,dpi,96),MulDiv(30,dpi,96)};
    check(SlatePreview::EmbeddedCaption::slateFaces(client,MulDiv(42,dpi,96),dpi,native,faces,coverage),"theme geometry fits existing host reservation");
    for(int i=0;i<3;++i){auto expected=DecorationTheme::buttonRect(t,client,i,dpi,MulDiv(42,dpi,96));check(EqualRect(&expected,&faces[i]),"adapter consumes theme metrics without application-specific style branches");}
    auto canvas=CreateCompatibleDC(screen);auto art=CreateCompatibleBitmap(screen,160,100);auto prior=SelectObject(canvas,art);
    for(int i=0;i<3;++i)for(int state=0;state<5;++state){RECT rect{0,0,faces[i].right-faces[i].left,faces[i].bottom-faces[i].top};check(DecorationRaster::draw(t,canvas,rect,i,state==2,state==1,state==4,state!=3,i==1,dpi),"all glyphs/states rasterize at each DPI without scaling bitmaps");}
    SelectObject(canvas,prior);DeleteObject(art);DeleteDC(canvas);
    auto oversize=t;oversize.width=60;DecorationTheme::current=oversize;check(!SlatePreview::EmbeddedCaption::slateFaces(client,MulDiv(42,dpi,96),dpi,native,faces,coverage),"oversized design rejected instead of covering tabs");DecorationTheme::current=t;
   }
   TextOutW(dc,18,18+k*170,names[k],static_cast<int>(wcslen(names[k])));
   const wchar_t* states[]={L"Normal",L"Hover",L"Pressed",L"Inactive",L"Disabled"};
   for(int state=0;state<5;++state){int x=18+state*164,y=52+k*170;TextOutW(dc,x,y,states[state],static_cast<int>(wcslen(states[state])));for(int i=0;i<3;++i){RECT r{x+i*52,y+27,x+i*52+MulDiv(t.width,120,96),y+27+t.height*120/96};check(DecorationRaster::draw(t,dc,r,i,state==2,state==1,state==4,state!=3,false,120),"render each theme/state at native pixel size");}}
   auto sample=CreateCompatibleDC(screen);auto b=CreateCompatibleBitmap(screen,80,60);auto previous=SelectObject(sample,b);std::set<unsigned long long> hashes;
   RECT r{0,0,MulDiv(t.width,120,96),t.height*120/96};
   for(int state=0;state<5;++state){check(DecorationRaster::draw(t,sample,r,2,state==2,state==1,state==4,state!=3,false,120),"state rasterization");hashes.insert(pixels(sample,r.right,r.bottom));}
   check(hashes.size()==5,"normal/hover/press/inactive/disabled are visually distinct");designHash[k]=*hashes.begin();SelectObject(sample,previous);DeleteObject(b);DeleteDC(sample);
  }
  check(designHash[0]!=designHash[1]&&designHash[2]!=designHash[1]&&designHash[2]!=designHash[0],"same renderer produces different artwork from different data");
  {Gdiplus::Bitmap image(bitmap,nullptr);UINT count=0,size=0;Gdiplus::GetImageEncodersSize(&count,&size);std::vector<BYTE> data(size);auto enc=reinterpret_cast<Gdiplus::ImageCodecInfo*>(data.data());Gdiplus::GetImageEncoders(count,size,enc);bool saved=false;for(UINT i=0;i<count;++i)if(!wcscmp(enc[i].MimeType,L"image/png"))saved=image.Save((out/L"decoration-designs.png").c_str(),&enc[i].Clsid)==Gdiplus::Ok;check(saved,"write design contact sheet");}
  SelectObject(dc,oldFont);DeleteObject(font);SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);ReleaseDC(nullptr,screen);Gdiplus::GdiplusShutdown(token);
  std::ifstream good(themes/L"SLATE"/L"decoration.ini");std::string text((std::istreambuf_iterator<char>(good)),{});
  auto reject=[&](std::string bad){auto file=out/L"invalid.ini";{std::ofstream f(file);f<<bad;}bool rejected=false;try{DecorationTheme::load(file);}catch(...){rejected=true;}check(rejected,"invalid themes fail closed");};
  reject(text+"\nUnknown=value\n");reject(text+"\n[Decoration]\nVersion=1\n");auto bad=text;bad.replace(bad.find("Version=1"),9,"Version=2");reject(bad);bad=text;bad.replace(bad.find("ButtonWidth=39"),14,"ButtonWidth=-1");reject(bad);bad=text;bad.replace(bad.find("#202A35"),7,"#oops!!");reject(bad);reject("");
  printf("PASS: strict theme parsing, three data-driven designs, four DPIs, unsafe geometry rejection, five interaction states; checks=%u\n",checks);return 0;
 }catch(std::exception const& e){printf("FAIL: %s\n",e.what());return 1;}
}
