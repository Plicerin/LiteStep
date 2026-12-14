#pragma once
#include "fluent-menu-paths.hpp"
#include <algorithm>
#include <cmath>
namespace FluentMenu {
inline D2D1_RECT_F bounds(D2D1_RECT_F row,float size,float inset){
    float edge=(std::min)(size,(std::max)(0.f,row.bottom-row.top));
    float x=std::floor(row.left+inset),y=std::floor(row.top+(row.bottom-row.top-edge)/2.f);
    return D2D1::RectF(x,y,x+edge,y+edge);
}
inline void draw(ID2D1RenderTarget* target,ID2D1PathGeometry* shape,ID2D1Brush* brush,D2D1_RECT_F row,float size,float inset){
    if(!shape||!brush)return;
    auto box=bounds(row,size,inset);float edge=box.right-box.left;if(edge<=0)return;
    D2D1_MATRIX_3X2_F original;target->GetTransform(&original);
    auto aa=target->GetAntialiasMode();target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    target->SetTransform(D2D1::Matrix3x2F::Scale(edge/20.f,edge/20.f)*D2D1::Matrix3x2F::Translation(box.left,box.top)*original);
    target->FillGeometry(shape,brush);target->SetTransform(original);target->SetAntialiasMode(aa);
}
}
