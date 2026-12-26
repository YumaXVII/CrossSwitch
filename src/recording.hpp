#pragma once

struct RecordingMonitor {
    wstring id, label;
    HMONITOR handle;
    RECT bounds;
};

BOOL CALLBACK collectRecordingMonitor(HMONITOR handle, HDC, LPRECT, LPARAM data) {
    auto& list = *reinterpret_cast<std::vector<RecordingMonitor>*>(data);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(handle, &info)) return TRUE;
    DISPLAY_DEVICEW monitor{};
    monitor.cb = sizeof(monitor);
    EnumDisplayDevicesW(info.szDevice, 0, &monitor, EDD_GET_DEVICE_INTERFACE_NAME);
    wstring id = monitor.DeviceID[0] ? monitor.DeviceID : info.szDevice;
    wstring label = monitor.DeviceString[0] ? monitor.DeviceString : L"Monitör";
    wstring adapter = info.szDevice;
    label += L" · " + adapter.substr(adapter.find_last_of(L'\\') + 1);
    label += L" · " + std::to_wstring(info.rcMonitor.right - info.rcMonitor.left) +
             L" × " + std::to_wstring(info.rcMonitor.bottom - info.rcMonitor.top);
    if (info.dwFlags & MONITORINFOF_PRIMARY) label += L" · Ana ekran";
    list.push_back({id, label, handle, info.rcMonitor});
    return TRUE;
}

std::vector<RecordingMonitor> availableRecordingMonitors() {
    std::vector<RecordingMonitor> list;
    EnumDisplayMonitors(nullptr, nullptr, collectRecordingMonitor, reinterpret_cast<LPARAM>(&list));
    return list;
}

constexpr UINT_PTR recordingTimer = 4;
HWND recordingBadge;
HMONITOR badgeDisplay;
ULONGLONG badgeBegan;
WPARAM badgeBackend;

void formatRecordingElapsed(wchar_t (&elapsed)[32]) {
    const ULONGLONG seconds = (GetTickCount64() - badgeBegan) / 1000;
    swprintf_s(elapsed, L"%02llu:%02llu", seconds / 60, seconds % 60);
}

void updateRecordingBadge() {
    if (!recordingBadge) return;
    wchar_t elapsed[32]{};
    formatRecordingElapsed(elapsed);
    const auto backend = (badgeBackend & 1) ? L" · DXGI" : L" · GDI";
    const auto encoder = (badgeBackend & 2) ? L" · GPU" : L" · CPU";
    SetWindowTextW(recordingBadge, (wstring(L"CrossSwitch · Kayıt ") + elapsed + backend + encoder +
                                    ((badgeBackend & 4) ? L" · NV12" : L"") +
                                    ((badgeBackend & 8) ? L" · Paylaşımlı GPU" : L"")).c_str());
    InvalidateRect(recordingBadge, nullptr, FALSE);
}

LRESULT CALLBACK recordingBadgeProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (msg == WM_PAINT) {
        using namespace Gdiplus;
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(h, &paint);
        {
            Graphics g(dc);
            const float scale = GetDpiForWindow(h) / 96.f;
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            g.ScaleTransform(scale, scale);
            g.Clear(Color(255, 19, 31, 49));
            glassPanel(g, RectF(.5f, .5f, 127.f, 33.f), 12.f);
            SolidBrush red(Color(255, 255, 101, 119)), white(Color(255, 248, 251, 255));
            SolidBrush muted(Color(255, 176, 202, 224));
            Pen ring(Color(255, 140, 62, 78), 1.2f);
            g.DrawEllipse(&ring, 10.f, 10.f, 14.f, 14.f);
            g.FillEllipse(&red, 13.f, 13.f, 8.f, 8.f);

            wchar_t elapsed[32]{};
            formatRecordingElapsed(elapsed);
            FontFamily family(L"Segoe UI");
            Font font(&family, 15.f, FontStyleBold, UnitPixel);
            Font label(&family, 13.f, FontStyleRegular, UnitPixel);
            StringFormat align;
            align.SetLineAlignment(StringAlignmentCenter);
            g.DrawString(L"Kayıt", -1, &label, RectF(31, 0, 36, 34), &align, &muted);
            g.DrawString(elapsed, -1, &font, RectF(69, 0, 55, 34), &align, &white);
        }
        EndPaint(h, &paint);
        return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}

