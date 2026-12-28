// Included by the main Win32 UI translation unit. All access is on the UI thread.
HWND box, boxBody, returnFocus;
RECT anchor;
bool boxWanted, selecting;
HFONT boxFont, boxTitleFont, boxButtonFont;
HBRUSH boxBrush;
wstring boxText, boxOriginal;
bool editingSource;
constexpr UINT copyButton = 701, closeButton = 702, onlineButton = 703, editButton = 704;
void editTranslationSource(const wstring& source);
void retryTranslation();
void cancelTranslation();
void restoreVisualTranslation();
HWND retryControl, copyControl, closeControl, editControl;
int boxDpi = 96;

int dip(int value) { return MulDiv(value, boxDpi, 96); }

POINT boxPosition(RECT area, RECT a, int w, int h, int gap) {
    POINT p{a.right + gap, a.top};
    if (p.x + w > area.right) {
        if (a.left - gap - w >= area.left)
            p.x = a.left - gap - w;
        else {
            p.x = a.left;
            p.y = a.bottom + gap + h <= area.bottom ? a.bottom + gap : a.top - h - gap;
        }
    }
    return {std::clamp(p.x, area.left, area.right - w), std::clamp(p.y, area.top, area.bottom - h)};
}
bool copyText(HWND owner, const wstring& text) {
    size_t n = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, n);
    if (!memory)
        return false;
    void *dest = GlobalLock(memory);
    if (dest) {
        memcpy(dest, text.c_str(), n);
        GlobalUnlock(memory);
        if (OpenClipboard(owner)) {
            if (EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory))
                memory = nullptr;
            CloseClipboard();
        }
    }
    if (memory)
        GlobalFree(memory);
    return memory == nullptr;
}
LRESULT CALLBACK boxProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case WM_MOUSEACTIVATE:
        return editingSource ? MA_ACTIVATE : MA_NOACTIVATE;
    case WM_COMMAND:
        if (LOWORD(w) == editButton) {
            if (editingSource) {
                const int length = GetWindowTextLengthW(boxBody);
                wstring text(size_t(length) + 1, L'\0');
                text.resize(GetWindowTextW(boxBody, text.data(), length + 1));
                editTranslationSource(text);
            } else {
                editingSource = true;
                SetWindowLongPtrW(h, GWL_EXSTYLE, GetWindowLongPtrW(h, GWL_EXSTYLE) & ~WS_EX_NOACTIVATE);
                ShowWindow(copyControl, SW_HIDE);
                ShowWindow(retryControl, SW_HIDE);
                SetWindowTextW(editControl, L"Uygula");
                SendMessageW(boxBody, EM_SETREADONLY, FALSE, 0);
                SetWindowTextW(boxBody, boxOriginal.c_str());
                SetForegroundWindow(h);
                SetFocus(boxBody);
                SendMessageW(boxBody, EM_SETSEL, 0, -1);
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        }
        if (LOWORD(w) == onlineButton) {
            retryTranslation();
            return 0;
        }
        if (LOWORD(w) == copyButton)
            copyText(h, boxText);
        if (LOWORD(w) != closeButton)
            return 0;
        [[fallthrough]];
    case WM_CLOSE:
        boxWanted = false;
        editingSource = false;
        cancelTranslation();
        ShowWindow(h, SW_HIDE);
        return 0;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
        SetBkColor((HDC)w, fieldBackground);
        SetTextColor((HDC)w, settingsText);
        return (LRESULT)boxBrush;
    case WM_DRAWITEM: {
        auto* item = reinterpret_cast<DRAWITEMSTRUCT*>(l);
        if (!item || item->CtlType != ODT_BUTTON) break;
        static HBRUSH footer = CreateSolidBrush(panelBackground);
        drawGlassButton(*item, footer, boxButtonFont, boxDpi,
            item->CtlID == onlineButton || (editingSource && item->CtlID == editButton));
        return TRUE;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT r;
        GetClientRect(h, &r);
        {
            Gdiplus::Graphics g(dc);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            Gdiplus::SolidBrush base(Gdiplus::Color(255, 19, 31, 49));
            g.FillRectangle(&base, 0, 0, int(r.right), int(r.bottom));
            glassPanel(g, Gdiplus::RectF(.5f, .5f, float(r.right - 1), float(r.bottom - 1)), float(dip(13)));
            const Gdiplus::RectF accent(float(dip(13)), float(dip(14)), float(dip(3)), float(dip(22)));
            Gdiplus::LinearGradientBrush gradient(accent, Gdiplus::Color(255, 139, 245, 222),
                Gdiplus::Color(255, 186, 166, 246), Gdiplus::LinearGradientModeVertical);
            g.FillRectangle(&gradient, accent);
        }
        auto old = SelectObject(dc, boxTitleFont ? boxTitleFont : boxFont);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, settingsText);
        RECT title{dip(25), dip(8), r.right - dip(73), dip(40)};
        DrawTextW(dc, editingSource ? L"İngilizce metni düzenle" : L"Alan çevirisi", -1, &title,
            DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        if (boxButtonFont) SelectObject(dc, boxButtonFont);
        SetTextColor(dc, glassAccent);
        RECT language{r.right - dip(68), dip(8), r.right - dip(13), dip(40)};
        DrawTextW(dc, L"EN → TR", -1, &language, DT_RIGHT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
        SelectObject(dc, old);
        EndPaint(h, &ps);
        return 0;
    }
    }
    return DefWindowProcW(h, msg, w, l);
}
bool ensureBox() {
    if (box)
        return true;
    WNDCLASSW cls{};
    cls.lpfnWndProc = boxProc;
    cls.hInstance = instance;
    cls.lpszClassName = L"YonTranslation";
    cls.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassW(&cls);
    boxBrush = CreateSolidBrush(fieldBackground);
    box = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, cls.lpszClassName,
                          L"Alan çevirisi", WS_POPUP | WS_CLIPCHILDREN, anchor.left,
                          anchor.top, 1, 1, nullptr, nullptr, instance, nullptr);
    if (!box)
        return false;
    boxBody = CreateWindowExW(0, L"EDIT", L"",
                              WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL |
                                  WS_VSCROLL,
                              0, 0, 1, 1, box, nullptr, instance, nullptr);
    SetWindowTheme(boxBody, L"DarkMode_Explorer", nullptr);
    retryControl = CreateWindowW(L"BUTTON", L"Çevrimiçi", WS_CHILD | BS_OWNERDRAW, 0, 0, 1, 1, box,
                                 (HMENU)(UINT_PTR)onlineButton, instance, nullptr);
    copyControl = CreateWindowW(L"BUTTON", L"Kopyala", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 1, 1,
                                box, (HMENU)(UINT_PTR)copyButton, instance, nullptr);
    closeControl = CreateWindowW(L"BUTTON", L"Kapat", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 1, 1,
                                 box, (HMENU)(UINT_PTR)closeButton, instance, nullptr);
    editControl = CreateWindowW(L"BUTTON", L"Düzelt", WS_CHILD | BS_OWNERDRAW, 0, 0, 1, 1,
                                box, (HMENU)(UINT_PTR)editButton, instance, nullptr);
    SendMessageW(boxBody, EM_SETLIMITTEXT, 32000, 0);
    return true;
}
void displayText(const wstring &value, bool canCopy, bool retry = false) {
    boxText = value;
    if (!ensureBox())
        return;
    editingSource = false;
    SetWindowLongPtrW(box, GWL_EXSTYLE, GetWindowLongPtrW(box, GWL_EXSTYLE) | WS_EX_NOACTIVATE);
    SendMessageW(boxBody, EM_SETREADONLY, TRUE, 0);
    SetWindowTextW(editControl, L"Düzelt");
    const wstring body = boxOriginal.empty() ? value : value + L"\r\n\r\nOkunan İngilizce\r\n" + boxOriginal;
    HMONITOR mon = MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(mon, &info);
    UINT dx = 96, dy = 96;
    GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy);
    boxDpi = dx;
    RECT area = info.rcWork;
    int w = std::min<int>(dip(432), area.right - area.left);
    auto makeFont = [](int size, int weight) {
        return CreateFontW(-dip(size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0,
            CLEARTYPE_QUALITY, 0, L"Segoe UI");
    };
    const HFONT oldFonts[] = {boxFont, boxTitleFont, boxButtonFont};
    boxFont = makeFont(16, FW_NORMAL);
    boxTitleFont = makeFont(17, FW_SEMIBOLD);
    boxButtonFont = makeFont(13, FW_SEMIBOLD);
    for (HWND child : {copyControl, closeControl, retryControl, editControl})
        SendMessageW(child, WM_SETFONT, (WPARAM)boxButtonFont, TRUE);
    SendMessageW(boxBody, WM_SETFONT, (WPARAM)boxFont, TRUE);
    for (auto oldFont : oldFonts) if (oldFont) DeleteObject(oldFont);
    int contentWidth = w - dip(26);
    HDC dc = GetDC(box);
    auto old = SelectObject(dc, boxFont);
    RECT measured{0, 0, contentWidth - dip(22), 0};
    DrawTextW(dc, body.c_str(), -1, &measured,
              DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL);
    SelectObject(dc, old);
    ReleaseDC(box, dc);
    const int maxHeight = std::max(dip(32), std::min<int>(dip(208), area.bottom - area.top - dip(96)));
    const int bodyHeight = std::clamp<int>(measured.bottom + dip(8), dip(32), maxHeight);
    const int h = std::min<int>(area.bottom - area.top, bodyHeight + dip(96));
    POINT p = boxPosition(area, anchor, w, h, dip(12));
    SetWindowPos(box, HWND_TOPMOST, p.x, p.y, w, h, SWP_NOACTIVATE);
    HRGN shape = CreateRoundRectRgn(0, 0, w + 1, h + 1, dip(26), dip(26));
    if (shape && !SetWindowRgn(box, shape, TRUE)) DeleteObject(shape);
    MoveWindow(boxBody, dip(13), dip(44), contentWidth, bodyHeight, TRUE);
    SendMessageW(boxBody, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(dip(8), dip(8)));
    SetWindowTextW(boxBody, body.c_str());
    SendMessageW(boxBody, EM_SETSEL, 0, 0);
    ShowScrollBar(boxBody, SB_VERT, measured.bottom + dip(8) > bodyHeight);
    const int buttonY = h - dip(41);
    const int unit = std::min(dip(80), std::max(1, (w - dip(46)) / 4));
    MoveWindow(copyControl, dip(13), buttonY, unit, dip(29), TRUE);
    MoveWindow(retryControl, dip(19) + unit, buttonY, unit, dip(29), TRUE);
    MoveWindow(editControl, w - dip(19) - unit * 2, buttonY, unit, dip(29), TRUE);
    MoveWindow(closeControl, w - dip(13) - unit, buttonY, unit, dip(29), TRUE);
    ShowWindow(editControl, boxOriginal.empty() ? SW_HIDE : SW_SHOWNA);
    ShowWindow(retryControl, retry ? SW_SHOWNA : SW_HIDE);
    ShowWindow(copyControl, !retry || canCopy ? SW_SHOWNA : SW_HIDE);
    EnableWindow(copyControl, canCopy);
    InvalidateRect(box, nullptr, TRUE);
    if (boxWanted && !selecting)
        ShowWindow(box, SW_SHOWNOACTIVATE);
}
void restoreBox() {
    selecting = false;
    restoreVisualTranslation();
    if (box && boxWanted)
        ShowWindow(box, SW_SHOWNOACTIVATE);
}
