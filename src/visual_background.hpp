struct VisualPixel {
    BYTE blue, green, red;
};

int colorDifference(VisualPixel left, VisualPixel right) {
    return std::max({std::abs(left.blue - right.blue), std::abs(left.green - right.green),
        std::abs(left.red - right.red)});
}

VisualPixel blendPixels(VisualPixel from, VisualPixel to, int weight, int total) {
    const auto channel = [=](BYTE first, BYTE second) {
        return BYTE((first * (total - weight) + second * weight + total / 2) / total);
    };
    return {channel(from.blue, to.blue), channel(from.green, to.green), channel(from.red, to.red)};
}

struct VisualBackground {
    const std::vector<BYTE>& crop;
    int width, height;
    RECT bounds;
    int stride;
    std::vector<BYTE> inkMask;

    VisualBackground(const std::vector<BYTE>& pixels, int w, int h, RECT line)
        : crop(pixels), width(w), height(h), bounds(line), stride(line.right - line.left),
          inkMask(size_t(stride) * (line.bottom - line.top)) {}

    VisualPixel pixel(int x, int y) const {
        const auto* p = crop.data() + (size_t(y) * width + x) * 4;
        return {p[0], p[1], p[2]};
    }

    size_t index(int x, int y) const {
        return size_t(y - bounds.top) * stride + x - bounds.left;
    }

    bool isInk(int x, int y) const {
        return x >= bounds.left && x < bounds.right && y >= bounds.top && y < bounds.bottom &&
            inkMask[index(x, y)] != 0;
    }

    void locateInk(RECT word) {
        RECT clipped{};
        if (!IntersectRect(&clipped, &word, &bounds)) return;
        const int above = clipped.top > 0 ? clipped.top - 1 : clipped.bottom;
        const int below = clipped.bottom < height ? clipped.bottom : clipped.top - 1;
        if (above < 0 || above >= height || below < 0 || below >= height) return;
        for (int x = clipped.left; x < clipped.right; ++x) {
            const auto top = pixel(x, above);
            const auto bottom = pixel(x, below);
            const int threshold = 20 + colorDifference(top, bottom) / 6;
            const int span = int(clipped.bottom - clipped.top) + 1;
            for (int y = clipped.top; y < clipped.bottom; ++y) {
                const auto original = pixel(x, y);
                const auto expected = blendPixels(top, bottom, y - clipped.top + 1, span);
                const int difference = std::min({colorDifference(original, top),
                    colorDifference(original, bottom), colorDifference(original, expected)});
                if (difference > threshold) inkMask[index(x, y)] = 1;
                else if (difference > std::max(4, threshold / 4)) inkMask[index(x, y)] = 2;
            }
        }
    }

    void keepInkEdges() {
        for (int y = bounds.top; y < bounds.bottom; ++y) {
            for (int x = bounds.left; x < bounds.right; ++x) {
                auto& mark = inkMask[index(x, y)];
                if (mark != 2) continue;
                bool joinsStroke = false;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int px = x + dx, py = y + dy;
                        if (isInk(px, py) && inkMask[index(px, py)] == 1) joinsStroke = true;
                    }
                }
                mark = joinsStroke ? 3 : 0;
            }
        }
    }

    void locateUnderline(RECT word) {
        const int left = std::max(word.left, bounds.left);
        const int right = std::min(word.right, bounds.right);
        const int minimum = std::max(5, (right - left) * 3 / 4);
        const int begin = std::max({1L, bounds.top, word.bottom - 1});
        const int end = std::min({LONG(height - 1), bounds.bottom, word.bottom + 5});
        for (int y = begin; y < end; ++y) {
            int start = left;
            for (int x = left; x <= right; ++x) {
                if (x < right) {
                    const auto current = pixel(x, y);
                    const int saturation = std::max({current.blue, current.green, current.red}) -
                        std::min({current.blue, current.green, current.red});
                    if (saturation >= 22 && colorDifference(current, pixel(x, y - 1)) >= 24 &&
                        colorDifference(current, pixel(x, y + 1)) >= 24)
                        continue;
                }
                if (x - start >= minimum) {
                    for (int at = start; at < x; ++at) inkMask[index(at, y)] = 1;
                }
                start = x + 1;
            }
        }
    }

    VisualPixel reconstruct(int x, int y) const {
        constexpr POINT directions[] = {{1, 0}, {0, 1}, {1, 1}, {1, -1}};
        const int radius = std::clamp<int>(bounds.bottom - bounds.top + 1, 4, 48);
        const auto distance = [&](POINT direction, int sign) {
            for (int step = 1; step <= radius; ++step) {
                const int px = x + sign * step * direction.x;
                const int py = y + sign * step * direction.y;
                if (px < 0 || px >= width || py < 0 || py >= height) break;
                if (!isInk(px, py)) return step;
            }
            return 0;
        };
        auto best = pixel(x, y);
        int bestScore = 10000;
        for (POINT direction : directions) {
            const int before = distance(direction, -1);
            const int after = distance(direction, 1);
            if (!before && !after) continue;
            const auto first = before ? pixel(x - before * direction.x, y - before * direction.y)
                                      : pixel(x + after * direction.x, y + after * direction.y);
            const auto second = after ? pixel(x + after * direction.x, y + after * direction.y) : first;
            const int score = colorDifference(first, second) + 5 * (before + after) +
                (before && after ? 0 : 90);
            if (score < bestScore) {
                best = blendPixels(first, second, before, before + after);
                bestScore = score;
            }
        }
        return best;
    }
};