void showRecordingBadge(WPARAM backend) {
    badgeBackend = backend;
    badgeBegan = GetTickCount64();
    MONITORINFO info{sizeof(info)};
    if (!GetMonitorInfoW(badgeDisplay, &info)) return;
    UINT dpi = 96, vertical = 96;
    GetDpiForMonitor(badgeDisplay, MDT_EFFECTIVE_DPI, &dpi, &vertical);
    const int w = MulDiv(128, dpi, 96), h = MulDiv(34, dpi, 96);
    const int gap = MulDiv(12, dpi, 96);
    WNDCLASSW wc{};
    wc.hInstance = instance;
    wc.lpfnWndProc = recordingBadgeProc;
    wc.lpszClassName = L"CrossSwitchRecordingBadge";
    RegisterClassW(&wc);
    recordingBadge = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE |
                                      WS_EX_TRANSPARENT, wc.lpszClassName, L"CrossSwitch · Kayıt",
                                      WS_POPUP, info.rcWork.right - w - gap, info.rcWork.top + gap,
                                      w, h, nullptr, nullptr, instance, nullptr);
    if (!recordingBadge) return;
    const int radius = MulDiv(24, dpi, 96);
    HRGN shape = CreateRoundRectRgn(0, 0, w + 1, h + 1, radius, radius);
    if (shape && !SetWindowRgn(recordingBadge, shape, FALSE)) DeleteObject(shape);
    SetWindowDisplayAffinity(recordingBadge, WDA_EXCLUDEFROMCAPTURE);
    ShowWindow(recordingBadge, SW_SHOWNOACTIVATE);
    updateRecordingBadge();
    SetTimer(window, recordingTimer, 1000, nullptr);
}

void hideRecordingBadge() {
    KillTimer(window, recordingTimer);
    if (recordingBadge) DestroyWindow(recordingBadge);
    recordingBadge = nullptr;
    badgeBegan = 0;
}

HRESULT writeRecordingSample(IMFSinkWriter* writer, DWORD stream, const void* pixels,
                        DWORD byteCount, LONGLONG timestamp, LONGLONG duration,
                        UINT rowBytes = 0, UINT pitch = 0, IMFVideoSampleAllocatorEx* pool = nullptr) {
    ComPtr<IMFMediaBuffer> buffer;
    ComPtr<IMFSample> sample;
    HRESULT hr;
    if (pool && SUCCEEDED(pool->AllocateSample(&sample))) {
        if (FAILED(hr = sample->GetBufferByIndex(0, &buffer))) return hr;
    } else {
        if (FAILED(hr = MFCreateMemoryBuffer(byteCount, &buffer)) ||
            FAILED(hr = MFCreateSample(&sample)) ||
            FAILED(hr = sample->AddBuffer(buffer.Get())))
            return hr;
    }
    auto copyPixels = [&](BYTE* target, UINT targetPitch) {
        if (rowBytes && (pitch != rowBytes || targetPitch != rowBytes)) {
            const auto* input = static_cast<const BYTE*>(pixels);
            for (UINT row = 0; row < byteCount / rowBytes; ++row)
                memcpy(target + size_t(row) * targetPitch, input + size_t(row) * pitch, rowBytes);
        } else {
            memcpy(target, pixels, byteCount);
        }
    };
    bool copied = false;
    ComPtr<IMF2DBuffer2> rows;
    if (pool && rowBytes && SUCCEEDED(buffer.As(&rows))) {
        BYTE* first = nullptr;
        BYTE* base = nullptr;
        LONG stride = 0;
        DWORD length = 0;
        if (SUCCEEDED(rows->Lock2DSize(MF2DBuffer_LockFlags_Write, &first, &stride, &base, &length))) {
            // The pooled NV12 surface must expose both planes in consecutive rows.
            if (first == base && stride >= LONG(rowBytes) &&
                size_t(stride) * (byteCount / rowBytes) == length) {
                copyPixels(first, UINT(stride));
                copied = true;
            }
            if (FAILED(hr = rows->Unlock2D())) return hr;
        }
    }
    if (!copied) {
        BYTE* bytes = nullptr;
        DWORD capacity = 0;
        if (FAILED(hr = buffer->Lock(&bytes, &capacity, nullptr))) return hr;
        if (capacity >= byteCount) copyPixels(bytes, rowBytes);
        hr = buffer->Unlock();
        if (FAILED(hr)) return hr;
        if (capacity < byteCount) return E_FAIL;
    }
    if (FAILED(hr = buffer->SetCurrentLength(byteCount)) ||
        FAILED(hr = sample->SetSampleTime(timestamp)) ||
        FAILED(hr = sample->SetSampleDuration(duration)))
        return hr;
    return writer->WriteSample(stream, sample.Get());
}

