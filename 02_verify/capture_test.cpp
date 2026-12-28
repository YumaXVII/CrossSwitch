#include "../src/capture_pixels.hpp"
#include <array>

int main() {
    constexpr unsigned width = 128, height = 96;
    constexpr size_t outputPitch = 640, sourcePitch = 768;
    std::array<unsigned char, sourcePitch * height> source{};
    std::array<unsigned char, outputPitch * height> output{};
    output.fill(77);
    // An opaque black frame with nonzero row padding must not replace a good frame.
    for (unsigned y = 0; y < height; ++y) {
        for (unsigned x = 0; x < width; ++x) source[y * sourcePitch + x * 4 + 3] = 255;
        source[y * sourcePitch + width * 4] = 255;
    }
    if (capture_pixels::copyVisibleBgra(output.data(), outputPitch, source.data(), sourcePitch, width, height))
        return 1;
    for (const auto value : output) if (value != 77) return 2;

    // Dark imagery with visible tooltip text must pass, with rows and padding intact.
    for (unsigned x = 16; x < 56; ++x) source[12 * sourcePitch + x * 4] = 45;
    source[95 * sourcePitch] = 15;
    if (!capture_pixels::copyVisibleBgra(output.data(), outputPitch, source.data(), sourcePitch, width, height))
        return 3;
    if (output[12 * outputPitch + 16 * 4] != 45 || output[95 * outputPitch] != 15 ||
        output[12 * outputPitch + width * 4] != 77 || output[3] != 255 || output[0] != 0)
        return 4;
    if (capture_pixels::copyVisibleBgra(output.data(), width * 4 - 1, source.data(), sourcePitch, width, height))
        return 5;

    // Copy a cropped image to a bottom-up DIB without inheriting alpha or row padding.
    const std::array<unsigned char, 24> frame{
        99, 99, 99, 99, 10, 20, 30, 0, 40, 50, 60, 1,
        99, 99, 99, 99, 0, 0, 0, 0, 70, 80, 90, 2
    };
    std::array<unsigned char, 16> clipboard{};
    capture_pixels::copyClipboardBgra(clipboard.data(), frame.data() + 4, 12, 2, 2);
    const std::array<unsigned char, 16> expected{
        0, 0, 0, 255, 70, 80, 90, 255, 10, 20, 30, 255, 40, 50, 60, 255
    };
    if (clipboard != expected) return 6;
}
