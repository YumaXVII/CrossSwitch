#pragma once

#include <cstddef>
#include <cstring>

namespace capture_pixels {
inline void copyClipboardBgra(unsigned char* destination, const unsigned char* source,
                              size_t sourcePitch, size_t width, size_t height) {
    const size_t rowBytes = width * 4;
    for (size_t y = 0; y < height; ++y) {
        auto* row = destination + (height - y - 1) * rowBytes;
        std::memcpy(row, source + y * sourcePitch, rowBytes);
        for (size_t x = 0; x < width; ++x) row[x * 4 + 3] = 255;
    }
}

inline bool hasVisiblePixels(const void* pixels, size_t pitch, unsigned width, unsigned height) {
    if (!pixels || !width || !height || pitch < size_t(width) * 4) return false;
    const auto* data = static_cast<const unsigned char*>(pixels);
    const unsigned rowStep = height < 64 ? 1 : height / 64;
    unsigned visible = 0;
    const unsigned minimum = width < 64 || height < 64 ? 1 : 32;
    for (unsigned y = 0; y < height; y += rowStep) {
        const auto* row = data + size_t(y) * pitch;
        for (unsigned x = 0; x < width; ++x) {
            const auto* pixel = row + size_t(x) * 4;
            if ((pixel[0] > 8 || pixel[1] > 8 || pixel[2] > 8) && ++visible == minimum)
                return true;
        }
    }
    return false;
}

inline bool copyVisibleBgra(void* destination, size_t destinationPitch, const void* source,
                            size_t sourcePitch, unsigned width, unsigned height) {
    const size_t rowBytes = size_t(width) * 4;
    if (!destination || destinationPitch < rowBytes ||
        !hasVisiblePixels(source, sourcePitch, width, height))
        return false;
    auto* output = static_cast<unsigned char*>(destination);
    const auto* input = static_cast<const unsigned char*>(source);
    for (unsigned y = 0; y < height; ++y) {
        std::memcpy(output + size_t(y) * destinationPitch, input + size_t(y) * sourcePitch, rowBytes);
    }
    return true;
}
}