#include "recording_audio.hpp"
#include "recording_job.hpp"

bool recordingPlayable(RecordingResult result) {
    return result == RecordingResult::saved || result == RecordingResult::systemInterrupted ||
           result == RecordingResult::microphoneInterrupted || result == RecordingResult::windowInterrupted;
}

HRESULT createVideoWriter(const wstring& path, UINT w, UINT h,
                          ComPtr<IMFSinkWriter>& writer, DWORD& stream, bool hasAudio, DWORD& audioStream,
                          int fps, bool hardware, bool nv12 = false,
                          IMFDXGIDeviceManager* deviceManager = nullptr) {
    ComPtr<IMFMediaType> output, input;
    ComPtr<IMFAttributes> writerOptions;
    HRESULT hr = MFCreateAttributes(&writerOptions, 2);
    if (FAILED(hr)) return hr;
    if (FAILED(hr = writerOptions->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, hardware)))
        return hr;
    if (deviceManager && FAILED(hr = writerOptions->SetUnknown(MF_SINK_WRITER_D3D_MANAGER, deviceManager)))
        return hr;
    hr = MFCreateSinkWriterFromURL(path.c_str(), nullptr, writerOptions.Get(), &writer);
    if (FAILED(hr)) return hr;
    auto configure = [=](IMFMediaType* type, const GUID& subtype) {
        HRESULT result;
        if (FAILED(result = type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video)) ||
            FAILED(result = type->SetGUID(MF_MT_SUBTYPE, subtype)) ||
            FAILED(result = type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive)) ||
            FAILED(result = MFSetAttributeSize(type, MF_MT_FRAME_SIZE, w, h)) ||
            FAILED(result = MFSetAttributeRatio(type, MF_MT_FRAME_RATE, fps, 1)))
            return result;
        return MFSetAttributeRatio(type, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    };
    if (FAILED(hr = MFCreateMediaType(&output)) ||
        FAILED(hr = configure(output.Get(), MFVideoFormat_H264)) ||
        FAILED(hr = output->SetUINT32(MF_MT_AVG_BITRATE, 5000000u * fps / 15)))
        return hr;
    if (nv12 &&
        (FAILED(hr = output->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709)) ||
         FAILED(hr = output->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235))))
        return hr;
    if (FAILED(hr = writer->AddStream(output.Get(), &stream)) ||
        FAILED(hr = MFCreateMediaType(&input)) ||
        FAILED(hr = configure(input.Get(), nv12 ? MFVideoFormat_NV12 : MFVideoFormat_RGB32)) ||
        FAILED(hr = input->SetUINT32(MF_MT_DEFAULT_STRIDE, nv12 ? w : w * 4)))
        return hr;
    if (nv12 &&
        (FAILED(hr = input->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709)) ||
         FAILED(hr = input->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235))))
        return hr;
    // Limit encoder parallelism without changing the requested quality settings.
    constexpr GUID workerCountProperty{STATIC_CODECAPI_AVEncNumWorkerThreads};
    ComPtr<IMFAttributes> encoding;
    if (!hardware && std::thread::hardware_concurrency() > 4 &&
        SUCCEEDED(MFCreateAttributes(&encoding, 1)) &&
        SUCCEEDED(encoding->SetUINT32(workerCountProperty, 4))) {
        hr = writer->SetInputMediaType(stream, input.Get(), encoding.Get());
    } else {
        hr = E_FAIL;
    }
    if (FAILED(hr) && FAILED(hr = writer->SetInputMediaType(stream, input.Get(), nullptr)))
        return hr;
    if (hasAudio && FAILED(hr = addRecordingAudio(writer.Get(), audioStream))) return hr;
    return writer->BeginWriting();
}

