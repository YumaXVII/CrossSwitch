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

bool visualSectionBreak(RECT first, RECT second) {
    const LONG rowHeight = std::max(first.bottom - first.top, second.bottom - second.top);
    return second.top - first.bottom > rowHeight;
}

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

std::vector<VisualTextLine> parseVisualLines(const wstring& payload) {
    std::vector<VisualTextLine> result;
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
                if (!result.empty()) {
                    auto& previous = result.back();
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
                result.push_back(std::move(line));
            }
        }
        if (end == wstring::npos) break;
        start = end + 2;
    }
    return result;
}

LONG visualRowOverlap(const RECT first, const RECT second) {
    const LONG h = std::min(first.bottom - first.top, second.bottom - second.top);
    const LONG overlap = std::min(first.bottom, second.bottom) - std::max(first.top, second.top);
    if (h <= 0 || overlap * 2 < h) return 0;
    return std::max(0L, std::min(first.right, second.right) - std::max(first.left, second.left));
}

wstring readVisualLines(const wstring& payload) {
    constexpr wchar_t marker[] = L"\r\n#SECOND\r\n";
    const size_t split = payload.find(marker);
    visualLines = parseVisualLines(payload.substr(0, split));
    if (split != wstring::npos) {
        auto alternatives = parseVisualLines(payload.substr(split + std::size(marker) - 1));
        for (auto& row : alternatives) {
            LONG best = 0;
            auto found = visualLines.end();
            for (auto it = visualLines.begin(); it != visualLines.end(); ++it) {
                if (it->source.empty()) continue;
                const LONG overlap = visualRowOverlap(it->bounds, row.bounds);
                if (overlap > best) {
                    best = overlap;
                    found = it;
                }
            }
            if (found == visualLines.end()) {
                if (row.words.size() < 2 && poe::translateLine(row.source).empty()) continue;
                const auto position = std::find_if(visualLines.begin(), visualLines.end(),
                    [&](const auto& old) { return old.bounds.top > row.bounds.top; });
                visualLines.insert(position, std::move(row));
            } else if (!poe::translateLine(row.source).empty() && poe::translateLine(found->source).empty()) {
                for (auto it = visualLines.begin(); it != visualLines.end(); ++it) {
                    if (it == found || it->source.empty()) continue;
                    const LONG overlap = visualRowOverlap(it->bounds, row.bounds);
                    if (overlap * 4 >= (it->bounds.right - it->bounds.left) * 3 &&
                        poe::translateLine(it->source).empty())
                        it->source.clear();
                }
                *found = std::move(row);
            }
        }
        visualLines.erase(std::remove_if(visualLines.begin(), visualLines.end(),
            [](const auto& row) { return row.source.empty(); }), visualLines.end());
    }
    wstring source;
    for (size_t i = 0; i < visualLines.size(); ++i) {
        if (i) source += visualSectionBreak(visualLines[i - 1].bounds, visualLines[i].bounds) ? L"\r\n\r\n" : L"\r\n";
        source += visualLines[i].source;
    }
    return source;
}

std::vector<wstring> nonemptyVisualRows(const wstring& source) {
    std::vector<wstring> lines;
    for (size_t start = 0; start < source.size();) {
        const auto end = source.find_first_of(L"\r\n", start);
        auto line = source.substr(start, end == wstring::npos ? end : end - start);
        if (!poe::normalize(line).empty()) lines.push_back(std::move(line));
        if (end == wstring::npos) break;
        start = end + 1;
    }
    return lines;
}

void updateVisualSources(const wstring& source) {
    if (visualLines.empty()) return;
    auto lines = nonemptyVisualRows(source);
    if (lines.size() != visualLines.size()) {
        clearVisualTranslation();
        return;
    }
    for (size_t index = 0; index < lines.size(); ++index)
        visualLines[index].source = std::move(lines[index]);
}

