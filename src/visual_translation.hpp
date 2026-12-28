#include "visual_background.hpp"

struct VisualTextLine {
    RECT bounds;
    std::vector<RECT> words;
    wstring source;
};

HWND visualTranslation;
std::vector<BYTE> visualCrop;
int visualWidth, visualHeight;
std::vector<VisualTextLine> visualLines;
std::vector<RECT> visualBands;
bool visualReady;

bool hideVisualTranslation() {
    if (!visualTranslation || !IsWindowVisible(visualTranslation)) return false;
    ShowWindow(visualTranslation, SW_HIDE);
    return true;
}

void restoreVisualTranslation() {
    if (visualTranslation && boxWanted && !selecting && visualReady)
        ShowWindow(visualTranslation, SW_SHOWNOACTIVATE);
}

void clearVisualTranslation() {
    hideVisualTranslation();
    visualLines.clear();
    visualBands.clear();
    visualReady = false;
    std::vector<BYTE>().swap(visualCrop);
    visualWidth = visualHeight = 0;
}

wstring readVisualLines(const wstring& payload) {
    for (size_t start = 0; start < payload.size();) {
        const auto end = payload.find(L"\r\n", start);
        const auto row = payload.substr(start, end == wstring::npos ? end : end - start);
        const auto tab = row.find(L'\t');
        if (tab != wstring::npos) {
            VisualTextLine line{};
            size_t offset = 0;
            while (offset < tab) {
                const auto separator = row.find_first_of(L";\t", offset);
                const auto coordinates = row.substr(offset, separator - offset);
                RECT word{};
                if (swscanf_s(coordinates.c_str(), L"%ld,%ld,%ld,%ld",
                    &word.left, &word.top, &word.right, &word.bottom) == 4 && !IsRectEmpty(&word)) {
                    UnionRect(&line.bounds, &line.bounds, &word);
                    line.words.push_back(word);
                }
                offset = separator + 1;
            }
            auto text = row.substr(tab + 1);
            if (!text.empty() && !line.words.empty()) {
                line.source = std::move(text);
                if (!visualLines.empty()) {
                    auto& previous = visualLines.back();
                    const LONG height = std::min(line.bounds.bottom - line.bounds.top,
                        previous.bounds.bottom - previous.bounds.top);
                    const LONG overlap = std::min(line.bounds.bottom, previous.bounds.bottom) -
                        std::max(line.bounds.top, previous.bounds.top);
                    const LONG gap = line.bounds.left - previous.bounds.right;
                    if (height > 0 && overlap * 3 >= height * 2 && gap >= -2 && gap <= height * 2) {
                        previous.source += L" " + line.source;
                        UnionRect(&previous.bounds, &previous.bounds, &line.bounds);
                        previous.words.insert(previous.words.end(), line.words.begin(), line.words.end());
                        start = end == wstring::npos ? payload.size() : end + 2;
                        continue;
                    }
                }
                visualLines.push_back(std::move(line));
            }
        }
        if (end == wstring::npos) break;
        start = end + 2;
    }
    wstring source;
    for (const auto& line : visualLines) {
        if (!source.empty()) source += L"\r\n";
        source += line.source;
    }
    return source;
}

void updateVisualSources(const wstring& source) {
    if (visualLines.empty()) return;
    std::vector<wstring> lines;
    for (size_t start = 0; start < source.size();) {
        const auto end = source.find_first_of(L"\r\n", start);
        auto line = source.substr(start, end == wstring::npos ? end : end - start);
        if (!poe::normalize(line).empty()) lines.push_back(std::move(line));
        if (end == wstring::npos) break;
        start = end + 1;
    }
    if (lines.size() != visualLines.size()) {
        clearVisualTranslation();
        return;
    }
    for (size_t index = 0; index < lines.size(); ++index)
        visualLines[index].source = std::move(lines[index]);
}

HFONT visualFont(int size) {
    return CreateFontW(-size, 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0,
                       ANTIALIASED_QUALITY, 0, L"Segoe UI");
}

BYTE visualInkColor(const VisualBackground& background, RECT bounds) {
    unsigned luminance = 0, count = 0;
    for (const int y : {std::max(0L, bounds.top - 1), std::min(LONG(visualHeight - 1), bounds.bottom)}) {
        for (int x = bounds.left; x < bounds.right; x += 3) {
            const auto color = background.pixel(x, y);
            luminance += 299 * color.red + 587 * color.green + 114 * color.blue;
            ++count;
        }
    }
    return luminance / count > 128000 ? 18 : 250;
}