bool usesHardwareEncoder(IMFSinkWriter* writer, DWORD stream) {
    ComPtr<IMFSinkWriterEx> chain;
    if (FAILED(writer->QueryInterface(IID_PPV_ARGS(chain.GetAddressOf())))) return false;
    for (DWORD index = 0;; ++index) {
        GUID category{};
        ComPtr<IMFTransform> transform;
        if (FAILED(chain->GetTransformForStream(stream, index, &category, &transform)))
            return false;
        if (category == MFT_CATEGORY_VIDEO_ENCODER) {
            ComPtr<IMFAttributes> attributes;
            UINT32 length = 0;
            return SUCCEEDED(transform->GetAttributes(&attributes)) &&
                   SUCCEEDED(attributes->GetStringLength(MFT_ENUM_HARDWARE_URL_Attribute, &length)) &&
                   length != 0;
        }
    }
}

RecordingResult captureVideo(const wstring& path, RecordingChannel& channel, HANDLE parent) {
    const RECT source = channel.source;
    const int fps = channel.fps;
    const bool gpuEnabled = channel.gpu != FALSE;
    const RecordingAudioOptions options{channel.systemAudio != FALSE, channel.microphone != FALSE};
    const int sourceW = source.right - source.left, sourceH = source.bottom - source.top;
    if (sourceW < 2 || sourceH < 2) return RecordingResult::failed;
    const double scale = std::min({1.0, 1920.0 / sourceW, 1080.0 / sourceH});
    const UINT w = std::max(2, int(sourceW * scale) & ~1), h = std::max(2, int(sourceH * scale) & ~1);
    const bool needsScaling = int(w) != sourceW || int(h) != sourceH;
    ComPtr<IMFSinkWriter> writer;
    RecordingAudio audio;
    auto result = audio.open(options);
    if (result != RecordingResult::saved) return result;
    DesktopGpuCapture gpu;
    bool duplicate = !channel.target && gpuEnabled && !needsScaling && gpu.open(source);
    if (!duplicate) gpu = {};
    bool nv12 = duplicate && gpu.enableNv12(fps);
    if (duplicate && !nv12 && !gpu.enableRgb()) {
        duplicate = false;
        gpu = {};
    }
    DWORD stream = 0, audioStream = 0;
    auto resetWriter = [&] {
        if (writer) {
            writer.Reset();
            DeleteFileW(path.c_str());
        }
    };
    auto openHardwareWriter = [&](IMFDXGIDeviceManager* manager) {
        resetWriter();
        return SUCCEEDED(createVideoWriter(path, w, h, writer, stream, options.enabled(),
                                            audioStream, fps, true, nv12, manager)) &&
               usesHardwareEncoder(writer.Get(), stream);
    };
    auto deviceManager = nv12 ? gpu.writerDeviceManager() : ComPtr<IMFDXGIDeviceManager>{};
    bool sharedDevice = deviceManager && openHardwareWriter(deviceManager.Get());
    if (!sharedDevice) deviceManager.Reset();
    bool hardware = sharedDevice || (gpuEnabled && openHardwareWriter(nullptr));
    auto openSoftwareWriter = [&] {
        resetWriter();
        sharedDevice = false;
        hardware = false;
        return SUCCEEDED(createVideoWriter(path, w, h, writer, stream, options.enabled(),
                                            audioStream, fps, false, nv12));
    };
    if (!hardware && !openSoftwareWriter()) {
        if (!nv12) return RecordingResult::failed;
        nv12 = false;
        gpu = {};
        duplicate = !channel.target && gpuEnabled && !needsScaling && gpu.open(source) && gpu.enableRgb();
        if (!duplicate) gpu = {};
        if (!openSoftwareWriter()) return RecordingResult::failed;
    }

    ComPtr<IMFVideoSampleAllocatorEx> videoPool;
    if (nv12) {
        ComPtr<IMFMediaType> type;
        if (FAILED(MFCreateVideoSampleAllocatorEx(IID_PPV_ARGS(videoPool.GetAddressOf()))) ||
            FAILED(MFCreateMediaType(&type)) ||
            FAILED(type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video)) ||
            FAILED(type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12)) ||
            FAILED(MFSetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, w, h)) ||
            FAILED(videoPool->InitializeSampleAllocatorEx(2, 6, nullptr, type.Get())))
            videoPool.Reset();
    }

    DesktopGdiCapture gdi, windowFrame;
    std::vector<BYTE> converted;
    const UINT rowBytes = nv12 ? w : w * 4;
    const DWORD frameBytes = nv12 ? w * h * 3 / 2 : w * h * 4;
    bool ok = duplicate || gdi.open(w, h, needsScaling);
    if (ok && channel.target && needsScaling)
        ok = sourceW <= 8192 && sourceH <= 8192 && windowFrame.open(sourceW, sourceH, false);
    RecordingPacer pacer;
    const auto period = std::chrono::nanoseconds(1000000000LL / fps);
    auto deadline = std::chrono::steady_clock::now();
    result = audio.start();
    ok = ok && result == RecordingResult::saved;
    constexpr LONGLONG videoTicks = 10000000;
    LONGLONG frameNumber = 0, previous = -1;
    LONGLONG lastFrameEnd = 0;
    constexpr UINT renderFullWindow = 0x2;
    while (ok && result == RecordingResult::saved && !readRecordingFlag(channel.stop) &&
           WaitForSingleObject(parent, 0) == WAIT_TIMEOUT) {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (duplicate && !gpu.map(mapped)) {
            duplicate = false;
            gpu = {};
            if (previous >= 0)
                InterlockedExchange(&channel.backend, (hardware ? 2 : 0) | (nv12 ? 4 : 0) | (sharedDevice ? 8 : 0));
            ok = gdi.open(w, h, needsScaling);
        }
        if (channel.target) {
            RECT current{};
            DWORD pid = 0;
            GetWindowThreadProcessId(channel.target, &pid);
            if (!pid || pid != channel.targetProcess || !IsWindowVisible(channel.target) ||
                IsIconic(channel.target) || !GetWindowRect(channel.target, &current) ||
                current.right - current.left != sourceW || current.bottom - current.top != sourceH ||
                !PrintWindow(channel.target, needsScaling ? windowFrame.dc : gdi.dc, renderFullWindow)) {
                result = previous < 0 ? RecordingResult::windowUnavailable : RecordingResult::windowInterrupted;
                break;
            }
            if (needsScaling)
                ok = StretchBlt(gdi.dc, 0, 0, int(w), int(h), windowFrame.dc, 0, 0,
                                sourceW, sourceH, SRCCOPY) != FALSE;
            GdiFlush();
        } else if (!duplicate && ok) {
            ok = gdi.capture(source, int(w), int(h), needsScaling);
        }
        const auto elapsed = audioClock() - audio.epoch;
        if (ok) {
            const void* pixels = duplicate ? mapped.pData : gdi.bits;
            if (!duplicate && nv12) {
                converted.resize(frameBytes);
                convertRecordingNv12(static_cast<const BYTE*>(gdi.bits), converted.data(), w, h);
                pixels = converted.data();
            }
            const UINT pitch = duplicate ? mapped.RowPitch : rowBytes;
            // Keep the nominal frame cadence and audio clock aligned after short stalls.
            const LONGLONG wallFrame = (elapsed * fps + videoTicks / 2) / videoTicks;
            if (wallFrame - frameNumber > fps) frameNumber = wallFrame - fps;
            const LONGLONG lastDue = std::max(frameNumber, wallFrame);
            while (ok && frameNumber <= lastDue) {
                const LONGLONG timestamp = frameNumber * videoTicks / fps;
                const LONGLONG frameEnd = (frameNumber + 1) * videoTicks / fps;
                auto submit = [&] {
                    return writeRecordingSample(writer.Get(), stream, pixels, frameBytes,
                                                timestamp, frameEnd - timestamp, rowBytes, pitch, videoPool.Get());
                };
                const bool canRetryEncoder = hardware;
                HRESULT written = submit();
                if (FAILED(written) && previous < 0 && sharedDevice) {
                    sharedDevice = false;
                    hardware = openHardwareWriter(nullptr);
                    deviceManager.Reset();
                    if (hardware) written = submit();
                }
                if (FAILED(written) && previous < 0 && canRetryEncoder && openSoftwareWriter())
                    written = submit();
                ok = SUCCEEDED(written);
                if (ok && previous < 0)
                    InterlockedExchange(&channel.backend, (duplicate ? 1 : 0) |
                                                           (hardware ? 2 : 0) | (nv12 ? 4 : 0) | (sharedDevice ? 8 : 0));
                if (ok) {
                    previous = timestamp;
                    lastFrameEnd = frameEnd;
                    ++frameNumber;
                }
            }
        }
        if (duplicate) gpu.unmap();
        if (ok && options.enabled()) {
            result = audio.collect();
            if (result == RecordingResult::saved)
                ok = SUCCEEDED(audio.writeBuffered(writer.Get(), audioStream, elapsed - 2000000));
        }
        deadline += period;
        const auto now = std::chrono::steady_clock::now();
        if (deadline + period < now) deadline = now;
        pacer.wait(deadline);
    }
    if (ok && previous >= 0 && options.enabled()) {
        if (result == RecordingResult::saved)
            result = audio.collect();
        // Keep any packets already collected and fill only missing samples up to the last frame.
        ok = SUCCEEDED(audio.writeBuffered(writer.Get(), audioStream, lastFrameEnd));
    }
    const HRESULT finalized = writer->Finalize();
    if (ok && previous < 0 && readRecordingFlag(channel.stop))
        return RecordingResult::cancelled;
    if (!recordingPlayable(result)) return result;
    return ok && previous >= 0 && SUCCEEDED(finalized) ? result : RecordingResult::failed;
}

