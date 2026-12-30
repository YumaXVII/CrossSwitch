BYTE* frameBits = nullptr;
SIZE lastScreenshotSize{};
void refreshCaptureResolutions();

RECT desktopCaptureBounds() {
    const int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    return {x, y, x + GetSystemMetrics(SM_CXVIRTUALSCREEN), y + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
}
HDC selectorBuffer;
HBITMAP selectorBitmap;
HGDIOBJ selectorPrevious;

void releaseSelectorBuffer() {
    if (selectorPrevious && selectorPrevious != HGDI_ERROR) SelectObject(selectorBuffer, selectorPrevious);
    if (selectorBuffer) DeleteDC(selectorBuffer);
    if (selectorBitmap) DeleteObject(selectorBitmap);
    selectorBuffer = nullptr;
    selectorBitmap = nullptr;
    selectorPrevious = nullptr;
}

bool prepareSelectorBuffer() {
    selectorBuffer = CreateCompatibleDC(frame);
    selectorBitmap = selectorBuffer ? CreateCompatibleBitmap(frame, width, height) : nullptr;
    selectorPrevious = selectorBitmap ? SelectObject(selectorBuffer, selectorBitmap) : nullptr;
    if (selectorPrevious && selectorPrevious != HGDI_ERROR) return true;
    releaseSelectorBuffer();
    return false;
}

void releaseFrame() {
    if (frame) {
        if (oldBitmap && oldBitmap != HGDI_ERROR) SelectObject(frame, oldBitmap);
        DeleteDC(frame);
        frame = nullptr;
    }
    if (pixels) {
        DeleteObject(pixels);
        pixels = nullptr;
    }
    oldBitmap = nullptr;
    frameBits = nullptr;
}
bool copyCompositedMonitor(RECT bounds, BYTE* destination, size_t pitch) {
    DesktopGpuCapture desktop;
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (!desktop.open(bounds) || !desktop.enableRgb() || !desktop.map(mapped, 65)) return false;
    const bool copied = capture_pixels::copyVisibleBgra(destination, pitch, mapped.pData,
        mapped.RowPitch, desktop.width, desktop.height);
    desktop.unmap();
    return copied;
}

bool snapshot(bool composited) {
    leftEdge = GetSystemMetrics(SM_XVIRTUALSCREEN);
    topEdge = GetSystemMetrics(SM_YVIRTUALSCREEN);
    width = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    HDC screen = GetDC(nullptr);
    frame = screen ? CreateCompatibleDC(screen) : nullptr;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    pixels = frame ? CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    frameBits = static_cast<BYTE*>(bits);
    oldBitmap = pixels ? SelectObject(frame, pixels) : nullptr;
    bool ok = oldBitmap && oldBitmap != HGDI_ERROR &&
        BitBlt(frame, 0, 0, width, height, screen, leftEdge, topEdge, SRCCOPY | CAPTUREBLT);
    if (screen) ReleaseDC(nullptr, screen);
    if (frameBits && oldBitmap && oldBitmap != HGDI_ERROR && composited) {
        POINT cursor{};
        MONITORINFO monitor{sizeof(monitor)};
        if (GetCursorPos(&cursor) &&
            GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST), &monitor)) {
            const RECT bounds = monitor.rcMonitor;
            const size_t pitch = size_t(width) * 4;
            auto* destination = frameBits + size_t(bounds.top - topEdge) * pitch +
                size_t(bounds.left - leftEdge) * 4;
            GdiFlush();
            // A later DXGI frame can already have lost the hover tooltip.
            if (!ok || !capture_pixels::hasVisiblePixels(destination, pitch,
                    bounds.right - bounds.left, bounds.bottom - bounds.top)) {
                ok = (ok || GetSystemMetrics(SM_CMONITORS) == 1) &&
                     copyCompositedMonitor(bounds, destination, pitch);
            }
        }
    }
    if (!ok)
        releaseFrame();
    return ok;
}
wstring uniqueId() {
    GUID g;
    wchar_t buf[40]{};
    if (FAILED(CoCreateGuid(&g)))
        return {};
    StringFromGUID2(g, buf, 40);
    return buf;
}
bool encode(HDC source, RECT r, const wstring &path, int type) {
    // Copy the selected pixels into a 24-bit surface, including fully opaque black pixels.
    const wchar_t *ids[] = {L"{557cf406-1a04-11d3-9a73-0000f81ef32e}",
                            L"{557cf401-1a04-11d3-9a73-0000f81ef32e}",
                            L"{557cf400-1a04-11d3-9a73-0000f81ef32e}"};
    CLSID encoder;
    CLSIDFromString(ids[type], &encoder);
    Gdiplus::Bitmap bitmap(r.right - r.left, r.bottom - r.top, PixelFormat24bppRGB);
    {
        Gdiplus::Graphics graphics(&bitmap);
        HDC dc = graphics.GetHDC();
        if (!dc)
            return false;
        BOOL ok =
            BitBlt(dc, 0, 0, r.right - r.left, r.bottom - r.top, source, r.left, r.top, SRCCOPY);
        graphics.ReleaseHDC(dc);
        if (!ok)
            return false;
    }
    Gdiplus::EncoderParameters jpeg{};
    ULONG quality = 98;
    if (type == 1) {
        jpeg.Count = 1;
        jpeg.Parameter[0].Guid = Gdiplus::EncoderQuality;
        jpeg.Parameter[0].Type = Gdiplus::EncoderParameterValueTypeLong;
        jpeg.Parameter[0].NumberOfValues = 1;
        jpeg.Parameter[0].Value = &quality;
    }
    return bitmap.Save(path.c_str(), &encoder, type == 1 ? &jpeg : nullptr) == Gdiplus::Ok;
}

