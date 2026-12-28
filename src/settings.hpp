HICON appIcons[4]{};
void refreshIcon(int i) {
    if (appIcons[i])
        DestroyIcon(appIcons[i]);
    appIcons[i] = nullptr;
    if (apps[i].size() < 5 || apps[i][1] != L':' ||
        _wcsicmp(apps[i].c_str() + apps[i].size() - 4, L".exe"))
        return;
    ExtractIconExW(apps[i].c_str(), 0, &appIcons[i], nullptr, 1);
}
bool drawAppIcon(Gdiplus::Graphics &g, int i, float x, float y) {
    if (!appIcons[i] || mapping[i] != launchApp)
        return false;
    Gdiplus::Bitmap icon(appIcons[i]);
    return g.DrawImage(&icon, Gdiplus::RectF(x - 15, y - 15, 30, 30)) == Gdiplus::Ok;
}
void actionIcon(Gdiplus::Graphics &, int, float, float);
HWND feedback;
HBRUSH settingsBrush() {
    static HBRUSH brush = CreateSolidBrush(settingsBackground);
    return brush;
}
HBRUSH panelBrush() {
    static HBRUSH brush = CreateSolidBrush(panelBackground);
    return brush;
}
HBRUSH fieldBrush() {
    static HBRUSH brush = CreateSolidBrush(fieldBackground);
    return brush;
}
int scaled(int v);
int layoutDpi = 96;

void paintSettingsField(HWND h, HDC dc, bool combo) {
    using namespace Gdiplus;
    RECT bounds{};
    GetClientRect(h, &bounds);
    FillRect(dc, &bounds, panelBrush());
    const float scale = layoutDpi / 96.f;
    const bool enabled = IsWindowEnabled(h) != FALSE;
    const bool focused = GetFocus() == h;
    wchar_t caption[512]{};
    if (combo) {
        const auto item = SendMessageW(h, CB_GETCURSEL, 0, 0);
        if (item != CB_ERR) {
            const auto length = SendMessageW(h, CB_GETLBTEXTLEN, item, 0);
            if (length >= 0 && length < static_cast<LRESULT>(std::size(caption)))
                SendMessageW(h, CB_GETLBTEXT, item, reinterpret_cast<LPARAM>(caption));
        }
    } else {
        GetWindowTextW(h, caption, int(std::size(caption)));
    }
    {
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        const Color outline = focused ? Color(255, 156, 237, 225) : Color(255, 72, 100, 130);
        if (combo && bounds.right > scaled(28) && bounds.bottom > scaled(12)) {
            GraphicsPath field;
            roundedGlassPath(field, RectF(.5f, .5f, float(bounds.right - 1), float(bounds.bottom - 1)), 7.f * scale);
            SolidBrush fill(enabled ? Color(255, 12, 23, 39) : Color(255, 22, 34, 50));
            Pen line(outline, focused ? 1.5f * scale : scale);
            g.FillPath(&fill, &field);
            g.DrawPath(&line, &field);
            Pen arrow(enabled ? Color(255, 168, 229, 221) : Color(255, 115, 140, 164), 1.55f * scale);
            arrow.SetLineJoin(LineJoinRound);
            const float x = bounds.right - 15.f * scale, y = bounds.bottom / 2.f;
            const PointF chevron[] = {{x - 4.f * scale, y - 2.f * scale}, {x, y + 2.f * scale},
                                     {x + 4.f * scale, y - 2.f * scale}};
            g.DrawLines(&arrow, chevron, 3);
        } else if (!combo) {
            const bool checked = SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED;
            const float size = 16.f * scale, y = (bounds.bottom - size) / 2.f;
            GraphicsPath frame;
            roundedGlassPath(frame, RectF(1.f, y, size, size), 4.f * scale);
            SolidBrush fill(checked ? Color(255, 53, 127, 129) : Color(255, 12, 23, 39));
            Pen line(checked ? Color(255, 156, 237, 225) : outline, scale);
            g.FillPath(&fill, &frame);
            g.DrawPath(&line, &frame);
            if (checked) {
                Pen mark(Color(255, 232, 255, 249), 1.65f * scale);
                mark.SetLineJoin(LineJoinRound);
                const PointF tick[] = {{1.f + 4.f * scale, y + 8.f * scale},
                    {1.f + 7.f * scale, y + 11.f * scale}, {1.f + 12.f * scale, y + 5.f * scale}};
                g.DrawLines(&mark, tick, 3);
            }
        }
    }
    const int save = SaveDC(dc);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, enabled ? settingsText : mutedText);
    if (font) SelectObject(dc, font);
    bounds.left += scaled(combo ? 9 : 24);
    bounds.right -= scaled(combo ? 27 : 1);
    DrawTextW(dc, caption, -1, &bounds, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    if (focused && !combo) DrawFocusRect(dc, &bounds);
    RestoreDC(dc, save);
}

