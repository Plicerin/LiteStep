#include "BackgroundPainterState.hpp"
#include "Api.h"

#include "../Headers/Macros.h"
#include <algorithm>
#include <wincodec.h>


void GetLength(const ISettingsReader *reader, LPCWSTR key, FallbackOptional<NLENGTH> &out) {
  NLENGTH value;
  if (reader->GetLength(key, &value)) {
    out = value;
  }
}


void GetColor(const ISettingsReader *reader, LPCWSTR key, FallbackOptional<D2D1_COLOR_F> &out) {
  INT64 value;
  if (reader->GetInt64(key, &value)) {
    out = D2D1::ColorF((value >> 16 & 0xFF) / 255.0f, (value >> 8 & 0xFF) / 255.0f,
      (value & 0xFF) / 255.0f, (value >> 24) / 255.0f);
  }
}


BackgroundPainterState::BackgroundPainterState(const ISettingsReader *reader,
  BackgroundPainterState *base)
    : mBase(base)
    , mCornerRadiusX(base ? base->mCornerRadiusX : mCornerRadiusX)
    , mCornerRadiusY(base ? base->mCornerRadiusY : mCornerRadiusY)
    , mOutlineWidth(base ? base->mOutlineWidth : mOutlineWidth)
    , mColor(base ? base->mColor : mColor)
    , mBrush(nullptr)
    , mBitmap(nullptr)
    , mImagePath(base ? base->mImagePath : L"")
    , mImageEdges(base ? base->mImageEdges : D2D1::RectF())
    , mImageColorKey(base ? base->mImageColorKey : -1)
{
  if (mBase) {
    mBase->mDependents.push_back(this);
  } else {
    mCornerRadiusX = NLENGTH(0, 0, 0);
    mCornerRadiusY = NLENGTH(0, 0, 0);
    mOutlineWidth = NLENGTH(0, 0, 0);
    mColor = D2D1::ColorF(0, 0, 0, 0.5f);
  }

  GetColor(reader, L"Color", mColor);
  GetLength(reader, L"CornerRadiusX", mCornerRadiusX);
  GetLength(reader, L"CornerRadiusY", mCornerRadiusY);
  GetLength(reader, L"OutlineWidth", mOutlineWidth);
  mImageColorKey = reader->GetInt64(L"ImageColorKey", mImageColorKey);
  wchar_t path[MAX_PATH] = {};
  if (reader->GetString(L"Image", path, _countof(path), L"")) {
    mImagePath = path;
  }
  mImageEdges.left = float(reader->GetInt(L"ImageLeftEdge", int(mImageEdges.left)));
  mImageEdges.top = float(reader->GetInt(L"ImageTopEdge", int(mImageEdges.top)));
  mImageEdges.right = float(reader->GetInt(L"ImageRightEdge", int(mImageEdges.right)));
  mImageEdges.bottom = float(reader->GetInt(L"ImageBottomEdge", int(mImageEdges.bottom)));
}


BackgroundPainterState::~BackgroundPainterState() { DiscardDeviceResources(); }


