
enum class TranslationMode { copy, local, online };
// One private mapping per request. The worker cannot contact the network before
// the UI acknowledges OCR. Retiring a job closes its channel before starting another.
struct TranslationJob {
    HANDLE process = nullptr, mapping = nullptr;
    LONG *header = nullptr;
    ULONGLONG started = 0;
    unsigned id = 0;
    TranslationMode mode = TranslationMode::local;
    void cancel() {
        KillTimer(window, 2);
        if (process) {
            if (WaitForSingleObject(process, 0) == WAIT_TIMEOUT)
                TerminateProcess(process, 1);
            CloseHandle(process);
        }
        if (header)
            UnmapViewOfFile(header);
        if (mapping)
            CloseHandle(mapping);
        header = nullptr;
        mapping = nullptr;
        process = nullptr;
    }
    bool start(RECT r, const wstring &text, TranslationMode next = TranslationMode::local) {
        cancel();
        ++id;
        mode = next;
        int w = r.right - r.left, h = r.bottom - r.top;
        size_t bytes = std::max<size_t>(2097152, size_t(w) * h * 4);
        if (bytes > 256 * 1024 * 1024 || text.size() > 1048576)
            return false;
        SECURITY_ATTRIBUTES security{sizeof(security), nullptr, TRUE};
        mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, &security, PAGE_READWRITE, 0,
                                     DWORD(bytes + 16), nullptr);
        if (!mapping)
            return false;
        header = static_cast<LONG *>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, 0));
        if (!header)
            return false;
        header[0] = w;
        header[1] = h;
        header[2] = next == TranslationMode::online ? 0 : next == TranslationMode::local ? 7 : 6;
        if (w) {
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = w;
            info.bmiHeader.biHeight = -h;
            info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biPlanes = 1;
            void *bits = nullptr;
            HDC dc = CreateCompatibleDC(frame);
            HBITMAP crop = CreateDIBSection(frame, &info, DIB_RGB_COLORS, &bits, mapping, 16);
            auto old = SelectObject(dc, crop);
            bool ok = dc && crop && old && old != HGDI_ERROR &&
                BitBlt(dc, 0, 0, w, h, frame, r.left, r.top, SRCCOPY);
            GdiFlush();
            if (ok && next == TranslationMode::local && size_t(w) * h * 4 <= 32 * 1024 * 1024) {
                const auto* begin = static_cast<const BYTE*>(bits);
                visualCrop.assign(begin, begin + size_t(w) * h * 4);
                visualWidth = w;
                visualHeight = h;
            }
            if (old && old != HGDI_ERROR) SelectObject(dc, old);
            DeleteObject(crop);
            DeleteDC(dc);
            if (!ok)
                return false;
        } else {
            header[3] = LONG(text.size() * 2);
            memcpy(header + 4, text.data(), header[3]);
        }
        HANDLE handles[] = {mapping};
        process = startInternalProcess(L"--translate", handles);
        SetHandleInformation(mapping, HANDLE_FLAG_INHERIT, 0);
        if (!process) return false;
        started = GetTickCount64();
        return SetTimer(window, 2, 35, nullptr) != 0;
    }
} job;

wstring retrySource;

void showLocalTranslation(const wstring& source) {
    retrySource = source;
    boxOriginal = source;
    const auto result = visualLines.empty() ? poe::translate(source) : translateVisualSource();
    wstring summary;
    if (!result.matched)
        summary = L"Yerel sözlükte eşleşme yok.";
    else if (result.unmatched)
        summary = result.text + L"\r\n\r\n[EN] Yerel sözlükte eşleşmeyen satır.";
    else
        summary = result.text;
    displayText(summary, result.matched != 0, result.unmatched != 0);
}

void startTranslation(RECT r, const wstring&) {
    clearVisualTranslation();
    retrySource.clear();
    boxOriginal.clear();
    boxWanted = true;
    displayText(L"Metin okunuyor…", false);
    if (!job.start(r, L"")) {
        job.cancel();
        clearVisualTranslation();
        displayText(L"Metin okuma başlatılamadı.", false);
    }
}

void editTranslationSource(const wstring& source) {
    job.cancel();
    if (source != boxOriginal) updateVisualSources(source);
    if (source.find_first_not_of(L" \r\n\t") == wstring::npos) {
        retrySource.clear();
        boxOriginal.clear();
        displayText(L"Çevrilecek İngilizce metni yeniden seçin.", false);
        return;
    }
    showLocalTranslation(source);
}

void retryTranslation() {
    if (retrySource.empty()) return;
    const wstring source = retrySource;
    if (!consent &&
        MessageBoxW(box, L"Okunan İngilizce metin bu çeviri için MyMemory’ye gönderilecek. Görüntü bilgisayarında kalır. Gönderilsin mi?",
                    title, MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION | MB_TOPMOST) != IDYES)
        return;
    if (!boxWanted || source != retrySource) return;
    displayText(L"Çevrimiçi çeviri alınıyor…", false);
    if (!job.start({}, source, TranslationMode::online)) {
        job.cancel();
        displayText(L"Çevrimiçi çeviri başlatılamadı.", false, true);
    }
}

void cancelOnlineTranslation() {
    if (job.process && job.mode == TranslationMode::online) {
        job.cancel();
        showLocalTranslation(retrySource);
    }
}

wstring translationPayload() {
    const LONG length = job.header[3];
    if (length <= 0 || length > 2097152 || length % 2 != 0) return {};
    return wstring(reinterpret_cast<wchar_t*>(job.header + 4), length / 2);
}

void pollTranslation() {
    if (!job.process) return;
    const auto mode = job.mode;
    const bool workerExited = WaitForSingleObject(job.process, 0) == WAIT_OBJECT_0;
    const LONG state = InterlockedCompareExchange(job.header + 2, 0, 0);
    if (state == 1 && mode == TranslationMode::online) {
        InterlockedExchange(job.header + 2, 5);
        return;
    }
    if ((state == 1 && mode != TranslationMode::online) || (state >= 2 && state <= 4)) {
        auto value = translationPayload();
        if (mode == TranslationMode::local && state == 1) value = readVisualLines(value);
        job.cancel();
        if (mode == TranslationMode::copy) {
            if (state == 4 || value.empty()) error(value.empty() ? L"Metin okunamadı." : value.c_str());
            else if (!copyText(window, value)) error(L"Metin panoya kopyalanamadı.");
        } else if (mode == TranslationMode::local && state == 1 && !value.empty()) {
            showLocalTranslation(value);
        } else if (state == 2 && !value.empty()) {
            if (mode == TranslationMode::online && !visualLines.empty()) value = mergeOnlineVisualTranslation(value);
            displayText(value, true);
        } else {
            if (mode == TranslationMode::local) clearVisualTranslation();
            displayText(state == 4 && !value.empty() ? value : L"Çeviri alınamadı.",
                        false, mode == TranslationMode::online);
        }
    } else if (workerExited || GetTickCount64() - job.started > 45000) {
        job.cancel();
        if (mode == TranslationMode::local) clearVisualTranslation();
        if (mode == TranslationMode::copy) error(L"Metin okuma tamamlanamadı.");
        else displayText(L"İşlem tamamlanamadı. Alanı yeniden seçebilir veya tekrar deneyebilirsin.",
                         false, mode == TranslationMode::online);
    }
}