LRESULT CALLBACK settingsFieldProc(HWND h, UINT message, WPARAM w, LPARAM l) {
    constexpr wchar_t procKey[] = L"CrossSwitchFieldProc";
    auto original = reinterpret_cast<WNDPROC>(GetPropW(h, procKey));
    const bool combo = GetPropW(h, L"CrossSwitchCombo") != nullptr;
    if (message == WM_PAINT) {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(h, &ps);
        paintSettingsField(h, dc, combo);
        EndPaint(h, &ps);
        return 0;
    }
    if (message == WM_PRINTCLIENT) {
        paintSettingsField(h, reinterpret_cast<HDC>(w), combo);
        return 0;
    }
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_NCDESTROY) {
        RemovePropW(h, procKey);
        RemovePropW(h, L"CrossSwitchCombo");
    }
    if (!original) return DefWindowProcW(h, message, w, l);
    const auto result = CallWindowProcW(original, h, message, w, l);
    if (message == WM_SETFOCUS || message == WM_KILLFOCUS || message == WM_ENABLE ||
        message == BM_SETCHECK || message == CB_SETCURSEL || message == WM_LBUTTONUP || message == WM_KEYUP)
        InvalidateRect(h, nullptr, FALSE);
    return result;
}

HWND control(const wchar_t *cls, const wchar_t *label, int style, int x, int y, int w, int h,
             int id) {
    HWND c = CreateWindowExW(0, cls, label, WS_CHILD | WS_VISIBLE | style, scaled(x), scaled(y),
                             scaled(w), scaled(h), window, (HMENU)(INT_PTR)id, instance, nullptr);
    SetWindowTheme(c, L"DarkMode_Explorer", nullptr);
    SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
    const bool combo = wcscmp(cls, L"COMBOBOX") == 0;
    const bool check = wcscmp(cls, L"BUTTON") == 0 && (style & BS_TYPEMASK) == BS_AUTOCHECKBOX;
    if (c && (combo || check)) {
        if (combo) SetPropW(c, L"CrossSwitchCombo", reinterpret_cast<HANDLE>(1));
        auto proc = reinterpret_cast<HANDLE>(GetWindowLongPtrW(c, GWLP_WNDPROC));
        if (proc && SetPropW(c, L"CrossSwitchFieldProc", proc))
            SetWindowLongPtrW(c, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(settingsFieldProc));
    }
    return c;
}
void option(HWND box, const wchar_t *name) { SendMessageW(box, CB_ADDSTRING, 0, (LPARAM)name); }
bool pickApp(int i) {
    wchar_t path[32768]{};
    OPENFILENAMEW dlg{sizeof(dlg)};
    dlg.hwndOwner = window;
    dlg.lpstrFilter = L"Uygulama (*.exe)\0*.exe\0";
    dlg.lpstrFile = path;
    dlg.nMaxFile = 32768;
    dlg.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&dlg))
        return false;
    wstring chosen = path;
    if (chosen.size() < 4 || _wcsicmp(chosen.c_str() + chosen.size() - 4, L".exe")) {
        error(L"Bir .exe dosyası seçin.");
        return false;
    }
    if (!save(setting(L"app", i), chosen))
        return false;
    apps[i] = chosen;
    refreshIcon(i);
    return true;
}
void chooseFolder() {
    BROWSEINFOW bi{};
    bi.hwndOwner = window;
    bi.lpszTitle = L"Ekran görüntülerinin kaydedileceği klasör";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    auto p = SHBrowseForFolderW(&bi);
    wchar_t dir[MAX_PATH];
    if (p && SHGetPathFromIDListW(p, dir) && save(L"folder", dir)) {
        folder = dir;

        SetWindowTextW(folderBox, dir);
    }
    CoTaskMemFree(p);
}
constexpr int keyBase = 100, actionId = 110, exeId = 111, monitorId = 112;
constexpr int systemAudioId = 113, microphoneId = 114, recordingFpsId = 115, gpuEncodingId = 116, recordSourceId = 117;
constexpr int screenshotResolutionId = 118, recordingResolutionId = 119;
constexpr int guideButtonId = 25;
HWND recordSourceBox;
HWND monitorBox;
HWND screenshotResolution, recordingResolution;
std::vector<wstring> monitorChoices;