HRESULT BackgroundPainterState::CreateDeviceResources(ID2D1RenderTarget *renderTarget) {
  ID2D1SolidColorBrush *brush = nullptr;
  HRESULT hr = renderTarget->CreateSolidColorBrush(mColor.Get(), &brush);
  mBrush = brush;
  if (FAILED(hr) || mImagePath.empty()) return hr;

  // Decode only image data; the original theme's modules/scripts are not needed.
  IWICBitmapDecoder *decoder = nullptr;
  IWICBitmapFrameDecode *frame = nullptr;
  IWICFormatConverter *converter = nullptr;
  IWICBitmap *keyed = nullptr;
  IWICBitmapLock *lock = nullptr;
  IWICImagingFactory *factory = GetWICFactory();
  hr = factory->CreateDecoderFromFilename(mImagePath.c_str(), nullptr, GENERIC_READ,
    WICDecodeMetadataCacheOnLoad, &decoder);
  if (SUCCEEDED(hr)) hr = decoder->GetFrame(0, &frame);
  if (SUCCEEDED(hr)) hr = factory->CreateFormatConverter(&converter);
  if (SUCCEEDED(hr)) hr = converter->Initialize(frame, mImageColorKey >= 0 ? GUID_WICPixelFormat32bppBGRA : GUID_WICPixelFormat32bppPBGRA,
    WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom);
  IWICBitmapSource *bitmapSource = converter;
  if (SUCCEEDED(hr) && mImageColorKey >= 0) {
    // Older skins use an exact RGB color key instead of PNG alpha. Compare
    // straight colors, then premultiply all surviving pixels for Direct2D.
    hr = factory->CreateBitmapFromSource(converter, WICBitmapCacheOnLoad, &keyed);
    if (SUCCEEDED(hr)) hr = keyed->Lock(nullptr, WICBitmapLockWrite, &lock);
    if (SUCCEEDED(hr)) {
      UINT width = 0, height = 0, stride = 0, bytes = 0;
      BYTE *pixels = nullptr;
      hr = lock->GetSize(&width, &height);
      if (SUCCEEDED(hr)) hr = lock->GetStride(&stride);
      if (SUCCEEDED(hr)) hr = lock->GetDataPointer(&bytes, &pixels);
      if (SUCCEEDED(hr) && (UINT64(width) * 4 > stride || UINT64(stride) * height > bytes)) hr = E_FAIL;
      if (SUCCEEDED(hr)) {
        for (UINT y = 0; y < height; ++y) for (UINT x = 0; x < width; ++x) {
          BYTE *p = pixels + size_t(y) * stride + size_t(x) * 4;
          const DWORD rgb = (DWORD(p[2]) << 16) | (DWORD(p[1]) << 8) | p[0];
          if (rgb == (DWORD(mImageColorKey) & 0xFFFFFF)) p[0] = p[1] = p[2] = p[3] = 0;
          else for (int c = 0; c < 3; ++c) p[c] = BYTE((UINT(p[c]) * p[3] + 127) / 255);
        }
      }
    }
    SAFERELEASE(lock);
    bitmapSource = keyed;
  }
  if (SUCCEEDED(hr)) {
    const D2D1_BITMAP_PROPERTIES properties = D2D1::BitmapProperties(
      D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
    if (mImageColorKey >= 0 && keyed) {
      // Pixels above are now premultiplied; use explicit bitmap properties
      // instead of letting WIC convert the BGRA metadata a second time.
      IWICBitmapLock *readLock = nullptr;
      UINT width = 0, height = 0, stride = 0, bytes = 0; BYTE *pixels = nullptr;
      hr = keyed->Lock(nullptr, WICBitmapLockRead, &readLock);
      if (SUCCEEDED(hr)) hr = readLock->GetSize(&width, &height);
      if (SUCCEEDED(hr)) hr = readLock->GetStride(&stride);
      if (SUCCEEDED(hr)) hr = readLock->GetDataPointer(&bytes, &pixels);
      if (SUCCEEDED(hr)) renderTarget->CreateBitmap(D2D1::SizeU(width,height), pixels, stride, properties, &mBitmap);
      SAFERELEASE(readLock);
    } else renderTarget->CreateBitmapFromWicBitmap(bitmapSource, properties, &mBitmap);
  }
  SAFERELEASE(keyed);
  SAFERELEASE(converter);
  SAFERELEASE(frame);
  SAFERELEASE(decoder);
  // An unavailable image keeps the configured solid-color background usable.
  return S_OK;
}


void BackgroundPainterState::DiscardDeviceResources() {
  SAFERELEASE(mBrush);
  SAFERELEASE(mBitmap);
}


void BackgroundPainterState::Paint(ID2D1RenderTarget *renderTarget, const D2D1_RECT_F *area,
    PerPaneData &data, const IPane *pane) const {
  D2D1_ROUNDED_RECT r;
  r.rect = pane->GetRenderingPosition();
  r.radiusX = data.cornerRadiusX;
  r.radiusY = data.cornerRadiusY;
  if (mBrush) renderTarget->FillRoundedRectangle(r, mBrush);
  if (!mBitmap) return;

  // Nine-slice stretching retains source corners and borders at monitor DPI.
  const D2D1_SIZE_F size = mBitmap->GetSize();
  const float width = r.rect.right - r.rect.left;
  const float height = r.rect.bottom - r.rect.top;
  if (width <= 0 || height <= 0 || size.width <= 0 || size.height <= 0) return;
  const float left = (std::min)((std::max)(mImageEdges.left, 0.0f), size.width);
  const float right = (std::min)((std::max)(mImageEdges.right, 0.0f), size.width - left);
  const float top = (std::min)((std::max)(mImageEdges.top, 0.0f), size.height);
  const float bottom = (std::min)((std::max)(mImageEdges.bottom, 0.0f), size.height - top);
  float dl = pane->EvaluateLength(NLENGTH(0, 0, left), true);
  float dr = pane->EvaluateLength(NLENGTH(0, 0, right), true);
  float dt = pane->EvaluateLength(NLENGTH(0, 0, top), false);
  float db = pane->EvaluateLength(NLENGTH(0, 0, bottom), false);
  if (dl + dr > width) { const float s = width / (dl + dr); dl *= s; dr *= s; }
  if (dt + db > height) { const float s = height / (dt + db); dt *= s; db *= s; }
  const float sx[] = { 0, left, size.width - right, size.width };
  const float sy[] = { 0, top, size.height - bottom, size.height };
  const float dx[] = { r.rect.left, r.rect.left + dl, r.rect.right - dr, r.rect.right };
  const float dy[] = { r.rect.top, r.rect.top + dt, r.rect.bottom - db, r.rect.bottom };
  for (int y = 0; y < 3; ++y) for (int x = 0; x < 3; ++x) {
    if (sx[x+1] <= sx[x] || sy[y+1] <= sy[y] || dx[x+1] <= dx[x] || dy[y+1] <= dy[y]) continue;
    renderTarget->DrawBitmap(mBitmap, D2D1::RectF(dx[x], dy[y], dx[x+1], dy[y+1]),
      1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
      D2D1::RectF(sx[x], sy[y], sx[x+1], sy[y+1]));
  }
}


void BackgroundPainterState::PositionChanged(const IPane *pane, PerPaneData &data,
    const D2D1_RECT_F &position, bool isResize, bool) {
  if (isResize) {
    data.cornerRadiusX = pane->EvaluateLength(mCornerRadiusX.Get(), true);
    data.cornerRadiusY = pane->EvaluateLength(mCornerRadiusY.Get(), false);
    data.outlineWidth = pane->EvaluateLength(mOutlineWidth.Get(), true);
  }
}