constexpr UINT savedMessage = WM_APP + 6;
constexpr UINT screenshotClipboardMessage = WM_APP + 7;
unsigned saving = 0;

bool copyScreenshot(RECT r) {
    const LONG imageWidth = r.right - r.left;
    const LONG imageHeight = r.bottom - r.top;
    const uint64_t byteCount = uint64_t(imageWidth) * imageHeight * 4;
    if (!frameBits || imageWidth <= 0 || imageHeight <= 0 || byteCount > MAXDWORD)
        return false;
    BITMAPINFOHEADER header{};
    header.biSize = sizeof(header);
    header.biWidth = imageWidth;
    header.biHeight = imageHeight;
    header.biPlanes = 1;
    header.biBitCount = 32;
    header.biCompression = BI_RGB;
    header.biSizeImage = DWORD(byteCount);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, sizeof(header) + size_t(byteCount));
    if (!memory) return false;
    auto* dib = static_cast<BYTE*>(GlobalLock(memory));
    bool copied = false;
    if (dib) {
        const size_t pitch = size_t(width) * 4;
        GdiFlush();
        std::memcpy(dib, &header, sizeof(header));
        capture_pixels::copyClipboardBgra(dib + sizeof(header),
            frameBits + size_t(r.top) * pitch + size_t(r.left) * 4, pitch, imageWidth, imageHeight);
        GlobalUnlock(memory);
        for (int attempt = 0; attempt < 4; ++attempt) {
            if (OpenClipboard(window)) {
                copied = EmptyClipboard() && SetClipboardData(CF_DIB, memory);
                CloseClipboard();
                break;
            }
            if (attempt < 3) Sleep(10);
        }
    }
    if (!copied) GlobalFree(memory);
    return copied;
}