constexpr int minimumVisualFont = 11;
constexpr int visualInset = 2;

int fitVisualText(HDC dc, const wstring& text, RECT bounds, int originalHeight) {
    for (int size = std::min(originalHeight + 2, 48); size >= minimumVisualFont; --size) {
        HFONT font = visualFont(size);
        if (!font) return 0;
        auto old = SelectObject(dc, font);
        SIZE extent{};
        const bool fits = GetTextExtentPoint32W(dc, text.c_str(), int(text.size()), &extent) &&
            extent.cx <= bounds.right - bounds.left - 2 * visualInset &&
            extent.cy <= bounds.bottom - bounds.top;
        SelectObject(dc, old);
        DeleteObject(font);
        if (fits) return size;
    }
    return 0;
}

void prepareVisualBands() {
    visualBands.clear();
    const RECT crop{0, 0, visualWidth, visualHeight};
    for (const auto& line : visualLines) {
        RECT band = line.bounds;
        InflateRect(&band, visualInset, 4);
        const LONG center = line.bounds.top + line.bounds.bottom;
        bool collision = false;
        for (const auto& neighbor : visualLines) {
            if (&neighbor == &line || neighbor.bounds.left >= band.right ||
                neighbor.bounds.right <= band.left || neighbor.bounds.top >= band.bottom ||
                neighbor.bounds.bottom <= band.top)
                continue;
            const LONG otherCenter = neighbor.bounds.top + neighbor.bounds.bottom;
            if (neighbor.bounds.top >= line.bounds.bottom) {
                band.bottom = std::min(band.bottom, (line.bounds.bottom + neighbor.bounds.top) / 2);
            } else if (neighbor.bounds.bottom <= line.bounds.top) {
                band.top = std::max(band.top, (neighbor.bounds.bottom + line.bounds.top + 1) / 2);
            } else if (otherCenter != center && std::abs(otherCenter - center) >
                       std::min(line.bounds.bottom - line.bounds.top, neighbor.bounds.bottom - neighbor.bounds.top)) {
                // Boxes from two rows may touch or overlap at ascenders and descenders.
                // Keep the source visible when the words cannot be erased independently.
                collision = true;
                break;
            } else {
                if (neighbor.bounds.left >= line.bounds.right)
                    band.right = std::min(band.right, (line.bounds.right + neighbor.bounds.left) / 2);
                else if (neighbor.bounds.right <= line.bounds.left)
                    band.left = std::max(band.left, (neighbor.bounds.right + line.bounds.left) / 2);
                else
                    collision = true;
            }
        }
        RECT clipped{};
        if (!collision) IntersectRect(&clipped, &band, &crop);
        visualBands.push_back(clipped);
    }
}

RECT visualTextBounds(size_t row) {
    RECT bounds = visualBands[row];
    InflateRect(&bounds, 0, -1);
    return bounds;
}

int fitVisualBlock(HDC dc, const poe::Block& block, std::vector<wstring>& rows) {
    int size = 48;
    std::vector<int> widths;
    int totalWidth = 0;
    for (size_t i = 0; i < block.count; ++i) {
        const RECT r = visualTextBounds(block.start + i);
        const int width = r.right - r.left - 2 * visualInset;
        if (width <= 0 || IsRectEmpty(&r)) return 0;
        widths.push_back(width);
        totalWidth += width;
        const RECT original = visualLines[block.start + i].bounds;
        size = std::min(size, int(original.bottom - original.top + 2));
    }
    std::vector<size_t> wordStarts{0};
    for (size_t index = 0; index + 1 < block.text.size(); ++index) {
        if (block.text[index] == L' ') wordStarts.push_back(index + 1);
    }
    const size_t words = wordStarts.size();
    wordStarts.push_back(block.text.size() + 1);
    if (words < block.count) return 0;
    for (; size >= minimumVisualFont; --size) {
        HFONT font = visualFont(size);
        if (!font) return 0;
        auto old = SelectObject(dc, font);
        std::vector<int> extents(block.text.size());
        SIZE extent{};
        const bool measured = GetTextExtentExPointW(dc, block.text.c_str(), int(block.text.size()),
            0, nullptr, extents.data(), &extent) != FALSE;
        SelectObject(dc, old);
        DeleteObject(font);
        if (!measured || extent.cx > totalWidth) continue;

        constexpr int impossible = 1000000000;
        std::vector<std::vector<int>> cost(block.count + 1, std::vector<int>(words + 1, impossible));
        std::vector<std::vector<size_t>> split(block.count, std::vector<size_t>(words + 1));
        cost[block.count][words] = 0;
        for (size_t row = block.count; row-- > 0;) {
            const RECT r = visualTextBounds(block.start + row);
            if (extent.cy > r.bottom - r.top) continue;
            for (size_t first = row; first < words; ++first) {
                const size_t begin = wordStarts[first];
                const int priorWidth = begin ? extents[begin - 1] : 0;
                for (size_t last = first + 1; last <= words; ++last) {
                    const int span = extents[wordStarts[last] - 2] - priorWidth;
                    if (span > widths[row]) break;
                    if (cost[row + 1][last] == impossible) continue;
                    const int free = span * 100 / widths[row] - extent.cx * 100 / totalWidth;
                    const int score = free * free + cost[row + 1][last];
                    if (score < cost[row][first]) {
                        cost[row][first] = score;
                        split[row][first] = last;
                    }
                }
            }
        }
        if (cost[0][0] == impossible) continue;
        for (size_t row = 0, first = 0; row < block.count; ++row) {
            const size_t next = split[row][first];
            rows.push_back(block.text.substr(wordStarts[first], wordStarts[next] - wordStarts[first] - 1));
            first = next;
        }
        return size;
    }
    return 0;
}

