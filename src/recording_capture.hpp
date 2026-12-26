#pragma once

struct DesktopGpuCapture {
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGIOutputDuplication> duplication;
    ComPtr<ID3D11Texture2D> staging, nextStaging;
    ID3D11Texture2D* mappedTexture = nullptr;
    ComPtr<ID3D11VideoContext> video;
    ComPtr<ID3D11VideoProcessor> processor;
    ComPtr<ID3D11Texture2D> rgb, nv12;
    ComPtr<ID3D11VideoProcessorInputView> inputView;
    ComPtr<ID3D11VideoProcessorOutputView> outputView;
    UINT width = 0, height = 0;
    bool hasFrame = false;

    bool open(RECT source) {
        ComPtr<IDXGIFactory1> factory;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf())))) return false;
        for (UINT adapterIndex = 0;; ++adapterIndex) {
            ComPtr<IDXGIAdapter1> adapter;
            if (FAILED(factory->EnumAdapters1(adapterIndex, &adapter))) return false;
            for (UINT index = 0;; ++index) {
                ComPtr<IDXGIOutput> output;
                if (FAILED(adapter->EnumOutputs(index, &output))) break;
                DXGI_OUTPUT_DESC desc{};
                if (FAILED(output->GetDesc(&desc)) || !desc.AttachedToDesktop ||
                    desc.Rotation != DXGI_MODE_ROTATION_IDENTITY ||
                    !EqualRect(&desc.DesktopCoordinates, &source))
                    continue;
                ComPtr<IDXGIOutput1> output1;
                ComPtr<ID3D11Device> device;
                if (FAILED(output.As(&output1)) ||
                    FAILED(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr,
                                             D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                             D3D11_SDK_VERSION, &device, nullptr, &context)) ||
                    FAILED(output1->DuplicateOutput(device.Get(), &duplication)))
                    return false;
                width = source.right - source.left;
                height = source.bottom - source.top;
                return true;
            }
        }
    }

    D3D11_TEXTURE2D_DESC textureDescription() const {
        D3D11_TEXTURE2D_DESC texture{};
        texture.Width = width;
        texture.Height = height;
        texture.MipLevels = texture.ArraySize = 1;
        texture.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        texture.SampleDesc.Count = 1;
        return texture;
    }

    ComPtr<IMFDXGIDeviceManager> writerDeviceManager() {
        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11Multithread> multithread;
        ComPtr<IMFDXGIDeviceManager> manager;
        UINT token = 0;
        context->GetDevice(&device);
        if (FAILED(context.As(&multithread)) ||
            FAILED(MFCreateDXGIDeviceManager(&token, &manager)))
            return {};
        multithread->SetMultithreadProtected(TRUE);
        if (FAILED(manager->ResetDevice(device.Get(), token))) return {};
        return manager;
    }

    bool enableRgb() {
        ComPtr<ID3D11Device> device;
        context->GetDevice(&device);
        auto texture = textureDescription();
        texture.Usage = D3D11_USAGE_STAGING;
        texture.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        return SUCCEEDED(device->CreateTexture2D(&texture, nullptr, &staging));
    }

    bool enableNv12(int fps) {
        ComPtr<ID3D11Device> device;
        context->GetDevice(&device);
        ComPtr<ID3D11VideoDevice> videoDevice;
        ComPtr<ID3D11VideoContext> videoContext;
        ComPtr<ID3D11VideoProcessorEnumerator> modes;
        if (FAILED(device.As(&videoDevice)) || FAILED(context.As(&videoContext)))
            return false;

        D3D11_VIDEO_PROCESSOR_CONTENT_DESC content{};
        content.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
        content.InputFrameRate = content.OutputFrameRate = {UINT(fps), 1};
        content.InputWidth = content.OutputWidth = width;
        content.InputHeight = content.OutputHeight = height;
        content.Usage = D3D11_VIDEO_USAGE_PLAYBACK_NORMAL;
        UINT inputSupport = 0, outputSupport = 0;
        if (FAILED(videoDevice->CreateVideoProcessorEnumerator(&content, &modes)) ||
            FAILED(modes->CheckVideoProcessorFormat(DXGI_FORMAT_B8G8R8A8_UNORM, &inputSupport)) ||
            FAILED(modes->CheckVideoProcessorFormat(DXGI_FORMAT_NV12, &outputSupport)) ||
            !(inputSupport & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_INPUT) ||
            !(outputSupport & D3D11_VIDEO_PROCESSOR_FORMAT_SUPPORT_OUTPUT))
            return false;

        auto texture = textureDescription();
        texture.Usage = D3D11_USAGE_DEFAULT;
        texture.BindFlags = D3D11_BIND_RENDER_TARGET;
        ComPtr<ID3D11Texture2D> rgbTexture, outputTexture, nv12Staging, nv12Next;
        if (FAILED(device->CreateTexture2D(&texture, nullptr, &rgbTexture))) return false;
        texture.Format = DXGI_FORMAT_NV12;
        if (FAILED(device->CreateTexture2D(&texture, nullptr, &outputTexture))) return false;
        texture.Usage = D3D11_USAGE_STAGING;
        texture.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        texture.BindFlags = 0;
        if (FAILED(device->CreateTexture2D(&texture, nullptr, &nv12Staging)) ||
            FAILED(device->CreateTexture2D(&texture, nullptr, &nv12Next)))
            return false;

        D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC inputDesc{};
        inputDesc.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D;
        D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC outputDesc{};
        outputDesc.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D;
        ComPtr<ID3D11VideoProcessor> converter;
        ComPtr<ID3D11VideoProcessorInputView> sourceView;
        ComPtr<ID3D11VideoProcessorOutputView> targetView;
        if (FAILED(videoDevice->CreateVideoProcessor(modes.Get(), 0, &converter)) ||
            FAILED(videoDevice->CreateVideoProcessorInputView(rgbTexture.Get(), modes.Get(), &inputDesc,
                                                              &sourceView)) ||
            FAILED(videoDevice->CreateVideoProcessorOutputView(outputTexture.Get(), modes.Get(), &outputDesc,
                                                               &targetView)))
            return false;

        D3D11_VIDEO_PROCESSOR_COLOR_SPACE inputColor{}, outputColor{};
        inputColor.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_0_255;
        outputColor.Nominal_Range = D3D11_VIDEO_PROCESSOR_NOMINAL_RANGE_16_235;
        outputColor.YCbCr_Matrix = 1; // BT.709
        videoContext->VideoProcessorSetStreamColorSpace(converter.Get(), 0, &inputColor);
        videoContext->VideoProcessorSetOutputColorSpace(converter.Get(), &outputColor);
        videoContext->VideoProcessorSetStreamAutoProcessingMode(converter.Get(), 0, FALSE);
        const RECT bounds{0, 0, LONG(width), LONG(height)};
        videoContext->VideoProcessorSetStreamSourceRect(converter.Get(), 0, TRUE, &bounds);
        videoContext->VideoProcessorSetStreamDestRect(converter.Get(), 0, TRUE, &bounds);
        videoContext->VideoProcessorSetOutputTargetRect(converter.Get(), TRUE, &bounds);

        video = std::move(videoContext);
        processor = std::move(converter);
        rgb = std::move(rgbTexture);
        nv12 = std::move(outputTexture);
        inputView = std::move(sourceView);
        outputView = std::move(targetView);
        staging = std::move(nv12Staging);
        nextStaging = std::move(nv12Next);
        return true;
    }

    HRESULT copyFrame(ID3D11Texture2D* desktop, ID3D11Texture2D* target) {
        if (!processor) {
            context->CopyResource(target, desktop);
            return S_OK;
        }
        context->CopyResource(rgb.Get(), desktop);
        D3D11_VIDEO_PROCESSOR_STREAM stream{};
        stream.Enable = TRUE;
        stream.pInputSurface = inputView.Get();
        HRESULT hr = video->VideoProcessorBlt(processor.Get(), outputView.Get(), 0, 1, &stream);
        if (SUCCEEDED(hr)) context->CopyResource(target, nv12.Get());
        return hr;
    }

    bool map(D3D11_MAPPED_SUBRESOURCE& mapped, UINT firstFrameTimeout = 160) {
        ID3D11Texture2D* readable = staging.Get();
        DXGI_OUTDUPL_FRAME_INFO info{};
        ComPtr<IDXGIResource> resource;
        HRESULT hr = duplication->AcquireNextFrame(hasFrame ? 0 : firstFrameTimeout, &info, &resource);
        if (SUCCEEDED(hr)) {
            ComPtr<ID3D11Texture2D> desktop;
            hr = resource.As(&desktop);
            if (SUCCEEDED(hr)) {
                D3D11_TEXTURE2D_DESC format{};
                desktop->GetDesc(&format);
                if (format.Width != width || format.Height != height ||
                    format.Format != DXGI_FORMAT_B8G8R8A8_UNORM) {
                    hr = E_FAIL;
                } else {
                    // Read the preceding copy while the GPU prepares the next frame.
                    const bool overlap = hasFrame && nextStaging;
                    auto* target = overlap ? nextStaging.Get() : staging.Get();
                    hr = copyFrame(desktop.Get(), target);
                    if (SUCCEEDED(hr) && overlap) staging.Swap(nextStaging);
                    hasFrame = SUCCEEDED(hr);
                }
            }
            const HRESULT released = duplication->ReleaseFrame();
            if (FAILED(released) || FAILED(hr)) return false;
        } else if (hr != DXGI_ERROR_WAIT_TIMEOUT || !hasFrame) {
            return false;
        }
        if (FAILED(context->Map(readable, 0, D3D11_MAP_READ, 0, &mapped))) return false;
        mappedTexture = readable;
        return true;
    }

    void unmap() { context->Unmap(mappedTexture, 0); }
};