void saveImage(HBITMAP bitmap, RECT r, wstring path, int type, HWND owner) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    HDC dc = CreateCompatibleDC(nullptr);
    auto old = SelectObject(dc, bitmap);
    auto temp = path + L".part";
    bool ok = dc && old && encode(dc, r, temp, type) && MoveFileW(temp.c_str(), path.c_str());
    if (!ok)
        DeleteFileW(temp.c_str());
    SelectObject(dc, old);
    DeleteDC(dc);
    DeleteObject(bitmap);
    CoUninitialize();
    PostMessageW(owner, savedMessage, ok ? r.right - r.left : 0, ok ? r.bottom - r.top : 0);
}
void startSelectedRecording(RECT source, HWND target = nullptr);
void finishCapture(RECT r) {
    if (captureAction == recordScreen) {
        OffsetRect(&r, leftEdge, topEdge);
        releaseFrame();
        DwmFlush();
        startSelectedRecording(r);
        return;
    }
    if (captureAction == copyArea) {
        bool started = job.start(r, L"", TranslationMode::copy);
        releaseFrame();
        if (!started) {
            job.cancel();
            error(L"Metin okuma başlatılamadı.");
        }
        return;
    }
    if (captureAction == translateArea) {
        anchor = r;
        OffsetRect(&anchor, leftEdge, topEdge);
        retrySource.clear();
        startTranslation(r, L"");
        releaseFrame();
        return;
    }
    if (!copyScreenshot(r)) PostMessageW(window, screenshotClipboardMessage, 0, 0);
    wchar_t stamp[48];
    SYSTEMTIME t;
    GetLocalTime(&t);
    swprintf_s(stamp, L"%04d-%02d-%02d_%02d-%02d-%02d", t.wYear, t.wMonth, t.wDay, t.wHour,
               t.wMinute, t.wSecond);
    wstring id = uniqueId();
    if (id.empty() || saving >= 3 || folder.empty()) {
        releaseFrame();
        error(L"Kayıt başlatılamadı. Klasörü kontrol edin veya kaydın bitmesini bekleyin.");
        return;
    }
    wstring path = folder + L"\\Yon-" + stamp + L"-" + id.substr(1, 36) + L"." + extensions[format];
    GdiFlush();
    auto bitmap = pixels;
    pixels = nullptr;
    releaseFrame();
    try {
        std::thread(saveImage, bitmap, r, path, format, window).detach();
        ++saving;
    } catch (...) {
        DeleteObject(bitmap);
        error(L"Kayıt işlemi başlatılamadı.");
    }
}
RECT selection() {
    return {std::min(start.x, end.x), std::min(start.y, end.y), std::max(start.x, end.x),
            std::max(start.y, end.y)};
}
POINT bounded(LPARAM l) {
    return {std::clamp(GET_X_LPARAM(l), 0, width), std::clamp(GET_Y_LPARAM(l), 0, height)};
}
void closeOverlay() {
    HWND h = overlay;
    overlay = nullptr;
    dragging = false;
    bool ownedFocus = GetForegroundWindow() == h;
    DestroyWindow(h);
    releaseSelectorBuffer();
    if (ownedFocus && IsWindow(returnFocus))
        SetForegroundWindow(returnFocus);
}
bool windowSelection() {
    return captureAction == recordScreen && recordSource == RecordSource::window;
}

