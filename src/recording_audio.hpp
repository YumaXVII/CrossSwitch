#pragma once

struct RecordingAudioOptions {
    bool system = false, microphone = false;
    bool enabled() const { return system || microphone; }
};

constexpr UINT recordingAudioRate = 48000;
constexpr UINT recordingChannels = 2;
constexpr UINT recordingAudioBlock = recordingChannels * sizeof(int16_t);
constexpr LONGLONG audioTicksPerSecond = 10000000;

LONGLONG audioClock() {
    LARGE_INTEGER ticks{}, frequency{};
    QueryPerformanceCounter(&ticks);
    QueryPerformanceFrequency(&frequency);
    return ticks.QuadPart / frequency.QuadPart * audioTicksPerSecond +
           ticks.QuadPart % frequency.QuadPart * audioTicksPerSecond / frequency.QuadPart;
}

struct AudioPacket {
    LONGLONG firstFrame;
    std::vector<int16_t> samples;
    LONGLONG endFrame() const {
        return firstFrame + LONGLONG(samples.size() / recordingChannels);
    }
};

struct AudioEndpoint {
    ComPtr<IAudioClient> client;
    ComPtr<IAudioCaptureClient> capture;
    std::deque<AudioPacket> packets;

    HRESULT open(IMMDeviceEnumerator* devices, EDataFlow flow) {
        const bool loopback = flow == eRender;
        ComPtr<IMMDevice> endpoint;
        HRESULT hr = devices->GetDefaultAudioEndpoint(flow, eMultimedia, &endpoint);
        if (FAILED(hr)) return hr;
        if (FAILED(hr = endpoint->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                            reinterpret_cast<void**>(client.GetAddressOf()))))
            return hr;
        WAVEFORMATEX format{};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = recordingChannels;
        format.nSamplesPerSec = recordingAudioRate;
        format.wBitsPerSample = 16;
        format.nBlockAlign = recordingAudioBlock;
        format.nAvgBytesPerSec = recordingAudioRate * recordingAudioBlock;
        DWORD flags = AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
        if (loopback) flags |= AUDCLNT_STREAMFLAGS_LOOPBACK;
        if (FAILED(hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 10000000, 0,
                                           &format, nullptr)))
            return hr;
        return client->GetService(__uuidof(IAudioCaptureClient),
                                  reinterpret_cast<void**>(capture.GetAddressOf()));
    }

    HRESULT start() { return client ? client->Start() : S_OK; }
    ~AudioEndpoint() { if (client) client->Stop(); }

    HRESULT collect(LONGLONG epoch) {
        if (!capture) return S_OK;
        UINT32 frames = 0;
        HRESULT hr;
        while (SUCCEEDED(hr = capture->GetNextPacketSize(&frames)) && frames) {
            BYTE* bytes = nullptr;
            DWORD flags = 0;
            UINT64 timestamp = 0;
            if (FAILED(hr = capture->GetBuffer(&bytes, &frames, &flags, nullptr, &timestamp)))
                return hr;
            if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT) && bytes) {
                LONGLONG first = LONGLONG(timestamp);
                if (!timestamp || (flags & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR))
                    first = audioClock() - frames * audioTicksPerSecond / recordingAudioRate;
                LONGLONG frame = (first - epoch) * recordingAudioRate / audioTicksPerSecond;
                if (!packets.empty()) {
                    const auto previousEnd = packets.back().endFrame();
                    // Endpoint timestamps can round near a sample boundary.
                    if (std::abs(frame - previousEnd) <= 2) frame = previousEnd;
                }
                try {
                    AudioPacket packet{frame, std::vector<int16_t>(size_t(frames) * recordingChannels)};
                    memcpy(packet.samples.data(), bytes, packet.samples.size() * sizeof(int16_t));
                    packets.push_back(std::move(packet));
                } catch (...) {
                    capture->ReleaseBuffer(frames);
                    return E_OUTOFMEMORY;
                }
            }
            if (FAILED(hr = capture->ReleaseBuffer(frames))) return hr;
        }
        return hr;
    }

    void mix(LONGLONG first, LONGLONG end, int32_t* sum) {
        while (!packets.empty() && packets.front().endFrame() <= first) packets.pop_front();
        for (const auto& packet : packets) {
            if (packet.firstFrame >= end) break;
            const auto from = std::max(first, packet.firstFrame);
            const auto to = std::min(end, packet.endFrame());
            for (LONGLONG i = from; i < to; ++i)
                for (UINT channel = 0; channel < recordingChannels; ++channel)
                    sum[(i - first) * recordingChannels + channel] +=
                        packet.samples[(i - packet.firstFrame) * recordingChannels + channel];
        }
    }
};