void recordVideo(RecordingChannel& channel, HANDLE parent) {
    const wstring path = channel.path;
    auto temporary = path + L".part.mp4";
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    auto result = RecordingResult::failed;
    if (SUCCEEDED(com)) {
        if (SUCCEEDED(MFStartup(MF_VERSION))) {
            result = captureVideo(temporary, channel, parent);
            MFShutdown();
        }
        CoUninitialize();
    }
    if (recordingPlayable(result)) {
        if (!MoveFileW(temporary.c_str(), path.c_str()))
            InterlockedExchange(&channel.retained, 1);
    } else {
        DeleteFileW(temporary.c_str());
    }
    InterlockedExchange(&channel.result, LONG(result));
}

int runRecordingWorker(const wchar_t* args) {
    if (*args < L'0' || *args > L'9') return 1;
    wchar_t* tail = nullptr;
    const auto mapValue = wcstoull(args, &tail, 10);
    if (!mapValue || *tail != L' ' || tail[1] < L'0' || tail[1] > L'9') return 1;
    const auto parentValue = wcstoull(tail + 1, &tail, 10);
    if (!parentValue || *tail) return 1;
    const HANDLE mapping = reinterpret_cast<HANDLE>(uintptr_t(mapValue));
    const HANDLE parent = reinterpret_cast<HANDLE>(uintptr_t(parentValue));
    auto* channel = static_cast<RecordingChannel*>(
        MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(RecordingChannel)));
    if (!channel) return 2;
    const bool valid = wmemchr(channel->path, L'\0', recordingPathCapacity) &&
                       channel->path[0] && (channel->fps == 15 || channel->fps == 30 || channel->fps == 60);
    if (valid) recordVideo(*channel, parent);
    UnmapViewOfFile(channel);
    CloseHandle(mapping);
    CloseHandle(parent);
    return valid ? 0 : 3;
}