struct DesktopGdiCapture {
    HDC screen = nullptr, dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ original = nullptr;
    void* bits = nullptr;

    bool open(UINT w, UINT h, bool scale) {
        screen = GetDC(nullptr);
        dc = screen ? CreateCompatibleDC(screen) : nullptr;
        if (!dc) return false;
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = LONG(w);
        info.bmiHeader.biHeight = -LONG(h);
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        original = bitmap ? SelectObject(dc, bitmap) : nullptr;
        if (!original || original == HGDI_ERROR) return false;
        if (scale) {
            SetStretchBltMode(dc, HALFTONE);
            SetBrushOrgEx(dc, 0, 0, nullptr);
        }
        return true;
    }

    bool capture(RECT source, int w, int h, bool scale) const {
        const BOOL copied = scale ?
            StretchBlt(dc, 0, 0, w, h, screen, source.left, source.top,
                       source.right - source.left, source.bottom - source.top, SRCCOPY | CAPTUREBLT) :
            BitBlt(dc, 0, 0, w, h, screen, source.left, source.top, SRCCOPY | CAPTUREBLT);
        GdiFlush();
        return copied != FALSE;
    }

    ~DesktopGdiCapture() {
        if (original && original != HGDI_ERROR) SelectObject(dc, original);
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
        if (screen) ReleaseDC(nullptr, screen);
    }
};

