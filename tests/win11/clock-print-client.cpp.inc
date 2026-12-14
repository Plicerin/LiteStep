  case WM_PRINT:
  case WM_PRINTCLIENT: {
    // Render the current owned state for PrintWindow without replacing its
    // device resources or exposing pointers to nCore. Also used by private QA.
    if (!wParam) return 0;
    InvalidateRect(window, nullptr, FALSE); UpdateWindow(window);
    ID2D1RenderTarget *source = mWindow->GetRenderTarget();
    if (!source) return 0;
    ID2D1BitmapRenderTarget *target = nullptr;
    HRESULT created = source->CreateCompatibleRenderTarget(nullptr, nullptr, nullptr,
        D2D1_COMPATIBLE_RENDER_TARGET_OPTIONS_GDI_COMPATIBLE, &target);
    if (FAILED(created)) return 0;
    target->SetTextAntialiasMode(source->GetTextAntialiasMode());
    target->BeginDraw();
    target->Clear(D2D1::ColorF(0, 0.0f));
    mStateRender.Paint(target, mWindow->GetWindowData());
    mHourHand.Paint(target); mMinuteHand.Paint(target); mSecondHand.Paint(target);
    mStateRender.PaintText(target, mWindow->GetWindowData());
    ID2D1GdiInteropRenderTarget *interop = nullptr;
    // GetDC flushes drawing and must precede EndDraw (Direct2D contract).
    if (SUCCEEDED(target->QueryInterface(IID_PPV_ARGS(&interop)))) {
      HDC dc = nullptr;
      if (SUCCEEDED(interop->GetDC(D2D1_DC_INITIALIZE_MODE_COPY, &dc))) {
        auto size = target->GetPixelSize();
        BitBlt(reinterpret_cast<HDC>(wParam), 0, 0, size.width, size.height, dc, 0, 0, SRCCOPY);
        interop->ReleaseDC(nullptr);
      }
      interop->Release();
    }
    target->EndDraw();
    target->Release();
    return 0;
  }
