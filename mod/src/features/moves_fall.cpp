#include "moves_fall.hpp"
#include "moves_math.hpp"

namespace moves::fall {
static Fall state;
static Now shown;
static bool ready, held, started, down;

void allow(bool on) { ready = on; }
bool running() { return state.on; }
void stop() { state.rise(); }
void hold() { held = true; }
const Now& now() { return shown; }

bool start(V way, float strength, float seconds) {
    if (!ready || state.on) return false;
    strength = use::clamp01(strength);
    state.start(std::clamp(seconds, 0.8f, 10.f));
    shown = {0, 0, strength, use::mix(1.6f, 6, strength), use::unit(flat(way), {0, 0, 1})};
    return started = true;
}

Change step(float dt) {
    if (started) started = false, down = true;
    else if (!state.on && !down) return Change::None;
    bool first = shown.time == 0;
    state.step(held, dt), held = false;
    shown.time = state.time, shown.lying = state.lying(), shown.push = std::max(0.f, shown.push - 9 * dt);
    if (state.on) return first ? Change::Down : Change::None;
    down = false, shown = {};
    return Change::Up;
}

void clear() { state = {}, shown = {}, ready = held = started = down = false; }
}