void convertRecordingNv12(const BYTE* bgra, BYTE* nv12, UINT w, UINT h) {
    BYTE* chroma = nv12 + w * h;
    for (UINT y = 0; y < h; y += 2) {
        for (UINT x = 0; x < w; x += 2) {
            int r = 0, g = 0, b = 0;
            for (UINT dy = 0; dy != 2; ++dy) {
                const UINT offset = (y + dy) * w + x;
                const BYTE* pixel = bgra + offset * 4;
                for (UINT dx = 0; dx != 2; ++dx, pixel += 4) {
                    nv12[offset + dx] = BYTE(16 + ((47 * pixel[2] + 157 * pixel[1] +
                                                   16 * pixel[0] + 128) >> 8));
                    r += pixel[2];
                    g += pixel[1];
                    b += pixel[0];
                }
            }
            *chroma++ = BYTE(128 + ((-26 * r - 87 * g + 112 * b + 512) >> 10));
            *chroma++ = BYTE(128 + ((112 * r - 102 * g - 10 * b + 512) >> 10));
        }
    }
}
struct RecordingPacer {
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr,
                                         CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    ~RecordingPacer() { if (timer) CloseHandle(timer); }

    void wait(std::chrono::steady_clock::time_point deadline) const {
        auto remaining = deadline - std::chrono::steady_clock::now();
        LONGLONG ticks = std::chrono::duration_cast<std::chrono::nanoseconds>(remaining).count() / 100;
        if (ticks <= 0) return;
        LARGE_INTEGER due{};
        due.QuadPart = -ticks;
        if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE))
            WaitForSingleObject(timer, INFINITE);
        else
            std::this_thread::sleep_until(deadline);
    }
};
