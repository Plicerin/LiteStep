#pragma once
#include "../nShared/IPainter.hpp"
#include "../nShared/Settings.hpp"
#include "../nShared/Factories.h"
#include <dwrite.h>
#include <string>
#include <algorithm>
class PopupBrand : public IPainter {
    int width=0;float height=0,fontSize=24;
    std::wstring text,font;
    D2D1_COLOR_F background={},foreground={};
    ID2D1SolidColorBrush *back=nullptr,*ink=nullptr;
    IDWriteTextFormat* format=nullptr;IDWriteTextLayout* layout=nullptr;
    static D2D1_COLOR_F color(Settings* settings,LPCWSTR key,LPCWSTR fallback){wchar_t value[32]={};settings->GetString(key,value,32,fallback);auto argb=wcstoul(value+(value[0]==L'#'),nullptr,16);return D2D1::ColorF(argb&0xFFFFFF,1.0f);}
public:
    ~PopupBrand(){DiscardDeviceResources();if(layout)layout->Release();if(format)format->Release();}
    int Load(Settings* settings,bool root){
        width=root?(std::max)(0,(std::min)(160,settings->GetInt(L"BrandWidth",0))):0;
        wchar_t value[128]={};settings->GetString(L"BrandText",value,128,L"LiteStep");text=value;
        settings->GetString(L"BrandFont",value,128,L"Segoe UI");font=value;
        fontSize=float((std::max)(8,(std::min)(96,settings->GetInt(L"BrandFontSize",24))));
        background=color(settings,L"BrandColor",L"#FF111821");foreground=color(settings,L"BrandTextColor",L"#FFB8CBE2");
        return width;
    }
    void DiscardDeviceResources()override{if(back)back->Release();if(ink)ink->Release();back=ink=nullptr;}
    HRESULT ReCreateDeviceResources(ID2D1RenderTarget* target)override{
        DiscardDeviceResources();if(!target||!width)return S_OK;
        HRESULT hr=target->CreateSolidColorBrush(background,&back);if(FAILED(hr))return hr;
        hr=target->CreateSolidColorBrush(foreground,&ink);if(FAILED(hr))return hr;
        if(!format){IDWriteFactory* factory=nullptr;hr=Factories::GetDWriteFactory(reinterpret_cast<void**>(&factory));if(FAILED(hr))return hr;
            hr=factory->CreateTextFormat(font.c_str(),nullptr,DWRITE_FONT_WEIGHT_BOLD,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,fontSize,L"",&format);
            if(SUCCEEDED(hr)){format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);}}
        return hr;
    }
    void UpdatePosition(D2D1_RECT_F position)override{height=position.bottom-position.top;if(layout){layout->Release();layout=nullptr;}}
    bool UpdateDWMColor(ARGB,ID2D1RenderTarget*)override{return false;}
    void Paint(ID2D1RenderTarget* target)override{
        if(!width||!back||!ink||height<=0)return;
        target->FillRectangle(D2D1::RectF(0,0,float(width),height),back);
        float inset=(std::max)(8.0f,width*.3f);
        if(!format||height<=2*inset)return;
        if(!layout){IDWriteFactory* factory=nullptr;if(FAILED(Factories::GetDWriteFactory(reinterpret_cast<void**>(&factory))))return;
            if(FAILED(factory->CreateTextLayout(text.c_str(),UINT32(text.size()),format,height-2*inset,float(width),&layout)))return;
            DWRITE_TEXT_METRICS metrics={};layout->GetMetrics(&metrics);
            if(metrics.widthIncludingTrailingWhitespace>height-2*inset)layout->SetFontSize(fontSize*(height-2*inset)/metrics.widthIncludingTrailingWhitespace,{0,UINT32(text.size())});}
        D2D1_MATRIX_3X2_F original;target->GetTransform(&original);auto antialias=target->GetTextAntialiasMode();
        target->PushAxisAlignedClip(D2D1::RectF(0,0,float(width),height),D2D1_ANTIALIAS_MODE_ALIASED);
        target->SetTransform(D2D1::Matrix3x2F::Rotation(-90)*D2D1::Matrix3x2F::Translation(0,height-inset)*original);
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        target->DrawTextLayout(D2D1::Point2F(0,0),layout,ink,D2D1_DRAW_TEXT_OPTIONS_CLIP);
        target->SetTextAntialiasMode(antialias);target->SetTransform(original);target->PopAxisAlignedClip();
    }
};
