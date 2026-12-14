  // State brushes belong to this clock and are loaded with its render target.
  // Never call nCore's cross-module SetImage on a live clock.
  case WM_MOUSEMOVE:
    mStateRender.ActivateState(States::Hover, mWindow);
    if (!(wParam & MK_LBUTTON)) mStateRender.ClearState(States::Pressed, mWindow);
    break;
  case WM_LBUTTONDOWN:
    mStateRender.ActivateState(States::Hover, mWindow);
    mStateRender.ActivateState(States::Pressed, mWindow);
    break;
  case WM_LBUTTONUP:
    mStateRender.ClearState(States::Pressed, mWindow);
    break;
  case WM_MOUSELEAVE:
  case WM_CANCELMODE:
  case WM_CAPTURECHANGED:
    mStateRender.ClearState(States::Pressed, mWindow);
    mStateRender.ClearState(States::Hover, mWindow);
    break;
  case WM_SHOWWINDOW:
    if (!wParam) {
      mStateRender.ClearState(States::Pressed, mWindow);
      mStateRender.ClearState(States::Hover, mWindow);
    }
    break;
