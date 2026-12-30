#pragma once
#include <algorithm>
#include <cstdlib>

enum Action { translateArea = 0, captureMenu = 1, fullScreen = 2, launchApp = 3, disabled = 4, copyArea = 5, recordScreen = 6 };
enum class Mode { idle, click, hold, preview };

struct TriggerTaps {
    unsigned pressed = 0, released = 0;
    bool pending = false, second = false, moved = false;
    static constexpr unsigned interval = 350, tapLimit = 220;

    void down(unsigned time) {
        second = pending && time - released <= interval;
        pending = moved = false;
        pressed = time;
    }
    void up(unsigned time) {
        pending = !second && !moved && time - pressed <= tapLimit;
        released = time;
    }
};

// Coordinates are cumulative displacement from the start of the hold.
struct GestureChoice {
    int direction = -1;
    int capture = -1;
    long pivot = 0;

    void move(long x, long y, const int (&actions)[4]) {
        constexpr long threshold = 45, switchDistance = 28;
        if (std::max(std::abs(x), std::abs(y)) < threshold) {
            *this = {};
            return;
        }
        if (capture != -1) {
            // Keep a horizontal parent locked during even a large vertical sweep.
            // A return through the centre releases it for a new direction.
            if (direction >= 2 || (direction == 0 ? x : -x) >= 20) {
                if (capture == captureMenu) {
                    pivot = std::max(pivot, y);
                    if (pivot - y >= switchDistance) {
                        capture = fullScreen;
                        pivot = y;
                    }
                } else {
                    pivot = std::min(pivot, y);
                    if (y - pivot >= switchDistance) {
                        capture = captureMenu;
                        pivot = y;
                    }
                }
                return;
            }
        }
        direction = std::abs(x) >= std::abs(y) ? (x > 0 ? 0 : 1) : (y < 0 ? 2 : 3);
        capture = actions[direction] == captureMenu ? captureMenu : -1;
        pivot = y;
    }
};
struct Session {
    Mode mode = Mode::idle;
    unsigned generation = 0;
    GestureChoice choice;
    int bindings[4]{};
    void begin(Mode next, const int (&actions)[4]) {
        ++generation;
        mode = next;
        choice = {};
        std::copy_n(actions, 4, bindings);
    }
    bool finish(unsigned token) {
        if (mode == Mode::idle || generation != token)
            return false;
        mode = Mode::idle;
        return true;
    }
    int action() const {
        if (choice.direction < 0)
            return disabled;
        return choice.capture == -1 ? bindings[choice.direction] : choice.capture;
    }
};