void recordingStatus(const wchar_t* tip, const wchar_t* notification = nullptr) {
    NOTIFYICONDATAW update = tray;
    update.uFlags = NIF_TIP;
    wcscpy_s(update.szTip, tip);
    if (notification) {
        update.uFlags |= NIF_INFO;
        wcscpy_s(update.szInfoTitle, L"CrossSwitch");
        wcscpy_s(update.szInfo, notification);
        update.dwInfoFlags = NIIF_INFO;
    }
    Shell_NotifyIconW(NIM_MODIFY, &update);
    wcscpy_s(tray.szTip, tip);
}

void startSelectedRecording(RECT source, HWND target) {
    if (recordingJob.active() || source.right - source.left < 2 || source.bottom - source.top < 2) return;
    badgeDisplay = MonitorFromRect(&source, MONITOR_DEFAULTTONEAREST);
    wstring id = uniqueId();
    if (folder.empty() || id.size() < 37) {
        error(L"Ekran kaydı başlatılamadı. Kayıt klasörünü kontrol edin.");
        return;
    }
    SYSTEMTIME time;
    GetLocalTime(&time);
    wchar_t stamp[48];
    swprintf_s(stamp, L"%04d-%02d-%02d_%02d-%02d-%02d", time.wYear, time.wMonth,
               time.wDay, time.wHour, time.wMinute, time.wSecond);
    const wstring path = folder + L"\\CrossSwitch-" + stamp + L"-" + id.substr(1, 36) + L".mp4";
    if (recordingJob.start(source, target, path))
        recordingStatus(L"CrossSwitch · Kayıt başlatılıyor");
    else
        error(L"Ekran kaydı başlatılamadı.");
}

void toggleRecording() {
    if (recordingJob.active()) {
        recordingJob.stop();
        hideRecordingBadge();
        recordingStatus(L"CrossSwitch · Kayıt tamamlanıyor");
        return;
    }
    if (recordSource != RecordSource::monitor) {
        beginSelection(recordScreen);
        return;
    }
    RECT source{};
    if (recordingMonitor.empty()) {
        source.left = GetSystemMetrics(SM_XVIRTUALSCREEN);
        source.top = GetSystemMetrics(SM_YVIRTUALSCREEN);
        source.right = source.left + GetSystemMetrics(SM_CXVIRTUALSCREEN);
        source.bottom = source.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
    } else {
        const auto displays = availableRecordingMonitors();
        auto selected = std::find_if(displays.begin(), displays.end(), [](const RecordingMonitor& item) {
            return item.id == recordingMonitor;
        });
        if (selected == displays.end()) {
            error(L"Seçilen monitör bağlı değil. Ayarlardan bir kayıt monitörü seçin.");
            return;
        }
        source = selected->bounds;
    }
    startSelectedRecording(source);
}
