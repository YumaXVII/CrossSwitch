#include "../src/gesture_choice.hpp"
#include <cstdio>
#include <cstdlib>

void expect(const GestureChoice &g, int direction, int capture) {
    if (g.direction != direction || g.capture != capture) {
        std::fprintf(stderr, "Expected %d/%d, got %d/%d\n", direction, capture, g.direction,
                     g.capture);
        std::exit(1);
    }
}
int main() {
    TriggerTaps taps;
    taps.down(100);
    taps.up(180);
    if (!taps.pending) return 10;
    taps.down(530);
    if (!taps.second || taps.pending) return 11;
    taps.up(600);
    if (taps.pending) return 12;
    taps.down(800);
    taps.up(1100);
    if (taps.pending) return 13;
    taps.down(1200);
    taps.moved = true;
    taps.up(1300);
    if (taps.pending) return 14;
    taps.down(1400);
    taps.up(1500);
    taps.down(1851);
    if (taps.second) return 15;
    taps.down(0xffffffc0u);
    taps.up(0xfffffff0u);
    taps.down(80);
    if (!taps.second) return 16;
    int actions[4] = {0, 1, 2, 4};
    GestureChoice g;
    g.move(-44, 0, actions);
    expect(g, -1, -1);
    g.move(-80, 1, actions);
    expect(g, 1, 1);
    g.move(-80, -19, actions);
    expect(g, 1, 1);
    g.move(-80, -100, actions);
    expect(g, 1, 2);
    g.move(-78, -80, actions);
    expect(g, 1, 2);
    g.move(-80, -65, actions);
    expect(g, 1, 1);
    g.move(0, 0, actions);
    expect(g, -1, -1);
    g.move(0, -90, actions);
    expect(g, 2, -1);
    g.move(90, 0, actions);
    expect(g, 0, -1);
    g.move(0, 90, actions);
    expect(g, 3, -1);
    actions[0] = 1;
    g.move(80, 0, actions);
    expect(g, 0, 1);
    g.move(78, -110, actions);
    expect(g, 0, 2);
    g.move(0, 0, actions);
    expect(g, -1, -1);
    actions[2] = 1;
    actions[3] = 1;
    g.move(0, -65, actions);
    expect(g, 2, 1);
    g.move(0, -105, actions);
    expect(g, 2, 2);
    g.move(0, -70, actions);
    expect(g, 2, 1);
    g.move(0, 0, actions);
    g.move(0, 120, actions);
    expect(g, 3, 1);
    g.move(0, 80, actions);
    expect(g, 3, 2);
    Session session;
    session.begin(Mode::hold, actions);
    unsigned first = session.generation;
    session.choice.move(-75, 0, session.bindings);
    actions[1] = disabled;
    if (session.action() != captureMenu || !session.finish(first) || session.finish(first))
        return 2;
    session.begin(Mode::preview, actions);
    if (session.finish(first) || session.mode != Mode::preview)
        return 3;
    session.choice.move(-75, 0, session.bindings);
    if (session.action() != disabled)
        return 4;
    std::puts("Gesture checks passed");
}