LRESULT CALLBACK visualTranslationProc(HWND h, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCHITTEST) return HTTRANSPARENT;
    return DefWindowProcW(h, message, w, l);
}

struct VisualSurface {
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ previous = nullptr;
    BYTE* pixels = nullptr;

    bool open(int width, int height) {
        dc = CreateCompatibleDC(nullptr);
        if (!dc) return false;
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = width;
        info.bmiHeader.biHeight = -height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bitmap || !bits) return false;
        previous = SelectObject(dc, bitmap);
        if (!previous || previous == HGDI_ERROR) return false;
        pixels = static_cast<BYTE*>(bits);
        std::memset(pixels, 0, size_t(width) * height * 4);
        return true;
    }

    ~VisualSurface() {
        if (previous && previous != HGDI_ERROR) SelectObject(dc, previous);
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
    }
};

struct VisualPatch {
    RECT bounds;
    std::vector<BYTE> pixels;
};

bool drawVisualLine(VisualPatch& patch, size_t row, const wstring& text, int fontSize, bool centered) {
    const auto& line = visualLines[row];
    const RECT textBounds = visualTextBounds(row);
    if (text.empty() || line.words.empty() || IsRectEmpty(&textBounds)) return false;
    const RECT bounds = visualBands[row];
    if (!fontSize) return false;

    const int width = bounds.right - bounds.left;
    const int height = bounds.bottom - bounds.top;
    VisualSurface letters;
    if (!letters.open(width, height)) return false;
    HFONT font = visualFont(fontSize);
    if (!font) return false;
    auto old = SelectObject(letters.dc, font);
    SetBkMode(letters.dc, TRANSPARENT);
    SetTextColor(letters.dc, RGB(255, 255, 255));
    RECT local{visualInset, textBounds.top - bounds.top, width - visualInset, textBounds.bottom - bounds.top};
    TEXTMETRICW metric{};
    GetTextMetricsW(letters.dc, &metric);
    SIZE measured{};
    int x = local.left;
    if (centered && GetTextExtentPoint32W(letters.dc, text.c_str(), int(text.size()), &measured))
        x = std::max<int>(local.left, (line.bounds.left + line.bounds.right - 2 * bounds.left - measured.cx) / 2);
    const int y = std::clamp<int>((line.bounds.top + line.bounds.bottom - 2 * bounds.top - metric.tmHeight) / 2,
        local.top, std::max(local.top, local.bottom - metric.tmHeight));
    const bool drew = ExtTextOutW(letters.dc, x, y, ETO_CLIPPED,
        &local, text.c_str(), UINT(text.size()), nullptr) != FALSE;
    GdiFlush();
    SelectObject(letters.dc, old);
    DeleteObject(font);
    if (!drew) return false;

    VisualBackground background(visualCrop, visualWidth, visualHeight, bounds);
    for (RECT word : line.words) {
        RECT aroundWord = word;
        InflateRect(&aroundWord, 0, 2);
        background.locateInk(aroundWord);
    }
    for (const RECT word : line.words) background.locateUnderline(word);
    background.keepInkEdges();
    if (std::none_of(background.inkMask.begin(), background.inkMask.end(), [](BYTE mark) { return mark != 0; }))
        return false;
    const BYTE foreground = visualInkColor(background, bounds);
    patch.bounds = bounds;
    patch.pixels.resize(size_t(width) * height * 4);
    for (int y = bounds.top; y < bounds.bottom; ++y) {
        for (int x = bounds.left; x < bounds.right; ++x) {
            const auto* glyph = letters.pixels + background.index(x, y) * 4;
            const BYTE coverage = std::max({glyph[0], glyph[1], glyph[2]});
            const bool erased = background.isInk(x, y);
            if (!erased && !coverage) continue;
            auto* output = patch.pixels.data() + background.index(x, y) * 4;
            const auto fill = erased ? background.reconstruct(x, y) : VisualPixel{};
            const auto combined = blendPixels(fill, {foreground, foreground, foreground}, coverage, 255);
            output[0] = combined.blue;
            output[1] = combined.green;
            output[2] = combined.red;
            output[3] = erased ? 255 : coverage;
        }
    }
    return true;
}

