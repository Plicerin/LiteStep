#pragma once
#include <windows.h>
#include <string>
#include <sstream>
#include <vector>
#include <cwctype>
#include "DesktopProtocol.hpp"
namespace nVWM {
struct KeyBinding {UINT modifiers=MOD_NOREPEAT,key=0;VWMDesktop::Command command;int desktop=0;ATOM id=0;};
inline std::wstring hotkeyAtomName(size_t slot){return L"LiteStep.nVWM.Hotkey.1."+std::to_wstring(slot);}
inline bool parseHotkey(const std::wstring& text,KeyBinding& binding){
    binding.modifiers=MOD_NOREPEAT;binding.key=0;
    if(text.empty()||_wcsicmp(text.c_str(),L"none")==0)return true;
    std::wistringstream words(text);std::wstring word;
    while(words>>word){
        for(auto& c:word)c=static_cast<wchar_t>(towupper(c));
        UINT modifier=word==L"CTRL"?MOD_CONTROL:word==L"ALT"?MOD_ALT:word==L"SHIFT"?MOD_SHIFT:word==L"WIN"?MOD_WIN:0;
        if(modifier){if(binding.modifiers&modifier)return false;binding.modifiers|=modifier;continue;}
        if(binding.key)return false;
        if(word==L"LEFT")binding.key=VK_LEFT;
        else if(word==L"RIGHT")binding.key=VK_RIGHT;
        else if(word.size()==1&&((word[0]>=L'A'&&word[0]<=L'Z')||(word[0]>=L'0'&&word[0]<=L'9')))binding.key=word[0];
        else if(word.size()>=2&&word[0]==L'F'){
            wchar_t* end=nullptr;long value=wcstol(word.c_str()+1,&end,10);
            if(*end||value<1||value>24||value==12)return false;binding.key=VK_F1+static_cast<UINT>(value)-1;
        }else return false;
    }
    return binding.key&&(binding.modifiers&(MOD_CONTROL|MOD_ALT|MOD_WIN));
}
class Hotkeys {
    HWND window=nullptr;
    std::vector<KeyBinding> bindings;
public:
    using Read=BOOL(__cdecl*)(LPCWSTR,LPWSTR,LPCWSTR,UINT);
    ~Hotkeys(){clear();}
    void clear(){for(const auto& binding:bindings){if(window)UnregisterHotKey(window,binding.id);GlobalDeleteAtom(binding.id);}bindings.clear();window=nullptr;}
    bool add(Read read,const wchar_t* name,const wchar_t* fallback,VWMDesktop::Command command,int desktop=0){
        wchar_t text[128]={};read(name,text,fallback,_countof(text));KeyBinding binding;binding.command=command;binding.desktop=desktop;
        if(!parseHotkey(text,binding))return false;if(!binding.key)return true;
        binding.id=GlobalAddAtomW(hotkeyAtomName(bindings.size()+1).c_str());
        if(!binding.id)return false;
        if(!RegisterHotKey(window,binding.id,binding.modifiers,binding.key)){GlobalDeleteAtom(binding.id);return false;}
        bindings.push_back(binding);return true;
    }
    bool start(HWND target,Read read,int count){
        clear();window=target;
        bool ok=add(read,L"nVWMNextHotkey",L"CTRL ALT RIGHT",VWMDesktop::Next)
            &&add(read,L"nVWMPreviousHotkey",L"CTRL ALT LEFT",VWMDesktop::Previous)
            &&add(read,L"nVWMMoveNextHotkey",L"CTRL ALT SHIFT RIGHT",VWMDesktop::MoveActiveNext)
            &&add(read,L"nVWMMovePreviousHotkey",L"CTRL ALT SHIFT LEFT",VWMDesktop::MoveActivePrevious);
        for(int desktop=1;ok&&desktop<=count&&desktop<=9;++desktop){
            auto name=L"nVWMDesktop"+std::to_wstring(desktop)+L"Hotkey";
            auto fallback=L"CTRL ALT "+std::to_wstring(desktop);
            ok=add(read,name.c_str(),fallback.c_str(),VWMDesktop::Select,desktop);
        }
        if(!ok)clear();return ok;
    }
    const KeyBinding* get(WPARAM id)const{for(const auto& binding:bindings)if(binding.id==id)return &binding;return nullptr;}
    int size()const{return static_cast<int>(bindings.size());}
};
}