wstring resolutionText(SIZE size) {
    return std::to_wstring(size.cx) + L" × " + std::to_wstring(size.cy) + L" px";
}

void refreshCaptureResolutions() {
    if (!screenshotResolution || !recordingResolution) return;
    const RECT desktop = desktopCaptureBounds();
    wstring screenshot = L"Alıntı · Tam ekran: " +
        resolutionText({desktop.right - desktop.left, desktop.bottom - desktop.top});
    if (lastScreenshotSize.cx) screenshot += L"   ·   Son: " + resolutionText(lastScreenshotSize);
    wstring recording = L"Kayıt · ";
    if (recordingJob.active()) {
        recording += L"Geçerli: " + resolutionText(recordingOutputSize(recordingJob.channel->source));
    } else if (recordSource == RecordSource::monitor) {
        const auto expected = recordingOutputSize(recordingMonitorBounds());
        recording += expected.cx ? L"Çıkış: " + resolutionText(expected) : L"Monitör bağlı değil";
    } else {
        recording += recordSource == RecordSource::area ? L"Alana göre" : L"Pencereye göre";
    }
    if (lastRecordingSize.cx && !recordingJob.active())
        recording += L"   ·   Son: " + resolutionText(lastRecordingSize);
    SetWindowTextW(screenshotResolution, screenshot.c_str());
    SetWindowTextW(recordingResolution, recording.c_str());
}

void refreshRecordingMonitors() {
    if (!monitorBox) return;
    SendMessageW(monitorBox, CB_RESETCONTENT, 0, 0);
    monitorChoices = {L""};
    option(monitorBox, L"Tüm ekranlar");
    int selected = 0;
    for (const auto& display : availableRecordingMonitors()) {
        monitorChoices.push_back(display.id);
        option(monitorBox, display.label.c_str());
        if (display.id == recordingMonitor)
            selected = int(monitorChoices.size()) - 1;
    }
    if (!selected && !recordingMonitor.empty()) {
        monitorChoices.push_back(recordingMonitor);
        option(monitorBox, L"Seçili monitör bağlı değil");
        selected = int(monitorChoices.size()) - 1;
    }
    SendMessageW(monitorBox, CB_SETCURSEL, selected, 0);
    refreshCaptureResolutions();
}
int selectedDirection = 0;
HWND directionKeys[4], assignmentTitle, assignmentBox, assignmentHint, exeButton;
HFONT headingFont, sectionFont, cardFont;
int settingsWidth = 760, settingsHeight = 724, settingsLower = 0;
bool compactSettings = false;
const wchar_t *arrows[] = {L"→", L"←", L"↑", L"↓"};
const wchar_t *shortActions[] = {L"Çeviri", L"Görüntü", L"Tüm ekran", L"Uygulama", L"Kapalı", L"Metni kopyala", L"Ekran kaydı"};
const wchar_t *actionHints[] = {L"Seçtiğin metnin Türkçe çevirisini gösterir.",
                                L"↑ Tam ekran    ↓ Alan seçimi",
                                L"Bağlı ekranların tamamını tek görüntüye kaydeder.", L"",
                                L"Bu yöndeki hareket işlem başlatmaz.", L"Seçtiğin yazıyı internet kullanmadan panoya kopyalar.", L"MP4 kaydını başlatır. Aynı hareket kaydı durdurur."};