void showVisualTranslation(const std::vector<poe::Block>& blocks) {
    hideVisualTranslation();
    visualReady = false;
    if (visualCrop.empty() || visualLines.empty()) return;
    prepareVisualBands();
    VisualSurface layer;
    if (!layer.open(visualWidth, visualHeight)) return;
    bool drewLine = false;
    for (const auto& block : blocks) {
        if (block.text.empty()) continue;
        std::vector<wstring> rows;
        int font = 0;
        if (block.count == 1) {
            rows.push_back(block.text);
            const RECT original = visualLines[block.start].bounds;
            font = fitVisualText(layer.dc, block.text, visualTextBounds(block.start), original.bottom - original.top);
        } else {
            font = fitVisualBlock(layer.dc, block, rows);
        }
        if (!font) continue;
        const RECT first = visualLines[block.start].bounds;
        const RECT last = visualLines[block.start + block.count - 1].bounds;
        const bool centered = block.count > 1 &&
            std::abs(first.left - last.left) > font &&
            std::abs((first.left + first.right) - (last.left + last.right)) <= font * 2;
        std::vector<VisualPatch> patches(block.count);
        size_t row = 0;
        for (; row < block.count; ++row) {
            if (!drawVisualLine(patches[row], block.start + row, rows[row], font, centered)) break;
        }
        if (row != block.count) continue;
        for (const auto& patch : patches) {
            const auto r = patch.bounds;
            const size_t pitch = size_t(r.right - r.left) * 4;
            for (int y = r.top; y < r.bottom; ++y) {
                for (int x = r.left; x < r.right; ++x) {
                    const auto* source = patch.pixels.data() + size_t(y - r.top) * pitch + (x - r.left) * 4;
                    if (source[3]) std::memcpy(layer.pixels + (size_t(y) * visualWidth + x) * 4, source, 4);
                }
            }
        }
        drewLine = true;
    }
    if (!drewLine) return;
    if (!visualTranslation) {
        WNDCLASSW cls{};
        cls.hInstance = instance;
        cls.lpszClassName = L"YonVisualTranslation";
        cls.lpfnWndProc = visualTranslationProc;
        RegisterClassW(&cls);
        visualTranslation = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE |
            WS_EX_LAYERED | WS_EX_TRANSPARENT, cls.lpszClassName, L"Görsel çeviri",
            WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, instance, nullptr);
        if (!visualTranslation) return;
    }
    POINT destination{anchor.left, anchor.top}, origin{};
    SIZE size{visualWidth, visualHeight};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    visualReady = UpdateLayeredWindow(visualTranslation, nullptr, &destination, &size,
        layer.dc, &origin, 0, &blend, ULW_ALPHA) != FALSE;
    restoreVisualTranslation();
}

poe::Translation translateVisualSource() {
    std::vector<wstring> lines;
    std::vector<bool> connected;
    RECT previous{};
    for (const auto& line : visualLines) {
        const auto r = line.bounds;
        const LONG height = std::min(r.bottom - r.top, previous.bottom - previous.top);
        const LONG overlap = std::min(r.right, previous.right) - std::max(r.left, previous.left);
        const LONG gap = r.top - previous.bottom;
        connected.push_back(height > 0 && overlap >= height && gap >= -2 && gap <= height);
        lines.push_back(line.source);
        previous = r;
    }
    const auto blocks = poe::translateBlocks(lines, connected);
    showVisualTranslation(blocks);
    return poe::summarize(lines, blocks);
}
