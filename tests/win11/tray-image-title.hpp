#pragma once
#include "Factories.h"
#include "Settings.hpp"
#include <dwrite.h>
#include <cmath>

// Optional native caption for a skin with lettering baked into its image.
// All coordinates refer to the DPI-normalized image, in physical pixels.
// Paint a clean column from that same image over the lettering; source art is untouched.
class TrayImageTitle {
    wchar_t text[128] = {};
    IDWriteTextFormat* format = nullptr;
    D2D1_RECT_F cover = {};
    float sampleX = 0;
public:
    ~TrayImageTitle() { if (format) format->Release(); }
    void Load(const ::Settings* settings) {
        settings->GetString(L"ImageTitle", text, _countof(text), L"");
        if (!text[0]) return;
        cover = D2D1::RectF(settings->GetFloat(L"ImageTitleLeft", 0),
            settings->GetFloat(L"ImageTitleTop", 0), settings->GetFloat(L"ImageTitleRight", 0),
            settings->GetFloat(L"ImageTitleBottom", 0));
        sampleX = settings->GetFloat(L"ImageTitleBackgroundX", 0);
        float size = settings->GetFloat(L"ImageTitleFontSize", 10);
        if (!std::isfinite(size) || size < 6 || size > 96) return;
        wchar_t font[128]; settings->GetString(L"ImageTitleFont", font, _countof(font), L"Tahoma");
        IDWriteFactory* factory = nullptr;
        if (SUCCEEDED(Factories::GetDWriteFactory(reinterpret_cast<void**>(&factory)))) {
            factory->CreateTextFormat(font, nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"", &format);
            factory->Release();
            if (format) {
                format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            }
        }
    }
    void Paint(ID2D1RenderTarget* target, ID2D1Brush* background,
               const D2D1_RECT_F& position, float topEdge) {
        if (!format || !background) return;
        ID2D1BitmapBrush* brush = nullptr;
        if (FAILED(background->QueryInterface(__uuidof(ID2D1BitmapBrush), reinterpret_cast<void**>(&brush)))) return;
        ID2D1Bitmap* bitmap = nullptr; brush->GetBitmap(&bitmap); brush->Release();
        if (!bitmap) return;
        auto size = bitmap->GetSize();
        // Restrict the replacement to a fixed top edge, so overflow cannot stretch the title.
        if (!(cover.left >= 0 && cover.top >= 0 && cover.right > cover.left && cover.bottom > cover.top &&
              cover.right <= size.width && cover.bottom <= size.height && cover.bottom <= topEdge &&
              cover.right <= position.right-position.left && cover.bottom <= position.bottom-position.top &&
              sampleX >= 0 && sampleX+1 <= size.width)) { bitmap->Release(); return; }
        ID2D1SolidColorBrush* ink = nullptr;
        if (FAILED(target->CreateSolidColorBrush(D2D1::ColorF(0x163b59), &ink))) { bitmap->Release(); return; }
        D2D1_RECT_F dest = D2D1::RectF(position.left+cover.left, position.top+cover.top,
            position.left+cover.right, position.top+cover.bottom);
        auto source = D2D1::RectF(sampleX, cover.top, sampleX+1, cover.bottom);
        target->DrawBitmap(bitmap, dest, 1, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, source);
        bitmap->Release();
        auto previousAA = target->GetTextAntialiasMode();
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        auto shadow = D2D1::RectF(dest.left+1, dest.top+1, dest.right+1, dest.bottom+1);
        target->PushAxisAlignedClip(dest, D2D1_ANTIALIAS_MODE_ALIASED);
        target->DrawText(text, UINT32(wcslen(text)), format, shadow, ink, D2D1_DRAW_TEXT_OPTIONS_CLIP);
        ink->SetColor(D2D1::ColorF(D2D1::ColorF::White));
        target->DrawText(text, UINT32(wcslen(text)), format, dest, ink, D2D1_DRAW_TEXT_OPTIONS_CLIP);
        target->PopAxisAlignedClip();
        target->SetTextAntialiasMode(previousAA);
        ink->Release();
    }
};
