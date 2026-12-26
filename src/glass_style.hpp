#pragma once

constexpr COLORREF settingsBackground = RGB(10, 17, 30);
constexpr COLORREF panelBackground = RGB(19, 31, 49);
constexpr COLORREF fieldBackground = RGB(12, 23, 39);
constexpr COLORREF settingsText = RGB(239, 246, 255);
constexpr COLORREF mutedText = RGB(165, 192, 216);
constexpr COLORREF glassAccent = RGB(164, 242, 229);

void roundedGlassPath(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& box, float radius) {
    const float diameter = 2.f * std::min(radius, std::min(box.Width, box.Height) / 2.f);
    path.AddArc(box.X, box.Y, diameter, diameter, 180, 90);
    path.AddArc(box.GetRight() - diameter, box.Y, diameter, diameter, 270, 90);
    path.AddArc(box.GetRight() - diameter, box.GetBottom() - diameter, diameter, diameter, 0, 90);
    path.AddArc(box.X, box.GetBottom() - diameter, diameter, diameter, 90, 90);
    path.CloseFigure();
}

void glassPanel(Gdiplus::Graphics& g, const Gdiplus::RectF& box, float radius) {
    using namespace Gdiplus;
    if (box.Width < 2.f || box.Height < 2.f) return;
    GraphicsPath path;
    roundedGlassPath(path, box, radius);
    SolidBrush fill(Color(255, 19, 31, 49));
    Pen border(Color(255, 52, 72, 100), 1.f);
    g.FillPath(&fill, &path);
    g.DrawPath(&border, &path);
}

void glassSurface(Gdiplus::Graphics& g, const Gdiplus::RectF& box, float radius,
                  bool active, bool opaque = false) {
    using namespace Gdiplus;
    GraphicsPath path;
    roundedGlassPath(path, box, radius);

    const BYTE alpha = opaque ? 255 : 226;
    const Color surface[] = {
        active ? Color(alpha, 23, 90, 104) : Color(alpha, 39, 60, 84),
        active ? Color(alpha, 17, 48, 67) : Color(alpha, 21, 34, 54),
        active ? Color(alpha, 61, 47, 97) : Color(alpha, 30, 37, 61)
    };
    const REAL stops[] = {0.f, .48f, 1.f};
    LinearGradientBrush fill(box, surface[0], surface[2], LinearGradientModeForwardDiagonal);
    fill.SetInterpolationColors(surface, stops, 3);
    g.FillPath(&fill, &path);

    const Color rim[] = {
        active ? Color(255, 140, 247, 224) : Color(205, 145, 180, 209),
        active ? Color(255, 136, 205, 248) : Color(174, 81, 110, 149),
        active ? Color(255, 198, 166, 246) : Color(194, 112, 119, 163)
    };
    LinearGradientBrush edge(box, rim[0], rim[2], LinearGradientModeForwardDiagonal);
    edge.SetInterpolationColors(rim, stops, 3);
    Pen border(&edge, active ? 2.2f : 1.f);
    g.DrawPath(&border, &path);
}

void drawGlassButton(const DRAWITEMSTRUCT& item, HBRUSH background, HFONT label, int dpi, bool primary) {
    RECT bounds = item.rcItem;
    FillRect(item.hDC, &bounds, background);
    const bool disabled = (item.itemState & ODS_DISABLED) != 0;
    {
        Gdiplus::Graphics g(item.hDC);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        const float scale = dpi / 96.f;
        g.ScaleTransform(scale, scale);
        const Gdiplus::RectF r(1.f, 1.f, (bounds.right - bounds.left) / scale - 2.f,
                              (bounds.bottom - bounds.top) / scale - 2.f);
        if (!disabled && (primary || (item.itemState & ODS_SELECTED)))
            glassSurface(g, r, 8.f, true, true);
        else
            glassPanel(g, r, 8.f);
    }
    const int saved = SaveDC(item.hDC);
    wchar_t text[64]{};
    GetWindowTextW(item.hwndItem, text, 64);
    SetBkMode(item.hDC, TRANSPARENT);
    SetTextColor(item.hDC, disabled ? mutedText : settingsText);
    if (label) SelectObject(item.hDC, label);
    DrawTextW(item.hDC, text, -1, &bounds, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    if (item.itemState & ODS_FOCUS) {
        InflateRect(&bounds, -MulDiv(4, dpi, 96), -MulDiv(4, dpi, 96));
        DrawFocusRect(item.hDC, &bounds);
    }
    RestoreDC(item.hDC, saved);
}

void crossSwitchMark(Gdiplus::Graphics& g, float cx, float cy, float size) {
    using namespace Gdiplus;
    auto state = g.Save();
    g.TranslateTransform(cx, cy);
    g.ScaleTransform(size / 32.f, size / 32.f);
    Pen white(Color(255, 250, 254, 255), 2.f);
    white.SetLineJoin(LineJoinRound);
    SolidBrush ink(Color(255, 250, 254, 255));
    for (int corner = 0; corner < 4; ++corner) {
        const Point wedge[] = {{-14, -4}, {-4, -14}, {-4, -4}};
        g.FillPolygon(&ink, wedge, 3);
        g.DrawPolygon(&white, wedge, 3);
        g.RotateTransform(90.f);
    }
    g.Restore(state);
}
