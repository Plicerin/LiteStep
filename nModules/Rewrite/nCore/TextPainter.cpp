#include "Api.h"
#include "TextPainter.hpp"

#include <assert.h>
#include <dwrite.h>
#include <cmath>


EXPORT_CDECL(IDiscardablePainter*) CreateTextPainter(
    const ISettingsReader *reader, const StateDefinition *states, BYTE numStates) {
  return new TextPainter(reader, states, numStates);
}

TextPainter::TextPainter(const ISettingsReader *reader, const StateDefinition *states, BYTE numStates)
    : mBrush(nullptr)
    , mStateCount(numStates + 1)
    , mResourceRefCount(0) {
  mTextPadding.left = reader->GetLength(L"TextOffsetLeft", NLENGTH(0, 0, 0));
  mTextPadding.top = reader->GetLength(L"TextOffsetTop", NLENGTH(0, 0, 0));
  mTextPadding.right = reader->GetLength(L"TextOffsetRight", NLENGTH(0, 0, 0));
  mTextPadding.bottom = reader->GetLength(L"TextOffsetBottom", NLENGTH(0, 0, 0));

  reader->GetString(L"Font", mFont, _countof(mFont), L"Arial");
  // The legacy renderer used 24 render units, independent of monitor DPI.
  // Explicit sizes use the same dip/px/% syntax as other nModules lengths.
  mFontSize = reader->GetLength(L"FontSize", NLENGTH(24, 0, 0));
  wchar_t value[64];
  reader->GetString(L"FontWeight", value, _countof(value), L"normal");
  mFontWeight = DWRITE_FONT_WEIGHT_NORMAL;
  if (_wcsicmp(value, L"bold") == 0) {
    mFontWeight = DWRITE_FONT_WEIGHT_BOLD;
  } else {
    wchar_t *end;
    long weight = wcstol(value, &end, 10);
    if (*value && !*end && weight >= 1 && weight <= 999) {
      mFontWeight = static_cast<DWRITE_FONT_WEIGHT>(weight);
    }
  }
  reader->GetString(L"FontStyle", value, _countof(value), L"normal");
  mFontStyle = _wcsicmp(value, L"italic") == 0 ? DWRITE_FONT_STYLE_ITALIC :
    _wcsicmp(value, L"oblique") == 0 ? DWRITE_FONT_STYLE_OBLIQUE : DWRITE_FONT_STYLE_NORMAL;
  reader->GetString(L"TextAlign", value, _countof(value), L"left");
  mTextAlign = _wcsicmp(value, L"center") == 0 ? DWRITE_TEXT_ALIGNMENT_CENTER :
    _wcsicmp(value, L"right") == 0 ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING;
  reader->GetString(L"VerticalAlign", value, _countof(value), L"top");
  mVerticalAlign = _wcsicmp(value, L"center") == 0 ? DWRITE_PARAGRAPH_ALIGNMENT_CENTER :
    _wcsicmp(value, L"bottom") == 0 ? DWRITE_PARAGRAPH_ALIGNMENT_FAR : DWRITE_PARAGRAPH_ALIGNMENT_NEAR;
  const DWORD color = static_cast<DWORD>(reader->GetInt64(L"TextColor", 0xFFFFFFFFLL));
  mTextColor = D2D1::ColorF((color >> 16 & 0xFF) / 255.0f, (color >> 8 & 0xFF) / 255.0f,
    (color & 0xFF) / 255.0f, (color >> 24 & 0xFF) / 255.0f);
  mTextEllipsis = reader->GetBool(L"TextEllipsis", false);
  mTextShadowX = reader->GetLength(L"TextShadowX", NLENGTH(0, 0, 1));
  mTextShadowY = reader->GetLength(L"TextShadowY", NLENGTH(0, 0, 1));
  auto readColor = [](const ISettingsReader *settings, LPCWSTR key, D2D1_COLOR_F fallback) -> D2D1_COLOR_F {
    INT64 value;
    if (!settings->GetInt64(key, &value)) return fallback;
    return D2D1::ColorF((value >> 16 & 0xFF) / 255.0f, (value >> 8 & 0xFF) / 255.0f,
      (value & 0xFF) / 255.0f, (value >> 24 & 0xFF) / 255.0f);
  };
  mStateTextColors.push_back(mTextColor);
  mStateShadowColors.push_back(readColor(reader, L"TextShadowColor", D2D1::ColorF(0, 0.0f)));
  for (int i = 0; i < numStates; ++i) {
    assert(states && states[i].base <= i);
    ISettingsReader *child = reader->CreateChild(states[i].name);
    mStateTextColors.push_back(readColor(child, L"TextColor", mStateTextColors[states[i].base]));
    mStateShadowColors.push_back(readColor(child, L"TextShadowColor", mStateShadowColors[states[i].base]));
    child->Discard();
  }
}


