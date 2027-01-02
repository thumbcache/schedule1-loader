#include "cartheft_core.hpp"
#include <algorithm>
#include <numeric>
#include <random>

namespace cartheft {
const char* nameOf(Colour c) {
    static const char* const names[] = {"red", "blue", "yellow", "green", "black", "white"};
    return names[(int)c];
}

Wiring wiring(unsigned seed, float price) {
    std::mt19937 rng(seed);
    Wiring w;
    std::array<int, wires> all;
    std::iota(all.begin(), all.end(), 0);
    auto shuffle = [&] { for (int i = wires - 1; i > 0; i--) std::swap(all[(size_t)i], all[rng() % (unsigned)(i + 1)]); };
    shuffle();
    w.power = (Colour)all[0], w.hot = (Colour)all[1], w.starter = (Colour)all[2];
    shuffle();
    for (int i = 0; i < wires; i++) w.order[(size_t)i] = (Colour)all[(size_t)i];
    w.catchAt = 1 + (float)(rng() % 1000) / 1000 * 1.1f;
    w.slack = price > 100000 ? 0.28f : price > 25000 ? 0.36f : 0.46f;
    return w;
}

static Touch wrong(Wiring& w) {
    w.first = -1;
    if (++w.misses >= mistakes) w.part = Part::Fried;
    return Touch::Sparked;
}

Touch touch(Wiring& w, int wire) {
    if (w.part != Part::Power || wire < 0 || wire >= wires || w.bare[(size_t)wire]) return Touch::Nothing;
    Colour c = w.order[(size_t)wire];
    if (wire == w.first) return w.first = -1, Touch::Picked;
    if (c != w.power && c != w.hot) return wrong(w);
    if (w.first < 0) return w.first = wire, Touch::Picked;
    w.bare[(size_t)wire] = w.bare[(size_t)w.first] = true, w.first = -1, w.part = Part::Starter;
    return Touch::Twisted;
}

bool crank(Wiring& w, bool held, float dt) {
    if (w.part != Part::Starter) return false;
    if (held) {
        w.spin += std::clamp(dt, 0.f, 0.05f);
        if (w.spin > w.catchAt + w.slack) return w.spin = 0, wrong(w), true;
        return false;
    }
    if (w.spin <= 0) return false;
    bool caught = w.spin >= w.catchAt;
    w.spin = 0;
    if (caught) w.part = Part::Running;
    return caught;
}

bool armed(float price, unsigned luck) { return luck % 100 < (price >= 60000 ? 100u : price >= 15000 ? 75u : 35u); }
void trip(Alarm& a, bool loud) {
    if (loud && !a.on()) a.ringing = 26;
    if (a.told < 0) a.told = loud ? 9.f : 30.f;
}
bool hearing(Alarm& a, bool running, float dt) {
    if (running) a.ringing = std::min(a.ringing, 1.5f);
    a.ringing = std::max(0.f, a.ringing - dt);
    if (a.told < 0) return false;
    if ((a.told -= dt) > 0) return false;
    return a.told = -1, true;
}

Target targetOf(const Sight& s) {
    if (!s.alive || s.owned || s.police || s.kept || s.player || s.speed > 2.2f || s.away > 2.6f) return Target::None;
    return s.driver ? Target::Driver : s.mine ? Target::Sit : Target::Door;
}
}