const wchar_t* visualTypeface(const wstring& source) {
    unsigned capitals = 0, letters = 0;
    for (const wchar_t c : source) {
        if (!iswalpha(c)) continue;
        ++letters;
        if (iswupper(c)) ++capitals;
    }
    return letters >= 4 && capitals * 10 >= letters * 9 ? L"Cambria" : L"Segoe UI";
}

HFONT visualFont(int size, const wchar_t* face) {
    return CreateFontW(-size, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0,
                       ANTIALIASED_QUALITY, 0, face);
}

int visualLuminance(VisualPixel color) {
    return (299 * color.red + 587 * color.green + 114 * color.blue) / 1000;
}

VisualPixel visualInkColor(const VisualBackground& background, RECT bounds) {
    struct InkSample { uint64_t weight, blue, green, red; };
    std::array<InkSample, 512> samples{};
    unsigned luminance = 0, count = 0;
    for (const int y : {std::max(0L, bounds.top - 1), std::min(LONG(visualHeight - 1), bounds.bottom)}) {
        for (int x = bounds.left; x < bounds.right; x += 3) {
            luminance += visualLuminance(background.pixel(x, y));
            ++count;
        }
    }
    const int backdrop = count ? int(luminance / count) : 0;
    for (int y = bounds.top; y < bounds.bottom; ++y) {
        for (int x = bounds.left; x < bounds.right; ++x) {
            if (background.inkMask[background.index(x, y)] != 1) continue;
            const auto color = background.pixel(x, y);
            const auto under = background.reconstruct(x, y);
            const unsigned contrast = colorDifference(color, under);
            if (contrast < 20) continue;
            const int chroma = std::max({color.red, color.green, color.blue}) -
                std::min({color.red, color.green, color.blue});
            const int underChroma = std::max({under.red, under.green, under.blue}) -
                std::min({under.red, under.green, under.blue});
            const unsigned weight = contrast * contrast / 256 + 1 +
                (chroma >= 20 && chroma >= underChroma + 12 ? contrast / 2 : 0);
            auto& sample = samples[(color.red >> 5) * 64 + (color.green >> 5) * 8 + (color.blue >> 5)];
            sample.weight += weight;
            sample.blue += color.blue * weight;
            sample.green += color.green * weight;
            sample.red += color.red * weight;
        }
    }
    const auto& ink = *std::max_element(samples.begin(), samples.end(),
        [](const auto& left, const auto& right) { return left.weight < right.weight; });
    if (ink.weight) return {BYTE(ink.blue / ink.weight), BYTE(ink.green / ink.weight), BYTE(ink.red / ink.weight)};
    const BYTE fallback = backdrop > 128 ? 32 : 209;
    return backdrop > 128 ? VisualPixel{fallback, fallback, fallback} : VisualPixel{222, 218, fallback};
}

constexpr int minimumVisualFont = 11;
constexpr int visualInset = 2;

