// Capture a small, downsampled backdrop once per hold. Only the four glass surfaces use it.
HWND gestureHud;
TriggerTaps taps;
bool hudDeferred;
Session session;
GestureChoice &gesture = session.choice;

void closeMenu();
void showSettings();
void resolveGesture(unsigned token);

constexpr int sideWidth = 158;
int canvasWidth;
int mainOffset = 0;
POINT hudPosition;
HBITMAP backdrop;
int hudDpi = 96;
bool receivedRelativeMotion;
int hudScale(int units) { return MulDiv(units, hudDpi, 96); }
constexpr int hudWidth = 336, hudHeight = 270;
const POINT cardOrigins[] = {{226, 89}, {0, 89}, {113, 0}, {113, 178}};

void discardBackdrop() {
    if (backdrop) {
        DeleteObject(backdrop);
        backdrop = nullptr;
    }
}
void sampleBackdrop(int x, int y, int w, int h) {
    discardBackdrop();
    HDC screen = GetDC(nullptr), small = CreateCompatibleDC(screen);
    backdrop = CreateCompatibleBitmap(screen, 32, 26);
    auto old = SelectObject(small, backdrop);
    SetStretchBltMode(small, HALFTONE);
    SetBrushOrgEx(small, 0, 0, nullptr);
    BOOL ok = StretchBlt(small, 0, 0, 32, 26, screen, x, y, w, h, SRCCOPY);
    SelectObject(small, old);
    DeleteDC(small);
    ReleaseDC(nullptr, screen);
    if (!ok)
        discardBackdrop();
}

void actionIcon(Gdiplus::Graphics &g, int action, float cx, float cy) {
    using namespace Gdiplus;
    auto state = g.Save();
    g.TranslateTransform(cx, cy);
    Pen pen(Color(255, 251, 255, 255), 1.8f);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    pen.SetLineJoin(LineJoinRound);
    switch (action) {
    case 0: {
        g.DrawRectangle(&pen, -15, -12, 19, 19);
        g.DrawRectangle(&pen, 2, -2, 15, 16);
        Point a[] = {{-11, 2}, {-7, -7}, {-3, 2}};
        g.DrawLines(&pen, a, 3);
        g.DrawLine(&pen, -9, -1, -5, -1);
        g.DrawLine(&pen, 5, 3, 14, 3);
        g.DrawLine(&pen, 10, 1, 10, 3);
        g.DrawBezier(&pen, 13, 4, 12, 7, 10, 9, 6, 11);
        g.DrawLine(&pen, 7, 6, 14, 11);
        break;
    }
    case 1: {
        pen.SetDashStyle(DashStyleDash);
        g.DrawRectangle(&pen, -13, -10, 26, 20);
        break;
    }
    case 2:
        g.DrawRectangle(&pen, -15, -11, 30, 20);
        g.DrawLine(&pen, 0, 9, 0, 14);
        g.DrawLine(&pen, -7, 14, 7, 14);
        break;
    case 3:
        g.DrawRectangle(&pen, -14, -10, 28, 21);
        g.DrawLine(&pen, -14, -4, 14, -4);
        break;
    case copyArea:
        g.DrawRectangle(&pen, -12, -13, 23, 26);
        for (int y : {-6, 0, 6}) g.DrawLine(&pen, -7, y, 6, y);
        break;
    case recordScreen:
        g.DrawEllipse(&pen, -13, -13, 26, 26);
        {
            SolidBrush dot(Color(255, 250, 151, 171));
            g.FillEllipse(&dot, -6, -6, 12, 12);
        }
        break;
    default:
        g.DrawLine(&pen, -10, 0, 10, 0);
        break;
    }
    g.Restore(state);
}