HWND recordingWindowAt(POINT point, RECT& bounds) {
    point.x += leftEdge;
    point.y += topEdge;
    for (HWND candidate = GetTopWindow(nullptr); candidate; candidate = GetWindow(candidate, GW_HWNDNEXT)) {
        DWORD pid = 0, cloaked = 0;
        GetWindowThreadProcessId(candidate, &pid);
        if (!pid || pid == GetCurrentProcessId() || !IsWindowVisible(candidate) || IsIconic(candidate) ||
            (GetWindowLongPtrW(candidate, GWL_EXSTYLE) & (WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT)) ||
            candidate == GetShellWindow())
            continue;
        if (SUCCEEDED(DwmGetWindowAttribute(candidate, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked)
            continue;
        if (GetWindowRect(candidate, &bounds) && PtInRect(&bounds, point))
            return candidate;
    }
    return nullptr;
}

void paintSelector(HDC dc, HWND h, RECT selected, bool hasSelection, RECT dirty) {
    using namespace Gdiplus;
    Graphics g(dc);
    g.SetClip(Rect(dirty.left, dirty.top, dirty.right - dirty.left, dirty.bottom - dirty.top));
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    const float scale = GetDpiForWindow(h) / 96.f;
    const int margin = int(14 * scale);
    Font font(L"Segoe UI", 14.f * scale, FontStyleRegular, UnitPixel);
    SolidBrush text(Color(255, 237, 248, 255));
    StringFormat centered;
    centered.SetAlignment(StringAlignmentCenter);
    centered.SetLineAlignment(StringAlignmentCenter);
    const RECT viewport{0, 0, width, height};
    RECT clipped{};
    if (hasSelection && IntersectRect(&clipped, &selected, &viewport)) {
        SolidBrush shade(Color(74, 6, 15, 28));
        g.FillRectangle(&shade, 0, 0, width, int(clipped.top));
        g.FillRectangle(&shade, 0, int(clipped.bottom), width, height - int(clipped.bottom));
        g.FillRectangle(&shade, 0, int(clipped.top), int(clipped.left), int(clipped.bottom - clipped.top));
        g.FillRectangle(&shade, int(clipped.right), int(clipped.top), width - int(clipped.right),
            int(clipped.bottom - clipped.top));
        const RectF outline(float(clipped.left), float(clipped.top),
                           float(clipped.right - clipped.left), float(clipped.bottom - clipped.top));
        Pen shadow(Color(192, 9, 19, 29), 4.f * scale);
        Pen frame(Color(255, 162, 244, 226), 1.5f * scale);
        g.DrawRectangle(&shadow, outline);
        g.DrawRectangle(&frame, outline);
        if (dragging) {
            const float badgeWidth = 126.f * scale, badgeHeight = 30.f * scale;
            const float x = std::clamp(float(clipped.left), 0.f, std::max(0.f, width - badgeWidth));
            const float below = clipped.bottom + 7.f * scale;
            const float y = below + badgeHeight <= height ? below :
                std::max(0.f, clipped.top - badgeHeight - 7.f * scale);
            const RectF position(x, y, badgeWidth, badgeHeight);
            glassPanel(g, position, 8.f * scale);
            wchar_t value[64]{};
            swprintf_s(value, L"%ld × %ld px", selected.right - selected.left, selected.bottom - selected.top);
            g.DrawString(value, -1, &font, position, &centered, &text);
            return;
        }
    }

    POINT cursor{};
    MONITORINFO monitor{sizeof(monitor)};
    GetCursorPos(&cursor);
    GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST), &monitor);
    const int x = std::max(0L, monitor.rcMonitor.left - leftEdge) + margin;
    const int y = std::max(0L, monitor.rcMonitor.top - topEdge) + margin;
    const auto message = windowSelection() ? L"Pencereyi seç  ·  Esc ile vazgeç" :
        captureAction == translateArea ? L"Çevrilecek alanı sürükle  ·  Esc ile vazgeç" :
        captureAction == copyArea ? L"Metin alanını sürükle  ·  Esc ile vazgeç" :
        L"Alanı sürükle  ·  Esc ile vazgeç";
    RectF measured;
    g.MeasureString(message, -1, &font, PointF{}, &measured);
    const RectF hint(float(x), float(y), measured.Width + 30.f * scale, 36.f * scale);
    glassPanel(g, hint, 10.f * scale);
    g.DrawString(message, -1, &font, hint, &centered, &text);
}

