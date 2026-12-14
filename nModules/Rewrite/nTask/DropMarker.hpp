#pragma once
#include "../nCoreApi/IPainter.hpp"

// The pane paints this last, above the task buttons. No extra window or timer.
class DropMarker final : public IPainter {
  D2D1_RECT_F rect = {};
  bool visible = false;
public:
  void set(IPane* pane, const D2D1_RECT_F* next) {
    if (visible == (next != nullptr) && (!next ||
        (rect.left == next->left && rect.right == next->right &&
         rect.top == next->top && rect.bottom == next->bottom))) return;
    visible = next != nullptr;
    if (next) rect = *next;
    InvalidateRect(pane->GetWindow(), nullptr, FALSE);
  }
  void APICALL Paint(ID2D1RenderTarget* target, const D2D1_RECT_F*, const IPane*, LPVOID, UINT) const override {
    if (!visible) return;
    ID2D1SolidColorBrush* brush = nullptr;
    if (FAILED(target->CreateSolidColorBrush(D2D1::ColorF(0x102234, 0.9f), &brush))) return;
    auto outline = D2D1::RectF(rect.left-1, rect.top-1, rect.right+1, rect.bottom+1);
    target->FillRectangle(outline, brush);
    brush->SetColor(D2D1::ColorF(0x89e3ff));
    target->FillRectangle(rect, brush);
    brush->Release();
  }
  void APICALL PaintTransform(ID2D1RenderTarget* t, const D2D1_RECT_F* area, const IPane* pane,
      LPVOID data, UINT, UINT state, float) const override { Paint(t, area, pane, data, state); }
  LPVOID APICALL AddPane(const IPane*) override { return nullptr; }
  void APICALL RemovePane(const IPane*, LPVOID) override {}
  HRESULT APICALL CreateDeviceResources(ID2D1RenderTarget*) override { return S_OK; }
  void APICALL DiscardDeviceResources() override {}
  bool APICALL DynamicColorChanged(ID2D1RenderTarget*) override { return false; }
  void APICALL PositionChanged(const IPane*, LPVOID, const D2D1_RECT_F&, bool, bool) override {}
  void APICALL TextChanged(const IPane*, LPVOID, LPCWSTR) override {}
};