void drawCaptureOptions(Gdiplus::Graphics &g, Gdiplus::Font &label) {
    using namespace Gdiplus;
    const float left = mainOffset ? 1.f : hudWidth + 11.f;
    SolidBrush white(Color(255, 255, 255, 255));
    StringFormat format;
    format.SetLineAlignment(StringAlignmentCenter);
    glassPanel(g, RectF(left, 76, 146, 117), 15.f);
    for (int row = 0; row < 2; row++) {
        bool selected = gesture.capture == (row == 0 ? fullScreen : captureMenu);
        float y = 81.f + row * 57.f;
        glassSurface(g, RectF(left + 4.f, y + 1.f, 138, 49), 11.f, selected);
        Pen line(Color(255, 255, 255, 255), 1.8f);
        float x = left + 21, mid = y + 25.5f, sign = row ? 1.f : -1.f;
        g.DrawLine(&line, x, mid - 7 * sign, x, mid + 7 * sign);
        g.DrawLine(&line, x, mid + 7 * sign, x - 5, mid + 2 * sign);
        g.DrawLine(&line, x, mid + 7 * sign, x + 5, mid + 2 * sign);
        g.DrawString(row ? L"Alan seçimi" : L"Tam ekran", -1, &label, RectF(left + 32, y, 98, 51),
                     &format, &white);
        if (selected) {
            g.DrawLine(&line, left + 126, mid, left + 130, mid + 4);
            g.DrawLine(&line, left + 130, mid + 4, left + 138, mid - 5);
        }
    }
}
void drawGlass(Gdiplus::Graphics &g) {
    using namespace Gdiplus;
    g.Clear(Color(0, 0, 0, 0));
    g.ScaleTransform(hudDpi / 96.f, hudDpi / 96.f);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    FontFamily family(L"Segoe UI");
    Font label(&family, 15.f, FontStyleBold, UnitPixel);
    Font narrowLabel(&family, 13.f, FontStyleBold, UnitPixel);
    Font arrowLabel(&family, 16.f, FontStyleRegular, UnitPixel);
    StringFormat align;
    align.SetAlignment(StringAlignmentCenter);
    align.SetLineAlignment(StringAlignmentCenter);
    align.SetFormatFlags(StringFormatFlagsNoWrap);
    align.SetTrimming(StringTrimmingEllipsisCharacter);
    SolidBrush white(Color(255, 255, 255, 255));
    if (gesture.capture != -1)
        drawCaptureOptions(g, label);
    g.TranslateTransform(float(mainOffset), 0.f);
    if (session.mode != Mode::hold) {
        glassSurface(g, RectF(127, 112, 82, 46), 18.f, false);
        crossSwitchMark(g, 168, 124, 13);
        g.DrawString(session.mode == Mode::preview ? L"İptal" : L"Ayarlar", -1, &label,
                     RectF(126, 130, 84, 24), &align, &white);
    } else {
        SolidBrush center(Color(156, 18, 32, 47));
        Pen edge(Color(190, 183, 229, 235), 1.f);
        g.FillEllipse(&center, 155.f, 122.f, 26.f, 26.f);
        g.DrawEllipse(&edge, 155.f, 122.f, 26.f, 26.f);
        crossSwitchMark(g, 168.f, 135.f, 13.f);
    }
    ImageAttributes soften;
    ColorMatrix tint = {
        {{1, 0, 0, 0, 0}, {0, 1, 0, 0, 0}, {0, 0, 1, 0, 0}, {0, 0, 0, 0.48f, 0}, {0, 0, 0, 0, 1}}};
    soften.SetColorMatrix(&tint);
    soften.SetWrapMode(WrapModeTileFlipXY);
    std::unique_ptr<Bitmap> texture(backdrop ? Bitmap::FromHBITMAP(backdrop, nullptr) : nullptr);
    for (int i = 0; i < 4; i++) {
        float x = cardOrigins[i].x + 1.f, y = cardOrigins[i].y + 1.f;
        RectF rect(x, y, 108, 90);
        GraphicsPath path;
        roundedGlassPath(path, rect, 12.f);
        auto state = g.Save();
        g.SetClip(&path);
        if (texture)
            g.DrawImage(texture.get(), Rect(0, 0, hudWidth, hudHeight), 0, 0, 32, 26, UnitPixel,
                        &soften);
        g.Restore(state);
        bool active = i == gesture.direction;
        glassSurface(g, rect, 12.f, active);
        SolidBrush direction(active ? Color(255, 177, 250, 234) : Color(255, 179, 207, 229));
        g.DrawString(arrows[i], -1, &arrowLabel, RectF(x + 8, y + 5, 19, 20), &align, &direction);
        if (!drawAppIcon(g, i, x + 54, y + 32))
            actionIcon(g, session.bindings[i], x + 54, y + 32);
        RectF textArea(x + 5, y + 54, 98, 27);
        auto caption = session.bindings[i] == captureMenu ? wstring(L"Görüntü") : keyCaption(i);
        const bool widerCaption = session.bindings[i] == copyArea || session.bindings[i] == recordScreen;
        g.DrawString(caption.c_str(), -1, widerCaption ? &narrowLabel : &label, textArea, &align, &white);
    }
}
bool renderGesture(POINT position) {
    int w = hudScale(canvasWidth), h = hudScale(hudHeight);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void *bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    auto dib = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib || !dc) {
        DeleteObject(dib);
        DeleteDC(dc);
        return false;
    }
    auto old = SelectObject(dc, dib);
    {
        Gdiplus::Bitmap image(w, h, w * 4, PixelFormat32bppPARGB, static_cast<BYTE *>(bits));
        Gdiplus::Graphics graphics(&image);
        drawGlass(graphics);
    }
    SIZE size{w, h};
    POINT source{};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    bool ok = UpdateLayeredWindow(gestureHud, nullptr, &position, &size, dc, &source, 0, &blend,
                                  ULW_ALPHA);
    SelectObject(dc, old);
    DeleteObject(dib);
    DeleteDC(dc);
    return ok;
}
int hitGesture(LPARAM l) {
    int x = MulDiv(GET_X_LPARAM(l), 96, hudDpi), y = MulDiv(GET_Y_LPARAM(l), 96, hudDpi);
    int side = mainOffset ? 1 : hudWidth + 11;
    if (gesture.capture != -1 && x >= side && x < side + 146) {
        if (y >= 81 && y < 132)
            return 5;
        if (y >= 138 && y < 189)
            return 6;
    }
    x -= mainOffset;
    if (x >= 126 && x <= 210 && y >= 111 && y <= 159)
        return 4;
    for (int i = 0; i < 4; i++) {
        auto p = cardOrigins[i];
        if (x >= p.x && x < p.x + 110 && y >= p.y && y < p.y + 92)
            return i;
    }
    return -1;
}
void selectCard(int i) {
    gesture.direction = i;
    gesture.capture = session.bindings[i] == captureMenu ? captureMenu : -1;
    renderGesture(hudPosition);
}
LRESULT CALLBACK gestureProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_ERASEBKGND)
        return 1;
    if (m == WM_NCHITTEST)
        return session.mode == Mode::hold ? HTTRANSPARENT : HTCLIENT;
    if (session.mode == Mode::click || session.mode == Mode::preview) {
        switch (m) {
        case WM_ACTIVATE:
            if (LOWORD(w) == WA_INACTIVE)
                closeMenu();
            return 0;
        case WM_CAPTURECHANGED:
            if ((HWND)l != h)
                closeMenu();
            return 0;
        case WM_RBUTTONDOWN:
        case WM_CLOSE:
            closeMenu();
            return 0;
        case WM_KEYDOWN:
            if (w == VK_ESCAPE)
                closeMenu();
            else if (w == VK_RETURN && gesture.direction != -1)
                resolveGesture(session.generation);
            else if (w >= VK_LEFT && w <= VK_DOWN) {
                if (gesture.capture != -1 && (w == VK_UP || w == VK_DOWN)) {
                    gesture.capture = w == VK_UP ? fullScreen : captureMenu;
                    renderGesture(hudPosition);
                } else
                    selectCard(w == VK_RIGHT ? 0 : w == VK_LEFT ? 1 : w == VK_UP ? 2 : 3);
            }
            return 0;
        case WM_MOUSEWHEEL:
            if (gesture.capture != -1) {
                gesture.capture = GET_WHEEL_DELTA_WPARAM(w) > 0 ? fullScreen : captureMenu;
                renderGesture(hudPosition);
            }
            return 0;
        case WM_MOUSEMOVE:
        case WM_LBUTTONDOWN: {
            int hit = hitGesture(l);
            bool click = m == WM_LBUTTONDOWN;
            if (hit == 4 && click) {
                bool settings = session.mode == Mode::click;
                closeMenu();
                if (settings)
                    showSettings();
            } else if (hit < 0 && click)
                closeMenu();
            else if (hit >= 5) {
                int action = hit == 5 ? fullScreen : captureMenu;
                if (gesture.capture != action) {
                    gesture.capture = action;
                    renderGesture(hudPosition);
                }
                if (click)
                    resolveGesture(session.generation);
            } else if (hit >= 0 && hit < 4) {
                if (gesture.direction != hit)
                    selectCard(hit);
                if (click && gesture.capture == -1)
                    resolveGesture(session.generation);
            }
            return 0;
        }
        }
    }
    return DefWindowProcW(h, m, w, l);
}
bool openGesture() {
    HMONITOR monitor = MonitorFromPoint(origin, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{sizeof(info)};
    if (!GetMonitorInfoW(monitor, &info))
        return false;
    RECT area = info.rcWork;
    UINT dx = 96, dy = 96;
    GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dx, &dy);
    hudDpi = std::min<int>({int(dx), MulDiv(area.right - area.left, 96, hudWidth + sideWidth),
                            MulDiv(area.bottom - area.top, 96, hudHeight)});
    int w = hudScale(hudWidth), h = hudScale(hudHeight);
    int x = std::clamp<LONG>(origin.x - w / 2, area.left, area.right - w);
    int y = std::clamp<LONG>(origin.y - h / 2, area.top, area.bottom - h);
    canvasWidth = hudWidth + sideWidth;
    int panelPixels = hudScale(canvasWidth) - w;
    bool fitsLeft = x - area.left >= panelPixels;
    bool fitsRight = area.right - x - w >= panelPixels;
    bool onLeft =
        fitsLeft &&
        (!fitsRight || (session.bindings[1] == captureMenu && session.bindings[0] != captureMenu));
    mainOffset = onLeft ? sideWidth : 0;
    int left = std::clamp<LONG>(x - (onLeft ? panelPixels : 0), area.left,
                                area.right - hudScale(canvasWidth));
    hudPosition = {left, y};
    x = left + hudScale(mainOffset);
    if (!gestureHud) {
        WNDCLASSW c{};
        c.hInstance = instance;
        c.lpszClassName = L"YonGesture";
        c.lpfnWndProc = gestureProc;
        RegisterClassW(&c);
        gestureHud = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED |
                                         WS_EX_TRANSPARENT | WS_EX_NOACTIVATE,
                                     c.lpszClassName, L"Yön seçimi", WS_POPUP, x, y, w, h, nullptr,
                                     nullptr, instance, nullptr);
        if (!gestureHud)
            return false;
    }
    bool passive = session.mode == Mode::hold;
    SetWindowLongPtrW(gestureHud, GWL_EXSTYLE,
                      WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED |
                          (passive ? WS_EX_TRANSPARENT | WS_EX_NOACTIVATE : 0));
    sampleBackdrop(x, y, w, h);
    if (!renderGesture(hudPosition))
        return false;
    if (passive)
        SetWindowPos(gestureHud, HWND_TOPMOST, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    else ShowWindow(gestureHud, SW_SHOW);
    if (!passive) {
        SetForegroundWindow(gestureHud);
        SetFocus(gestureHud);
        SetCapture(gestureHud);
    }
    return true;
}
void closeMenu();
void updateGesture() {
    long x = motionX, y = motionY;
    if (!receivedRelativeMotion) {
        POINT p;
        if (!GetCursorPos(&p))
            return;
        x = p.x - origin.x;
        y = p.y - origin.y;
    }
    auto next = gesture;
    next.move(x, y, session.bindings);
    bool changed = next.direction != gesture.direction || next.capture != gesture.capture;
    gesture = next;
    if (gesture.direction != -1) taps.moved = true;
    if (hudDeferred) return;

    if (changed && !renderGesture(hudPosition))
        closeMenu();
}
