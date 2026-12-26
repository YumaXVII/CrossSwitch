#pragma once

template <size_t Count>
HANDLE startInternalProcess(const wchar_t* mode, HANDLE (&handles)[Count]) {
    wchar_t exe[32768]{};
    const DWORD pathLength = GetModuleFileNameW(nullptr, exe, ARRAYSIZE(exe));
    if (!pathLength || pathLength >= ARRAYSIZE(exe)) return nullptr;
    wstring command = wstring(L"\"") + exe + L"\" " + mode;
    for (HANDLE handle : handles)
        command += L" " + std::to_wstring(reinterpret_cast<uintptr_t>(handle));

    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
    if (!bytes) return nullptr;
    std::vector<BYTE> storage(bytes);
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &bytes))
        return nullptr;
    PROCESS_INFORMATION process{};
    const bool started =
        UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                  handles, sizeof(handles), nullptr, nullptr) &&
        CreateProcessW(exe, command.data(), nullptr, nullptr, TRUE,
                       EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW, nullptr, nullptr,
                       &startup.StartupInfo, &process);
    DeleteProcThreadAttributeList(startup.lpAttributeList);
    if (!started) return nullptr;
    CloseHandle(process.hThread);
    return process.hProcess;
}
