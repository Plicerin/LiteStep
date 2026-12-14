
// A first-open placeholder can be replaced without reopening or moving focus.
void Popup::RefreshVisibleLayout() {
    if(!mWindow->IsVisible())return;
    RECT rect;mWindow->GetScreenRect(&rect);
    MonitorInfo& monitors=nCore::FetchMonitorInfo();
    RECT limits=monitors.GetMonitor(monitors.MonitorFromRECT(rect)).workArea;
    Size(&limits);
    int x=std::max<int>(limits.left,std::min<int>(rect.left,limits.right-int(mWindow->GetSize().width+0.5f)));
    int y=std::max<int>(limits.top,std::min<int>(rect.top,limits.bottom-int(mWindow->GetSize().height+0.5f)));
    mWindow->Move(float(x),float(y));mWindow->Repaint();
}