int fitVisualText(HDC dc, const wstring& text, RECT bounds, int originalHeight, int preferredHeight,
                  const wchar_t* face) {
    const int minimum = std::max(minimumVisualFont, originalHeight * 3 / 4);
    for (int size = std::min({originalHeight + 3, preferredHeight, 48}); size >= minimum; --size) {
        HFONT font = visualFont(size, face);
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

bool visualRowCentered(size_t row) {
    const auto bounds = visualLines[row].bounds;
    const LONG height = bounds.bottom - bounds.top;
    int center = 0, left = 0;
    for (size_t i = row > 4 ? row - 4 : 0; i < visualLines.size() && i <= row + 4; ++i) {
        const auto neighbor = visualLines[i].bounds;
        const LONG gap = std::max(bounds.top, neighbor.top) - std::min(bounds.bottom, neighbor.bottom);
        const LONG widthDifference = std::abs((bounds.right - bounds.left) - (neighbor.right - neighbor.left));
        if (gap < -2 || gap > height * 6 || widthDifference <= height) continue;
        if (std::abs(bounds.left - neighbor.left) <= height / 2) ++left;
        if (std::abs(bounds.left + bounds.right - neighbor.left - neighbor.right) <= height) ++center;
    }
    return center > left;
}

int preferredVisualHeight(size_t row) {
    const auto bounds = visualLines[row].bounds;
    const int height = bounds.bottom - bounds.top;
    std::vector<int> heights;
    for (size_t i = row > 4 ? row - 4 : 0; i < visualLines.size() && i <= row + 4; ++i) {
        const auto other = visualLines[i].bounds;
        const int otherHeight = other.bottom - other.top;
        if (std::abs(otherHeight - height) <= 4 &&
            std::min(bounds.right, other.right) - std::max(bounds.left, other.left) > 0)
            heights.push_back(otherHeight);
    }
    std::sort(heights.begin(), heights.end());
    return (heights.empty() ? height : heights[heights.size() / 2]) + 1;
}

void prepareVisualBands() {
    visualBands.clear();
    const RECT crop{0, 0, visualWidth, visualHeight};
    for (size_t i = 0; i < visualLines.size(); ++i) {
        const auto& line = visualLines[i];
        RECT band = line.bounds;
        const bool centered = visualRowCentered(i);
        const LONG height = line.bounds.bottom - line.bounds.top;
        const LONG allowance = height * 3;
        for (const auto& neighbor : visualLines) {
            if (&line == &neighbor) continue;
            const auto gap = std::max(line.bounds.top, neighbor.bounds.top) -
                std::min(line.bounds.bottom, neighbor.bounds.bottom);
            if (gap < -2 || gap > allowance) continue;
            const LONG offset = centered ? std::abs(line.bounds.left + line.bounds.right -
                neighbor.bounds.left - neighbor.bounds.right) : std::abs(line.bounds.left - neighbor.bounds.left);
            if (offset > height / 2) continue;
            if (centered) band.left = std::max(line.bounds.left - allowance, std::min(band.left, neighbor.bounds.left));
            band.right = std::min(line.bounds.right + allowance, std::max(band.right, neighbor.bounds.right));
        }
        InflateRect(&band, visualInset, 5);
        const LONG center = line.bounds.top + line.bounds.bottom;
        bool collision = false;
        for (const auto& neighbor : visualLines) {
            if (&neighbor == &line || neighbor.bounds.left >= band.right ||
                neighbor.bounds.right <= band.left || neighbor.bounds.top >= band.bottom ||
                neighbor.bounds.bottom <= band.top)
                continue;
            const LONG otherCenter = neighbor.bounds.top + neighbor.bounds.bottom;
            if (neighbor.bounds.top >= line.bounds.bottom - 2 && otherCenter > center) {
                band.bottom = std::min(band.bottom, (line.bounds.bottom + neighbor.bounds.top) / 2);
            } else if (neighbor.bounds.bottom <= line.bounds.top + 2 && otherCenter < center) {
                band.top = std::max(band.top, (neighbor.bounds.bottom + line.bounds.top + 1) / 2);
            } else if (otherCenter != center && std::abs(otherCenter - center) >
                       std::min(line.bounds.bottom - line.bounds.top, neighbor.bounds.bottom - neighbor.bounds.top)) {
                // OCR can include parts of a divider or a neighboring glyph in a word box.
                // Split distinct baselines in the middle so each row paints in its own band.
                const LONG separator = (center + otherCenter + 2) / 4;
                if (otherCenter > center) band.bottom = std::min(band.bottom, separator);
                else band.top = std::max(band.top, separator);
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

int fitVisualBlock(HDC dc, const poe::Block& block, std::vector<wstring>& rows, const wchar_t* face) {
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
        HFONT font = visualFont(size, face);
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

bool drawVisualLine(VisualPatch& patch, size_t row, const wstring& text, int fontSize, bool centered,
                    const wchar_t* face) {
    const auto& line = visualLines[row];
    const RECT textBounds = visualTextBounds(row);
    if (text.empty() || line.words.empty() || IsRectEmpty(&textBounds)) return false;
    const RECT bounds = visualBands[row];
    if (!fontSize) return false;

    const int width = bounds.right - bounds.left;
    const int height = bounds.bottom - bounds.top;
    VisualSurface letters;
    if (!letters.open(width, height)) return false;
    HFONT font = visualFont(fontSize, face);
    if (!font) return false;
    auto old = SelectObject(letters.dc, font);
    SetBkMode(letters.dc, TRANSPARENT);
    SetTextColor(letters.dc, RGB(255, 255, 255));
    RECT local{visualInset, textBounds.top - bounds.top, width - visualInset, textBounds.bottom - bounds.top};
    TEXTMETRICW metric{};
    GetTextMetricsW(letters.dc, &metric);
    SIZE measured{};
    int accentX = width;
    int x = line.bounds.left - bounds.left;
    if (GetTextExtentPoint32W(letters.dc, text.c_str(), int(text.size()), &measured)) {
        if (centered) x = (line.bounds.left + line.bounds.right - 2 * bounds.left - measured.cx) / 2;
        x = std::clamp<int>(x, local.left, std::max(local.left, local.right - measured.cx));
    }
    const auto colon = text.find(L':');
    RECT lastWord{};
    const bool numberAtEnd = line.source.find(L':') != wstring::npos && colon != wstring::npos &&
        !text.empty() && (iswdigit(text.back()) || text.back() == L'%') &&
        IntersectRect(&lastWord, &line.words.back(), &bounds);
    SIZE labelExtent{};
    if (numberAtEnd && GetTextExtentPoint32W(letters.dc, text.c_str(), int(colon + 1), &labelExtent))
        accentX = x + labelExtent.cx;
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
    const RECT labelBounds{bounds.left, bounds.top, numberAtEnd ? lastWord.left : bounds.right, bounds.bottom};
    const auto foreground = visualInkColor(background, IsRectEmpty(&labelBounds) ? bounds : labelBounds);
    const auto accent = numberAtEnd ? visualInkColor(background, lastWord) : foreground;
    patch.bounds = bounds;
    patch.pixels.resize(size_t(width) * height * 4);
    for (int y = bounds.top; y < bounds.bottom; ++y) {
        for (int x = bounds.left; x < bounds.right; ++x) {
            const auto* glyph = letters.pixels + background.index(x, y) * 4;
            const BYTE coverage = std::max({glyph[0], glyph[1], glyph[2]});
            const bool erased = background.isInk(x, y);
            // A one-pixel shadow keeps small glyphs clear over the original texture.
            BYTE shadowCoverage = 0;
            if (x > bounds.left && y > bounds.top && visualLuminance(foreground) >= 95) {
                const auto* behind = letters.pixels + background.index(x - 1, y - 1) * 4;
                shadowCoverage = BYTE(std::max({behind[0], behind[1], behind[2]}) * 2 / 5);
            }
            if (!erased && !coverage && !shadowCoverage) continue;
            auto* output = patch.pixels.data() + background.index(x, y) * 4;
            const auto fill = erased ? background.reconstruct(x, y) : background.pixel(x, y);
            const auto shaded = blendPixels(fill, {17, 13, 12}, shadowCoverage, 255);
            const auto combined = blendPixels(shaded, x - bounds.left >= accentX ? accent : foreground, coverage, 255);
            output[0] = combined.blue;
            output[1] = combined.green;
            output[2] = combined.red;
            output[3] = 255;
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
    // Keep the captured tooltip behind the result even when the original hover has ended.
    std::memcpy(layer.pixels, visualCrop.data(), visualCrop.size());
    for (size_t offset = 3; offset < visualCrop.size(); offset += 4) layer.pixels[offset] = 255;
    bool drewLine = false;
    for (const auto& block : blocks) {
        if (block.text.empty()) continue;
        const auto* face = visualTypeface(visualLines[block.start].source);
        std::vector<wstring> rows;
        int font = 0;
        if (block.count == 1) {
            rows.push_back(block.text);
            const RECT original = visualLines[block.start].bounds;
            font = fitVisualText(layer.dc, block.text, visualTextBounds(block.start), original.bottom - original.top,
                                 preferredVisualHeight(block.start), face);
        } else {
            font = fitVisualBlock(layer.dc, block, rows, face);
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
            if (!drawVisualLine(patches[row], block.start + row, rows[row], font,
                                centered || visualRowCentered(block.start + row), face)) break;
        }
        if (row != block.count) continue;
        for (const auto& patch : patches) {
            const auto r = patch.bounds;
            const size_t pitch = size_t(r.right - r.left) * 4;
            for (int y = r.top; y < r.bottom; ++y) {
                for (int x = r.left; x < r.right; ++x) {
                    const auto* source = patch.pixels.data() + size_t(y - r.top) * pitch + (x - r.left) * 4;
                    if (!source[3]) continue;
                    auto* dest = layer.pixels + (size_t(y) * visualWidth + x) * 4;
                    for (int channel = 0; channel < 3; ++channel)
                        dest[channel] = BYTE(source[channel] + (dest[channel] * (255 - source[3]) + 127) / 255);
                }
            }
        }
        drewLine = true;
    }
    if (!drewLine) return;
    const int edge = std::clamp(std::min(visualWidth, visualHeight) / 32, 1, 8);
    RECT textRegion{};
    for (const auto& band : visualBands) UnionRect(&textRegion, &textRegion, &band);
    for (int y = 0; y < visualHeight; ++y) {
        const int vertical = std::min(y, visualHeight - y - 1);
        for (int x = 0; x < visualWidth;) {
            if (vertical >= edge && x == edge && visualWidth > edge * 2)
                x = visualWidth - edge;
            const int distance = std::min({x, visualWidth - x - 1, vertical});
            if (distance < edge && !PtInRect(&textRegion, POINT{x, y})) {
                BYTE* pixel = layer.pixels + (size_t(y) * visualWidth + x) * 4;
                const int alpha = (distance + 1) * 255 / (edge + 1);
                for (int channel = 0; channel < 3; ++channel)
                    pixel[channel] = BYTE((pixel[channel] * alpha + 127) / 255);
                pixel[3] = BYTE(alpha);
            }
            ++x;
        }
    }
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

std::vector<poe::Block> visualSourceBlocks(std::vector<wstring>& lines) {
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
    return poe::translateBlocks(lines, connected);
}

poe::Translation summarizeVisualBlocks(const std::vector<wstring>& lines, const std::vector<poe::Block>& blocks) {
    poe::Translation result;
    size_t previousRow = 0;
    for (const auto& block : blocks) {
        if (!result.text.empty())
            result.text += visualSectionBreak(visualLines[previousRow].bounds, visualLines[block.start].bounds)
                ? L"\r\n\r\n" : L"\r\n";
        if (block.text.empty()) {
            ++result.unmatched;
            result.text += L"[EN] " + lines[block.start];
        } else {
            ++result.matched;
            result.text += block.text;
        }
        previousRow = block.start + block.count - 1;
    }
    return result;
}

poe::Translation translateVisualSource() {
    std::vector<wstring> lines;
    const auto blocks = visualSourceBlocks(lines);
    showVisualTranslation(blocks);
    return summarizeVisualBlocks(lines, blocks);
}

wstring mergeOnlineVisualTranslation(const wstring& value) {
    auto rows = nonemptyVisualRows(value);
    if (rows.size() != visualLines.size()) return value;
    std::vector<wstring> lines;
    auto blocks = visualSourceBlocks(lines);
    for (auto& block : blocks)
        if (block.text.empty() && poe::normalize(rows[block.start]) != poe::normalize(lines[block.start]))
            block.text = std::move(rows[block.start]);
    showVisualTranslation(blocks);
    return summarizeVisualBlocks(lines, blocks).text;
}
