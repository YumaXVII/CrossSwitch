#pragma once

// Only these two inherited handles are available to the recording worker.
constexpr size_t recordingPathCapacity = 32768;
struct RecordingChannel {
    RECT source;
    HWND target;
    DWORD targetProcess;
    int fps;
    BOOL systemAudio, microphone, gpu;
    LONG stop;
    LONG backend; // -1 until at least one frame is accepted
    LONG result;
    LONG retained;
    wchar_t path[recordingPathCapacity];
};

constexpr UINT_PTR recordingPollTimer = 5;

LONG readRecordingFlag(LONG& flag) { return InterlockedCompareExchange(&flag, 0, 0); }

struct RecordingJob {
    HANDLE process = nullptr, mapping = nullptr;
    RecordingChannel* channel = nullptr;

    bool active() const { return process != nullptr; }
    bool stopping() const { return channel && readRecordingFlag(channel->stop) != 0; }

    void stop() {
        if (channel) InterlockedExchange(&channel->stop, 1);
    }

    void close() {
        KillTimer(window, recordingPollTimer);
        if (process) CloseHandle(process);
        if (channel) UnmapViewOfFile(channel);
        if (mapping) CloseHandle(mapping);
        process = mapping = nullptr;
        channel = nullptr;
    }

    void stopAndClose() {
        stop();
        if (process) WaitForSingleObject(process, INFINITE);
        close();
    }

    bool start(RECT source, HWND target, const wstring& path) {
        if (path.size() >= recordingPathCapacity - 9) return false;
        SECURITY_ATTRIBUTES inherited{sizeof(inherited), nullptr, TRUE};
        mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, &inherited, PAGE_READWRITE, 0,
                                     sizeof(RecordingChannel), nullptr);
        if (!mapping) return false;
        channel = static_cast<RecordingChannel*>(
            MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(RecordingChannel)));
        if (!channel) { close(); return false; }

        channel->source = source;
        channel->target = target;
        if (target && !GetWindowThreadProcessId(target, &channel->targetProcess)) {
            close();
            return false;
        }
        channel->fps = recordingFps;
        channel->systemAudio = recordSystemAudio;
        channel->microphone = recordMicrophone;
        channel->gpu = preferRecordingGpu;
        channel->backend = -1;
        channel->result = LONG(RecordingResult::failed);
        wcscpy_s(channel->path, path.c_str());
        if (!SetTimer(window, recordingPollTimer, 50, nullptr)) { close(); return false; }

        const HANDLE self = GetCurrentProcess();
        HANDLE parent = nullptr;
        if (DuplicateHandle(self, self, self, &parent, SYNCHRONIZE, TRUE, 0)) {
            HANDLE handles[] = {mapping, parent};
            process = startInternalProcess(L"--record", handles);
            CloseHandle(parent);
        }
        SetHandleInformation(mapping, HANDLE_FLAG_INHERIT, 0);
        if (!process) { close(); return false; }
        return true;
    }
} recordingJob;