HWND frozenView;
void hideFrozenView() {
    if (frozenView) DestroyWindow(frozenView);
    frozenView = nullptr;
}
void showFrozenView() {
    if (!frame) return;
    frozenView = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        L"YonSelect", title, WS_POPUP, leftEdge, topEdge, width, height, nullptr, nullptr, instance, nullptr);
    if (frozenView) {
        ShowWindow(frozenView, SW_SHOWNOACTIVATE);
        UpdateWindow(frozenView);
    }
}
LRESULT CALLBACK selectProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (h == frozenView) {
        if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATEANDEAT;
        if (m == WM_ERASEBKGND) return 1;
        if (m == WM_PAINT) {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(h, &ps);
            if (frame) BitBlt(dc, 0, 0, width, height, frame, 0, 0, SRCCOPY);
            EndPaint(h, &ps);
            return 0;
        }
        return DefWindowProcW(h, m, w, l);
    }
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        const RECT dirty = ps.rcPaint;
        RECT selected{};
        bool hasSelection = dragging;
        if (windowSelection()) {
            POINT cursor{};
            GetCursorPos(&cursor);
            ScreenToClient(h, &cursor);
            hasSelection = recordingWindowAt(cursor, selected) != nullptr;
            if (hasSelection) OffsetRect(&selected, -leftEdge, -topEdge);
        } else if (dragging) {
            selected = selection();
        }
        const int saved = SaveDC(selectorBuffer);
        IntersectClipRect(selectorBuffer, dirty.left, dirty.top, dirty.right, dirty.bottom);
        BitBlt(selectorBuffer, dirty.left, dirty.top, dirty.right - dirty.left, dirty.bottom - dirty.top,
               frame, dirty.left, dirty.top, SRCCOPY);
        paintSelector(selectorBuffer, h, selected, hasSelection, dirty);
        RestoreDC(selectorBuffer, saved);
        BitBlt(dc, dirty.left, dirty.top, dirty.right - dirty.left, dirty.bottom - dirty.top,
               selectorBuffer, dirty.left, dirty.top, SRCCOPY);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN:
        if (windowSelection()) return 0;
        start = end = bounded(l);
        dragging = true;
        SetCapture(h);
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    case WM_MOUSEMOVE:
        if (windowSelection()) InvalidateRect(h, nullptr, FALSE);
        if (dragging) {
            const POINT next = bounded(l);
            if (next.x != end.x || next.y != end.y) {
                const RECT previous = selection();
                end = next;
                RECT dirty = selection();
                if (IsRectEmpty(&previous) || IsRectEmpty(&dirty)) {
                    InvalidateRect(h, nullptr, FALSE);
                } else {
                    const LONG badgeLeft = std::max(previous.left, dirty.left);
                    UnionRect(&dirty, &dirty, &previous);
                    const int dpi = GetDpiForWindow(h);
                    dirty.right = std::max<LONG>(dirty.right, badgeLeft + MulDiv(134, dpi, 96));
                    InflateRect(&dirty, MulDiv(5, dpi, 96), MulDiv(42, dpi, 96));
                    InvalidateRect(h, &dirty, FALSE);
                }
            }
        }
        return 0;
    case WM_LBUTTONUP:
        if (windowSelection()) {
            RECT bounds{};
            HWND target = recordingWindowAt(bounded(l), bounds);
            if (target) {
                closeOverlay();
                restoreBox();
                releaseFrame();
                DwmFlush();
                startSelectedRecording(bounds, target);
            }
            return 0;
        }
        if (dragging) {
            end = bounded(l);
            auto r = selection();
            closeOverlay();
            if (r.right > r.left && r.bottom > r.top) {
                if (captureAction == translateArea) selecting = false;
                finishCapture(r);
            } else {
                releaseFrame();
            }
            restoreBox();
        }
        return 0;
    case WM_KEYDOWN:
        if (w != VK_ESCAPE)
            break;
        [[fallthrough]];
    case WM_RBUTTONDOWN:
    case WM_CLOSE:
        closeOverlay();
        releaseFrame();
        restoreBox();
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(w) == WA_INACTIVE && overlay == h)
            PostMessageW(h, WM_CLOSE, 0, 0);
        break;
    }
    return DefWindowProcW(h, m, w, l);
}