int scaled(int v) { return MulDiv(v, layoutDpi, 96); }
wstring keyCaption(int i) {
    if (mapping[i] == recordScreen && badgeBegan && !recordingJob.stopping())
        return L"Kaydı durdur";
    if (mapping[i] == 3 && !apps[i].empty()) {
        auto name = apps[i].substr(apps[i].find_last_of(L'\\') + 1);
        if (name.size() > 4)
            name.resize(name.size() - 4);
        return name;
    }
    return shortActions[mapping[i]];
}
void refreshAssignment() {
    int i = selectedDirection;
    SetWindowTextW(assignmentTitle, (wstring(directions[i]) + L" yönü").c_str());
    SendMessageW(assignmentBox, CB_SETCURSEL, mapping[i], 0);
    SetWindowTextW(assignmentHint, mapping[i] == 3 ? apps[i].c_str() : actionHints[mapping[i]]);
    ShowWindow(exeButton, mapping[i] == 3 ? SW_SHOW : SW_HIDE);
    for (int j = 0; j < 4; j++) {
        wstring accessible = wstring(directions[j]) + L" yönü, " + keyCaption(j);
        if (i == j)
            accessible += L", seçili";
        SetWindowTextW(directionKeys[j], accessible.c_str());
        InvalidateRect(directionKeys[j], nullptr, TRUE);
    }
}
void drawDirection(const DRAWITEMSTRUCT &item) {
    int i = int(item.CtlID) - keyBase;
    bool active = i == selectedDirection;
    HDC dc = item.hDC;
    int saved = SaveDC(dc);
    RECT r = item.rcItem;
    FillRect(dc, &r, panelBrush());
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, settingsText);
    {
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.ScaleTransform(layoutDpi / 96.f, layoutDpi / 96.f);
        glassSurface(g, Gdiplus::RectF(2, 2, 96, 66), 13.f, active, true);
        if (!drawAppIcon(g, i, 50, 25))
            actionIcon(g, mapping[i], 50, 25);
    }
    RECT direction{scaled(10), scaled(6), scaled(30), scaled(27)};
    SelectObject(dc, font);
    SetTextColor(dc, active ? glassAccent : mutedText);
    DrawTextW(dc, arrows[i], -1, &direction, DT_SINGLELINE | DT_VCENTER);
    SetTextColor(dc, settingsText);
    RECT bottom = r;
    bottom.top = scaled(41);
    bottom.bottom -= scaled(5);
    bottom.left += scaled(3);
    bottom.right -= scaled(3);
    SelectObject(dc, cardFont);
    DrawTextW(dc, keyCaption(i).c_str(), -1, &bottom,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    if (item.itemState & ODS_FOCUS) {
        InflateRect(&r, -scaled(4), -scaled(4));
        DrawFocusRect(dc, &r);
    }
    RestoreDC(dc, saved);
}
void drawSettingsButton(const DRAWITEMSTRUCT& item) {
    const bool footer = item.CtlID == 23 || item.CtlID == 24 || item.CtlID == guideButtonId;
    drawGlassButton(item, footer ? settingsBrush() : panelBrush(), font, layoutDpi, item.CtlID == 24);
}