TextPainter::~TextPainter() {

}


LPVOID TextPainter::AddPane(const IPane *pane) {
  PerPaneData *data = new PerPaneData();
  PositionChanged(pane, data, pane->GetRenderingPosition(), true, true);
  return data;
}


HRESULT TextPainter::CreateDeviceResources(ID2D1RenderTarget *renderTarget) {
  if (mResourceRefCount++ == 0) {
    ID2D1SolidColorBrush *brush = nullptr;
    HRESULT hr = renderTarget->CreateSolidColorBrush(mTextColor, &brush);
    mBrush = brush;
    return hr;
  }
  return S_OK;
}


void TextPainter::Discard() {
  delete this;
}


void TextPainter::DiscardDeviceResources() {
  if (--mResourceRefCount == 0) {
    SAFERELEASE(mBrush);
  }
  assert(mResourceRefCount >= 0);
}


bool TextPainter::DynamicColorChanged(ID2D1RenderTarget*) {
  return false;
}


HRESULT TextPainter::CreateFormat(float fontSize, IDWriteTextFormat **textFormat) const {
  IDWriteFactory *factory = GetDWriteFactory();

  if (!std::isfinite(fontSize) || fontSize <= 0) {
    fontSize = 24.0f;
  }
  HRESULT hr = factory->CreateTextFormat(*mFont ? mFont : L"Arial", nullptr, mFontWeight,
    mFontStyle, DWRITE_FONT_STRETCH_NORMAL, fontSize, L"en-US", textFormat);
  if (FAILED(hr)) {
    return hr;
  }
  (*textFormat)->SetTextAlignment(mTextAlign);
  (*textFormat)->SetParagraphAlignment(mVerticalAlign);
  if (mTextEllipsis) {
    // Keep DirectWrite's original wrapping/trimming defaults unless opted in.
    (*textFormat)->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    IDWriteInlineObject *ellipsis = nullptr;
    if (SUCCEEDED(factory->CreateEllipsisTrimmingSign(*textFormat, &ellipsis))) {
      DWRITE_TRIMMING trimming = { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
      (*textFormat)->SetTrimming(&trimming, ellipsis);
      ellipsis->Release();
    }
  }
  return S_OK;
}


void TextPainter::Paint(ID2D1RenderTarget *renderTarget, const D2D1_RECT_F *area,
    const IPane *pane, LPVOID data, UINT state) const {
  LPCWSTR text = pane->GetRenderingText();
  if (text && *text != L'\0' && mBrush) {
    PerPaneData *paneData = (PerPaneData*)data;

    IDWriteTextFormat *textFormat = nullptr;

    if (FAILED(CreateFormat(pane->EvaluateLength(mFontSize, false), &textFormat))) {
      return;
    }

    const UINT index = state < mStateTextColors.size() ? state : 0;
    if (mStateShadowColors[index].a > 0) {
      D2D1_RECT_F shadow = paneData->textPosition;
      const float x = pane->EvaluateLength(mTextShadowX, true);
      const float y = pane->EvaluateLength(mTextShadowY, false);
      shadow.left += x; shadow.right += x; shadow.top += y; shadow.bottom += y;
      mBrush->SetColor(mStateShadowColors[index]);
      renderTarget->DrawTextW(text, lstrlenW(text), textFormat, shadow, mBrush);
    }
    mBrush->SetColor(mStateTextColors[index]);
    renderTarget->DrawTextW(text, lstrlenW(text), textFormat, paneData->textPosition, mBrush);
    textFormat->Release();
    /*if (paneData->textLayout) {
    paneData->textLayout->Draw(renderTarget, mTextRenderer, 0, 0);
    }*/
  }
}


void TextPainter::PaintTransform(ID2D1RenderTarget *renderTarget, const D2D1_RECT_F *area,
    const class IPane *pane, LPVOID painterData, UINT, UINT newState, float) const {
  Paint(renderTarget, area, pane, painterData, newState);
}


void TextPainter::PositionChanged(const IPane *pane, LPVOID data, const D2D1_RECT_F &position,
    bool, bool) {
  PerPaneData *paneData = (PerPaneData*)data;
  paneData->textPosition = position;
  paneData->textPosition.left += pane->EvaluateLength(mTextPadding.left, true);
  paneData->textPosition.top += pane->EvaluateLength(mTextPadding.top, false);
  paneData->textPosition.right -= pane->EvaluateLength(mTextPadding.right, true);
  paneData->textPosition.bottom -= pane->EvaluateLength(mTextPadding.bottom, false);
}


void TextPainter::RemovePane(const IPane*, LPVOID data) {
  delete (PerPaneData*)data;
}


void TextPainter::TextChanged(const IPane*, LPVOID data, LPCWSTR text) {}
