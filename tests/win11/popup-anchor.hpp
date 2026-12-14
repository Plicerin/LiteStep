#pragma once
#include <windows.h>
#include <algorithm>
inline POINT popupButtonPosition(RECT button,RECT work,int width,int height){
    LONG x=(std::max)(work.left,(std::min)(button.left,work.right-width));
    int above=button.top-work.top,below=work.bottom-button.bottom;
    LONG y=above>=below?button.top-height:button.bottom;
    y=(std::max)(work.top,(std::min)(y,work.bottom-height));
    return {x,y};
}