void paintSettingsCanvas(HDC dc) {
    using namespace Gdiplus;
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.ScaleTransform(layoutDpi / 96.f, layoutDpi / 96.f);
    const RectF canvas(0, 0, float(settingsWidth), float(settingsHeight));
    SolidBrush background(Color(255, 10, 17, 30));
    g.FillRectangle(&background, canvas);
    const RectF header(0, 0, float(settingsWidth), 70.f);
    LinearGradientBrush tint(header, Color(255, 25, 44, 65), Color(255, 16, 25, 46), LinearGradientModeHorizontal);
    g.FillRectangle(&tint, header);
    glassSurface(g, RectF(23, 16, 34, 34), 10.f, true, true);
    crossSwitchMark(g, 40, 33, 20);
    glassPanel(g, RectF(16, 76, compactSettings ? float(settingsWidth - 32) : 332.f, 235.f), 16.f);
    glassPanel(g, compactSettings ? RectF(16, 316, float(settingsWidth - 32), 151.f)
                                  : RectF(369, 76, float(settingsWidth - 385), 235.f), 16.f);
    crossSwitchMark(g, compactSettings ? 266.f : 182.f, 194.f, 25.f);
    glassPanel(g, RectF(16, float(settingsLower + 323), float(settingsWidth - 32), 282.f), 16.f);
    glassPanel(g, RectF(16, float(settingsLower + 615), float(settingsWidth - 32), 51.f), 12.f);
}
HFONT settingsFont(int height, int weight) {
    return CreateFontW(-scaled(height), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                       CLEARTYPE_QUALITY, 0, L"Segoe UI");
}
void buildSettings() {
    MONITORINFO monitor{sizeof(monitor)};
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor);
    const int screenDpi=GetDpiForWindow(window);
    const bool compact=MulDiv(monitor.rcWork.right-monitor.rcWork.left,96,screenDpi)<790;
    const int layoutWidth=compact?550:760, layoutHeight=compact?889:724;
    compactSettings = compact;
    settingsWidth = layoutWidth;
    settingsHeight = layoutHeight;
    settingsLower = compact ? 165 : 0;
    layoutDpi = std::min<int>({int(GetDpiForWindow(window)),
                               MulDiv(monitor.rcWork.right - monitor.rcWork.left, 96, layoutWidth+30),
                               MulDiv(monitor.rcWork.bottom - monitor.rcWork.top, 96, layoutHeight+60)});
    RECT client{0, 0, scaled(layoutWidth), scaled(layoutHeight)};
    AdjustWindowRectExForDpi(&client, GetWindowLongW(window, GWL_STYLE), FALSE, 0,
                             GetDpiForWindow(window));
    SetWindowPos(window, nullptr, 0, 0, client.right - client.left, client.bottom - client.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    font = settingsFont(15, FW_NORMAL);
    headingFont = settingsFont(25, FW_SEMIBOLD);
    sectionFont = settingsFont(18, FW_SEMIBOLD);
    cardFont = settingsFont(14, FW_NORMAL);

    auto label = [&](const wchar_t *t, int x, int y, int w, int h, HFONT f) {
        auto c = control(L"STATIC", t, SS_NOPREFIX, x, y, w, h, 0);
        SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE);
        return c;
    };
    label(L"CrossSwitch Ayarları", 69, 12, 338, 34, headingFont);
    label(L"Yön atamaları", 70, 47, 200, 21, font);
    label(L"Tetik tuşu", layoutWidth-252, 25, 78, 21, font);
    keyBox = control(L"BUTTON", triggerName(trigger).c_str(), BS_OWNERDRAW | BS_NOTIFY | WS_TABSTOP,
                     layoutWidth-168, 18, 144, 34, triggerButtonId);
    label(L"Klavye / fare düğmesi", layoutWidth-168, 55, 144, 19, cardFont);
    const POINT positions[] = {{240, 159}, {24, 159}, {132, 84}, {132, 234}};
    for (int i = 0; i < 4; i++) {
        refreshIcon(i);
        directionKeys[i] = control(L"BUTTON", directions[i], BS_OWNERDRAW | WS_TABSTOP,
                                   positions[i].x+(compact?84:0), positions[i].y, 100, 70, keyBase + i);
    }
    const BOOL darkCaption = TRUE;
    DwmSetWindowAttribute(window, 20, &darkCaption, sizeof(darkCaption));
    const DWORD rounded = 2;
    DwmSetWindowAttribute(window, 33, &rounded, sizeof(rounded));
    DwmSetWindowAttribute(window, 35, &settingsBackground, sizeof(settingsBackground));
    const int editorX=compact?24:393, editorY=compact?210:0;
    const int lowerY=settingsLower;
    assignmentTitle = label(L"", editorX, editorY+112, 334, 30, sectionFont);
    assignmentBox =
        control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, editorX, editorY+152, 343, 190, actionId);
    for (auto action : actions)
        option(assignmentBox, action);
    assignmentHint = control(L"STATIC", L"", SS_NOPREFIX | SS_EDITCONTROL | SS_ENDELLIPSIS, editorX,
                             editorY+190, 343, 45, 0);
    exeButton = control(L"BUTTON", L"Uygulama seç…", WS_TABSTOP | BS_OWNERDRAW, editorX, editorY+232, 163, 32, exeId);
    refreshAssignment();
    label(L"Ekran alıntısı ve kayıt", 24, lowerY+332, 300, 30, sectionFont);
    label(L"Kayıt klasörü", 24, lowerY+372, 100, 24, font);
    folderBox = control(L"EDIT", folder.c_str(), ES_READONLY | ES_AUTOHSCROLL | WS_BORDER, 128, lowerY+369,
                        layoutWidth-392, 26, 0);
    control(L"BUTTON", L"Seç…", WS_TABSTOP | BS_OWNERDRAW, layoutWidth-257, lowerY+368, 59, 28, 20);
    label(L"Biçim", layoutWidth-178, lowerY+371, 49, 24, font);
    HWND fmt = control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, layoutWidth-125, lowerY+368, 101, 150, 21);
    for (auto s : {L"PNG", L"JPEG", L"BMP"})
        option(fmt, s);
    SendMessageW(fmt, CB_SETCURSEL, format, 0);
    label(L"Kayıt kaynağı", 24, lowerY+409, 110, 25, font);
    recordSourceBox = control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP,
                              134, lowerY+405, layoutWidth-158, 135, recordSourceId);
    for (auto source : {L"Monitör", L"Seçili alan", L"Pencere"})
        option(recordSourceBox, source);
    SendMessageW(recordSourceBox, CB_SETCURSEL, int(recordSource), 0);
    label(L"Kayıt monitörü", 24, lowerY+447, 110, 25, font);
    monitorBox = control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL,
                         134, lowerY+443, layoutWidth-158, 190, monitorId);
    refreshRecordingMonitors();
    EnableWindow(monitorBox, recordSource == RecordSource::monitor);
    label(L"Kayıt sesi", 24, lowerY+486, 100, 25, font);
    HWND systemAudio = control(L"BUTTON", L"Sistem sesi", BS_AUTOCHECKBOX | WS_TABSTOP,
                               134, lowerY+482, 125, 28, systemAudioId);
    HWND microphone = control(L"BUTTON", L"Mikrofon", BS_AUTOCHECKBOX | WS_TABSTOP,
                               270, lowerY+482, 115, 28, microphoneId);
    SendMessageW(systemAudio, BM_SETCHECK, recordSystemAudio ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(microphone, BM_SETCHECK, recordMicrophone ? BST_CHECKED : BST_UNCHECKED, 0);
    label(L"Kare hızı", 24, lowerY+524, 100, 26, font);
    HWND fps = control(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP,
                       134, lowerY+519, 125, 130, recordingFpsId);
    for (int rate : recordingFrameRates)
        option(fps, (std::to_wstring(rate) + L" FPS").c_str());
    SendMessageW(fps, CB_SETCURSEL, recordingFps == 60 ? 2 : recordingFps == 30 ? 1 : 0, 0);
    HWND gpu = control(L"BUTTON", L"GPU hızlandırmayı kullan", BS_AUTOCHECKBOX | WS_TABSTOP,
                       270, lowerY+518, 225, 30, gpuEncodingId);
    SendMessageW(gpu, BM_SETCHECK, preferRecordingGpu ? BST_CHECKED : BST_UNCHECKED, 0);
    screenshotResolution = control(L"STATIC", L"", SS_NOPREFIX | SS_ENDELLIPSIS,
                                   24, lowerY+555, layoutWidth-48, 20, screenshotResolutionId);
    recordingResolution = control(L"STATIC", L"", SS_NOPREFIX | SS_ENDELLIPSIS,
                                  24, lowerY+577, layoutWidth-48, 20, recordingResolutionId);
    refreshCaptureResolutions();
    consentButton = control(L"BUTTON", L"Çevrimiçi çeviride MyMemory için tekrar sorma",
                            BS_AUTOCHECKBOX | WS_TABSTOP, 24, lowerY+620, layoutWidth-48, 27, 22);
    SendMessageW(consentButton, BM_SETCHECK, consent ? BST_CHECKED : BST_UNCHECKED, 0);
    label(L"Çevrimiçi çeviride MyMemory’ye yalnızca metin gönderilir.", 42, lowerY+641, layoutWidth-60, 22, font);
    control(L"BUTTON", L"Menüyü dene", WS_TABSTOP | BS_OWNERDRAW, 24, lowerY+675, 148, 34, 24);
    feedback = label(L"", 185, lowerY+682, layoutWidth-453, 25, font);
    control(L"BUTTON", L"Kılavuz", WS_TABSTOP | BS_OWNERDRAW, layoutWidth-252, lowerY+675, 88, 34, guideButtonId);
    control(L"BUTTON", L"Kapat", WS_TABSTOP | BS_OWNERDRAW, layoutWidth-152, lowerY+675, 128, 34, 23);
}