enum class RecordingResult : WPARAM {
    failed, saved, systemUnavailable, microphoneUnavailable, systemInterrupted, microphoneInterrupted, windowInterrupted, windowUnavailable, cancelled
};

struct RecordingAudio {
    AudioEndpoint system, microphone;
    LONGLONG epoch = 0, writtenFrames = 0;

    RecordingResult open(RecordingAudioOptions options) {
        if (!options.enabled()) return RecordingResult::saved;
        ComPtr<IMMDeviceEnumerator> devices;
        HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                     IID_PPV_ARGS(devices.GetAddressOf()));
        if (options.system && (FAILED(hr) || FAILED(system.open(devices.Get(), eRender))))
            return RecordingResult::systemUnavailable;
        if (options.microphone && (FAILED(hr) || FAILED(microphone.open(devices.Get(), eCapture))))
            return RecordingResult::microphoneUnavailable;
        return RecordingResult::saved;
    }

    RecordingResult start() {
        epoch = audioClock();
        if (FAILED(system.start())) return RecordingResult::systemUnavailable;
        if (FAILED(microphone.start())) return RecordingResult::microphoneUnavailable;
        return RecordingResult::saved;
    }

    RecordingResult collect() {
        const HRESULT systemStatus = system.collect(epoch);
        const HRESULT microphoneStatus = microphone.collect(epoch);
        if (FAILED(systemStatus)) return RecordingResult::systemInterrupted;
        if (FAILED(microphoneStatus)) return RecordingResult::microphoneInterrupted;
        return RecordingResult::saved;
    }

    HRESULT writeBuffered(IMFSinkWriter* writer, DWORD stream, LONGLONG until) {
        const LONGLONG end = until * recordingAudioRate / audioTicksPerSecond;
        constexpr UINT chunk = 2048;
        while (writtenFrames < end) {
            const auto next = std::min(end, writtenFrames + chunk);
            const UINT count = UINT(next - writtenFrames) * recordingChannels;
            int32_t sum[chunk * recordingChannels]{};
            int16_t samples[chunk * recordingChannels];
            system.mix(writtenFrames, next, sum);
            microphone.mix(writtenFrames, next, sum);
            for (UINT i = 0; i < count; ++i)
                samples[i] = int16_t(std::clamp(sum[i], -32768, 32767));
            const auto timestamp = writtenFrames * audioTicksPerSecond / recordingAudioRate;
            const auto finish = next * audioTicksPerSecond / recordingAudioRate;
            HRESULT hr = writeRecordingSample(writer, stream, samples, count * sizeof(int16_t),
                                      timestamp, finish - timestamp);
            if (FAILED(hr)) return hr;
            writtenFrames = next;
        }
        return S_OK;
    }
};

HRESULT addRecordingAudio(IMFSinkWriter* writer, DWORD& stream) {
    ComPtr<IMFMediaType> output, input;
    auto configure = [](IMFMediaType* type, const GUID& subtype, UINT bitrate, UINT alignment) {
        HRESULT hr;
        if (FAILED(hr = type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio)) ||
            FAILED(hr = type->SetGUID(MF_MT_SUBTYPE, subtype)) ||
            FAILED(hr = type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, recordingChannels)) ||
            FAILED(hr = type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, recordingAudioRate)) ||
            FAILED(hr = type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16)) ||
            FAILED(hr = type->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, bitrate)))
            return hr;
        return type->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, alignment);
    };
    HRESULT hr;
    if (FAILED(hr = MFCreateMediaType(&output)) ||
        FAILED(hr = configure(output.Get(), MFAudioFormat_AAC, 24000, 1)) ||
        FAILED(hr = output->SetUINT32(MF_MT_AAC_PAYLOAD_TYPE, 0)) ||
        FAILED(hr = writer->AddStream(output.Get(), &stream)) ||
        FAILED(hr = MFCreateMediaType(&input)) ||
        FAILED(hr = configure(input.Get(), MFAudioFormat_PCM, recordingAudioRate * recordingAudioBlock,
                              recordingAudioBlock)))
        return hr;
    return writer->SetInputMediaType(stream, input.Get(), nullptr);
}
