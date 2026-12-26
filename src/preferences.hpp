wstring read(const wstring &name, const wstring &fallback) {
    wchar_t buf[32768];
    DWORD bytes = sizeof(buf);
    return RegGetValueW(HKEY_CURRENT_USER, regPath, name.c_str(), RRF_RT_REG_SZ, nullptr, buf,
                        &bytes) == ERROR_SUCCESS
               ? buf
               : fallback;
}
bool save(const wstring &key, const wstring &value) {
    if (RegSetKeyValueW(HKEY_CURRENT_USER, regPath, key.c_str(), REG_SZ, value.c_str(),
                        DWORD((value.size() + 1) * sizeof(wchar_t))) != ERROR_SUCCESS) {
        error(L"Ayar bu kullanıcı için kaydedilemedi.");
        return false;
    }
    return true;
}
int number(const wstring &name, int fallback, int minVal, int maxVal) {
    auto v = read(name, L"");
    wchar_t *tail;
    long n = wcstol(v.c_str(), &tail, 10);
    return tail != v.c_str() && !*tail && n >= minVal && n <= maxVal ? int(n) : fallback;
}
wstring setting(const wchar_t *prefix, int i) { return wstring(prefix) + std::to_wstring(i); }
void loadSettings() {
    PWSTR p = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &p))) {
        folder = p;
        CoTaskMemFree(p);
    }
    folder = read(L"folder", folder);
    recordSource = static_cast<RecordSource>(number(L"recordSource", 0, 0, 2));
    recordingMonitor = read(L"recordingMonitor", L"");
    const int fps = number(L"recordingFps", 15, 15, 60);
    recordingFps = fps == 30 || fps == 60 ? fps : 15;
    preferRecordingGpu = number(L"preferRecordingGpu", 1, 0, 1) != 0;
    recordSystemAudio = number(L"recordSystemAudio", 0, 0, 1) != 0;
    recordMicrophone = number(L"recordMicrophone", 0, 0, 1) != 0;
    trigger = number(L"trigger", VK_F8, 1, 254);
    if (triggerIndex() == int(triggerKeys.size()))
        trigger = VK_F8;
    format = number(L"format", 0, 0, 2);
    consent = number(L"shareText", 0, 0, 1);
    for (int i = 0; i < 4; i++) {
        mapping[i] = number(setting(L"action", i), mapping[i], 0, recordScreen);
        apps[i] = read(setting(L"app", i), L"");
    }
}
