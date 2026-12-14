#pragma once
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <stdexcept>
#include <algorithm>
namespace DecorationTheme {
struct Theme {
 std::string name;
 bool bevel=true;
 int width=39,height=26,gap=5,right=8,radius=4,bevelWidth=1,glyphSize=4,glyphStroke=1,pressOffset=1;
 int inactiveMix=45,disabledMix=150,hoverMix=30;
 COLORREF title=0,selectedTab=0,hoverTab=0,highlight=0,shadow=0,inactive=0,hover=0,disabledInk=0;
 COLORREF face[3]{},ink[3]{};
};
inline std::string trim(std::string s){auto b=s.find_first_not_of(" \t\r\n");return b==std::string::npos?"":s.substr(b,s.find_last_not_of(" \t\r\n")-b+1);}
inline Theme load(const std::filesystem::path& file){
 std::ifstream input(file,std::ios::binary);if(!input)throw std::runtime_error("Decoration theme file is missing");
 input.seekg(0,std::ios::end);auto length=input.tellg();if(length<0||length>32768)throw std::runtime_error("Decoration theme exceeds 32 KiB");input.seekg(0);
 std::map<std::string,std::string> values;std::string line,section;
 while(std::getline(input,line)){
  line=trim(line);if(line.empty()||line[0]==';'||line[0]=='#')continue;
  if(line.front()=='['&&line.back()==']'){section=line.substr(1,line.size()-2);if(section!="Decoration"&&section!="Minimize"&&section!="Maximize"&&section!="Close")throw std::runtime_error("Unknown decoration theme section");continue;}
  auto eq=line.find('=');if(section.empty()||eq==std::string::npos)throw std::runtime_error("Invalid decoration theme syntax");
  auto key=section+"."+trim(line.substr(0,eq));if(!values.emplace(key,trim(line.substr(eq+1))).second)throw std::runtime_error("Duplicate decoration theme key: "+key);
 }
 auto take=[&](std::string key){auto i=values.find(key);if(i==values.end())throw std::runtime_error("Missing decoration theme key: "+key);auto v=i->second;values.erase(i);return v;};
 auto integer=[&](const char* key,int low,int high){auto v=take(std::string("Decoration.")+key);if(v.empty()||v.find_first_not_of("0123456789")!=std::string::npos||v.size()>5)throw std::runtime_error("Invalid theme integer");int n=std::stoi(v);if(n<low||n>high)throw std::runtime_error(std::string("Theme metric out of range: ")+key);return n;};
 auto color=[&](std::string key){auto v=take(key);if(v.size()!=7||v[0]!='#'||v.find_first_not_of("0123456789abcdefABCDEF",1)!=std::string::npos)throw std::runtime_error("Expected opaque #RRGGBB color: "+key);auto c=std::stoul(v.substr(1),nullptr,16);return RGB((c>>16)&255,(c>>8)&255,c&255);};
 Theme t;if(take("Decoration.Version")!="1")throw std::runtime_error("Unsupported decoration theme version");
 t.name=take("Decoration.Name");if(t.name.empty()||t.name.size()>64||t.name.find_first_of("\r\n\t")!=std::string::npos)throw std::runtime_error("Invalid theme name");
 auto finish=take("Decoration.Finish");if(finish!="bevel"&&finish!="flat")throw std::runtime_error("Unknown button finish");t.bevel=finish=="bevel";
 t.width=integer("ButtonWidth",24,60);t.height=integer("ButtonHeight",18,36);t.gap=integer("ButtonGap",0,12);t.right=integer("RightInset",0,20);t.radius=integer("ButtonRadius",0,10);t.bevelWidth=integer("BevelWidth",1,3);t.glyphSize=integer("GlyphSize",3,6);t.glyphStroke=integer("GlyphStroke",1,2);t.pressOffset=integer("PressOffset",0,2);
 t.inactiveMix=integer("InactiveMix",0,255);t.disabledMix=integer("DisabledMix",0,255);t.hoverMix=integer("HoverMix",0,255);
 t.title=color("Decoration.TitleColor");t.selectedTab=color("Decoration.SelectedTabColor");t.hoverTab=color("Decoration.HoverTabColor");t.highlight=color("Decoration.HighlightColor");t.shadow=color("Decoration.ShadowColor");t.inactive=color("Decoration.InactiveMixColor");t.hover=color("Decoration.HoverMixColor");t.disabledInk=color("Decoration.DisabledGlyphColor");
 const char* sections[]={"Minimize","Maximize","Close"};for(int i=0;i<3;++i){t.face[i]=color(std::string(sections[i])+".FaceColor");t.ink[i]=color(std::string(sections[i])+".GlyphColor");}
 if(!values.empty())throw std::runtime_error("Unknown decoration theme key: "+values.begin()->first);
 if(2*t.radius>t.height||2*t.glyphSize+2*t.pressOffset+4>t.height)throw std::runtime_error("Theme shape or glyph does not fit the button");
 return t;
}
inline RECT buttonRect(const Theme& t,RECT client,int which,UINT dpi,LONG bottom){
 auto px=[&](int n){return MulDiv(n,dpi,96);};LONG w=px(t.width),h=static_cast<LONG>((static_cast<long long>(t.height)*dpi)/96);
 LONG right=client.right-px(t.right)-(2-which)*(w+px(t.gap)),top=(bottom-h)/2;return {right-w,top,right,top+h};
}
inline std::wstring argb(COLORREF c){wchar_t text[16];swprintf_s(text,L"#FF%02X%02X%02X",GetRValue(c),GetGValue(c),GetBValue(c));return text;}
// A theme is immutable for one attachment. Cache keys may therefore depend on
// dimensions and interaction state alone. New design => fresh app attachment.
inline Theme current;
}
