#include "carsound_core.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace carsound {
static constexpr Engine engines[] = {
    {"shitbox", "four", 850, 5400, 4, 0.8f, 0.15f, 0},
    {"veeper", "four", 750, 4600, 4, 0.85f, 0, 0},
    {"bruiser", "old8", 650, 5200, 4, 1, 0.1f, 0},
    {"dinkler", "old8", 620, 5000, 5, 1, 0.1f, 0},
    {"hounddog", "old8", 720, 5800, 4, 1.05f, 0.35f, 0},
    {"cheetah", "eight", 850, 7800, 6, 1.1f, 0.5f, 0},
    {"hotbox", "four", 780, 4800, 4, 0.85f, 0, 0},
    {"leet_apex", "six", 950, 8200, 6, 1.1f, 0.5f, 0},
    {"leet_vintage", "four", 620, 4200, 3, 0.85f, 0.25f, 0},
    {"leet_coupe", "six", 800, 7000, 7, 0.95f, 0.2f, 0.4f},
    {"leet_muscle", "old8", 760, 6000, 4, 1.15f, 0.4f, 0},
    {"leet_tourer", "eight", 850, 8300, 7, 1.1f, 0.5f, 0},
    {"leet_trail", "old8", 620, 4800, 5, 0.95f, 0, 0.3f},
    {"leet_hauler", "old8", 600, 4600, 5, 1, 0, 0.5f},
    {"leet_hyper", "twelve", 950, 8900, 7, 1.15f, 0.6f, 0},
    {"leet_racer", "race", 1250, 9300, 6, 1.2f, 0.9f, 0},
    {"leet_grand", "twelve", 800, 7600, 7, 1, 0.3f, 0},
    {"leet_castle", "eight", 620, 6000, 8, 0.8f, 0, 0},
    {"leet_tuner", "six", 950, 7800, 6, 1.1f, 0.8f, 1},
    {"leet_compact", "four", 850, 7600, 5, 0.95f, 0.3f, 0},
    {"leet_saloon", "four", 780, 5800, 5, 0.75f, 0, 0},
    {"leet_pipit", "four", 880, 5600, 4, 0.75f, 0.1f, 0},
};
static constexpr Engine common{"", "four", 800, 5600, 5, 0.85f, 0.05f, 0};

const Engine& engineOf(const std::string& id) {
    for (auto& e : engines)
        if (id == e.id) return e;
    return common;
}

std::vector<Loop> readLoops(const std::string& text) {
    std::vector<Loop> out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        std::istringstream f(line);
        Loop l{};
        if (f >> l.voice >> l.file >> l.rpm && l.rpm > 100 && l.rpm < 20000) out.push_back(l);
    }
    std::stable_sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.voice != b.voice ? a.voice < b.voice : a.rpm < b.rpm; });
    return out;
}

static float chance(State& s) {
    s.seed = s.seed * 1664525u + 1013904223u;
    return (float)(s.seed >> 8) / 16777216.f;
}
static float toward(float from, float to, float rate, float dt) { return to + (from - to) * std::exp(-rate * dt); }

float gearTop(const Engine& e, int gear, float top) {
    float part = (float)(std::clamp(gear, 0, e.gears - 1) + 1) / (float)e.gears;
    return std::max(top, 20.f) * 1.04f * std::pow(part, 0.8f);
}

struct Tune { float cracks, spacing, bangs, bangLoud, crackLoud, shift, idle; };
static Tune tuneOf(Map map, const Engine& e) {
    switch (map) {
    case Map::Sport: return {5 + 3 * e.pops, 0.085f, 0.06f, 0.6f, 0.42f, 0.35f, 1.03f};
    case Map::Bangs: return {13, 0.055f, 0.3f, 0.95f, 0.6f, 0.75f, 1.08f};
    case Map::Race: return {8, 0.1f, 0.6f, 1, 0.66f, 1, 1.18f};
    case Map::Smoke: return {0, 0.1f, 1, 0.5f, 0, 0, 0.94f};
    default: return {e.pops < 0.3f ? 0 : 4 * e.pops, 0.12f, 0, 0, 0.3f, 0, 1};
    }
}
static Shot bangOf(State& s, const Tune& t, float hard) { return {std::min(1.f, t.bangLoud * hard * (0.82f + 0.18f * chance(s))), 0.93f + 0.14f * chance(s), false, false, true, t.bangLoud * hard}; }
static Shot crackOf(State& s, const Tune& t) { return {std::min(1.f, t.crackLoud * (0.55f + 0.45f * chance(s))), 0.92f + 0.18f * chance(s), false, false, false, 0.35f * t.crackLoud}; }

std::vector<Shot> step(State& s, const Engine& e, const Input& in) {
    std::vector<Shot> out;
    float dt = std::clamp(in.dt, 0.f, 0.1f), speed = std::isfinite(in.speed) ? std::fabs(in.speed) : 0;
    if (!in.running) {
        s.rpm = toward(s.rpm, 0, 6, dt), s.load = toward(s.load, 0, 10, dt), s.bangs = 0, s.gear = 0, s.boost = 0, s.was = 0, s.ran = false, s.crank = 0, s.flare = 0, s.spool = 0, s.soot = 0, s.pressed = 0, s.limit = 0, s.launch = false;
        if (s.rpm < 40) s.rpm = 0;
        return out;
    }
    if (!s.ran) {
        s.ran = true;
        if (speed < 4 && s.rpm < 40) s.crank = 0.62f, s.flare = 1, out.push_back({0.8f, 0.92f + 0.14f * chance(s), false, true});
    }
    if (s.crank > 0) return s.crank -= dt, s.rpm = 0, out;
    s.flare = toward(s.flare, 0, 2.6f, dt);
    float foot = std::isfinite(in.throttle) ? std::clamp(std::fabs(in.throttle), 0.f, 1.f) : 0;
    Tune tune = tuneOf(in.map, e);
    float idle = e.idle * tune.idle;
    s.cut = std::max(0.f, s.cut - dt), s.shiftRest = std::max(0.f, s.shiftRest - dt), s.rest = std::max(0.f, s.rest - dt);
    bool turbo = e.turbo > 0 || in.stage >= 3 || in.map == Map::Smoke;

    auto at = [&](int gear) { return e.redline * speed / gearTop(e, gear, in.top); };
    float up = e.redline * (0.5f + 0.44f * foot), down = e.redline * (0.24f + 0.3f * foot);
    if (s.shiftRest <= 0 && s.gear < e.gears - 1 && at(s.gear) > up) {
        s.gear++, s.cut = 0.16f, s.shiftRest = 0.45f;
        if (foot > 0.6f && chance(s) < tune.shift) out.push_back(in.map == Map::Sport ? crackOf(s, tune) : bangOf(s, tune, 0.9f));
    } else if (s.shiftRest <= 0 && s.gear > 0 && at(s.gear) < down && at(s.gear - 1) < e.redline * 0.9f) {
        s.gear--, s.cut = 0.1f, s.shiftRest = 0.3f;
    }

    float want = std::max(at(s.gear), idle);
    if (s.gear == 0) want = std::max(want, idle + foot * (e.redline * 0.42f - idle) * std::clamp(1 - speed / (gearTop(e, 0, in.top) * 0.45f), 0.f, 1.f));
    want = std::max(want, idle * (1 + 0.9f * s.flare));
    want = std::min(want, e.redline * 1.02f);
    bool tuned = in.map == Map::Bangs || in.map == Map::Race || in.map == Map::Smoke;
    s.launch = tuned && in.brake && !in.free && foot > 0.6f && speed < 9;
    if (s.launch) {
        float hold = e.redline * (in.map == Map::Smoke ? 0.5f : 0.62f);
        want = hold * 1.04f, s.gear = 0;
        if (in.map != Map::Smoke && s.limit <= 0 && s.rpm > hold) s.limit = 0.115f + 0.02f * chance(s), s.cut = 0.07f, out.push_back(chance(s) < tune.bangs ? bangOf(s, tune, 0.85f) : crackOf(s, tune));
        if (s.cut > 0) want = hold * 0.9f;
    }
    if (in.free) {
        s.gear = 0, want = idle + foot * (e.redline * 1.03f - idle);
        if (s.rpm > e.redline * 0.965f && s.limit <= 0) {
            s.limit = 0.12f, s.cut = 0.06f;
            if (chance(s) < tune.bangs) out.push_back(bangOf(s, tune, 0.8f));
            else if (chance(s) < tune.shift) out.push_back(crackOf(s, tune));
        }
        if (s.cut > 0) want = e.redline * 0.86f;
    }
    s.limit = std::max(0.f, s.limit - dt);
    s.rpm = toward(s.rpm, want, s.cut > 0 ? 15.f : want > s.rpm ? (in.free ? 5.5f : 9.f) : s.gear == 0 && foot < 0.1f ? 3.6f : 7.f, dt);
    s.drift = toward(s.drift, chance(s) * 2 - 1, 7, dt), s.flutter = s.drift * (s.rpm < idle * 1.3f ? 0.03f : 0.007f);
    float pull = s.cut > 0 ? 0 : foot;
    s.load = toward(s.load, pull, 14, dt);

    bool high = s.rpm > e.redline * 0.42f;
    if (foot > 0.5f && high) s.was = std::min(1.f, s.was + dt * 2.5f), s.boost = std::min(1.f, s.boost + dt * 1.4f);
    else if (foot < 0.15f) {
        if (s.was > 0.3f && high && s.rest <= 0) {
            s.bangs = in.map == Map::Smoke ? chance(s) < 0.45f : (int)std::lround(tune.cracks * (0.6f + 0.8f * chance(s))), s.run = 0, s.nextBang = 0.06f, s.rest = 1;
            if (turbo && s.boost > 0.4f) out.push_back({(in.map == Map::Smoke ? 0.85f : 0.5f) * std::max(e.turbo, 0.7f), (in.map == Map::Smoke ? 0.8f : 0.95f) + 0.1f * chance(s), true});
        }
        s.was = 0, s.boost = 0;
    }
    if (foot > 0.3f || s.rpm < e.redline * 0.26f) s.bangs = 0;
    if (s.bangs > 0 && (s.nextBang -= dt) <= 0) {
        bool big = chance(s) < tune.bangs || (s.run == 0 && tune.bangs >= 0.3f);
        out.push_back(big ? bangOf(s, tune, 0.8f + 0.2f * chance(s)) : crackOf(s, tune));
        if (in.map == Map::Smoke) out.back().pitch *= 0.78f;
        s.bangs--, s.run++, s.nextBang = tune.spacing * (0.55f + 1.1f * chance(s)) + (big ? 0.07f : 0.f) + (chance(s) < 0.16f ? 0.18f : 0.f);
    }
    float revs = std::clamp(s.rpm / e.redline, 0.f, 1.f), blown = turbo ? std::clamp(s.load * (0.25f + revs), 0.f, 1.f) : 0;
    s.spool = toward(s.spool, blown, blown > s.spool ? (in.map == Map::Smoke ? 1.5f : 2.4f) : 1.6f, dt);
    s.steady = toward(s.steady, foot, 1.1f, dt), s.pressed = std::clamp((foot - s.steady) * 1.6f, 0.f, 1.f);
    float soot = in.map != Map::Smoke ? 0 : std::clamp(0.03f + s.load * (0.42f + 0.25f * revs) + s.pressed * 0.55f + (s.launch ? 0.4f : 0.f), 0.f, 1.f);
    float fresh = in.map == Map::Smoke ? 0 : std::clamp(0.04f + s.pressed * (in.free ? 0.8f : 1.f - std::min(speed / 70, 1.f)) + (in.free ? 0.3f * foot * revs : 0.f), 0.f, 1.f);
    s.haze = toward(s.haze, speed < 75 ? fresh : 0, fresh > s.haze ? 8.f : 2.2f, dt);
    s.soot = toward(s.soot, soot, soot > s.soot ? 9.f : 3.2f, dt);
    return out;
}

Mix mixOf(const std::vector<Loop>& loops, const State& s, const Engine& e) {
    Mix m;
    if (s.rpm < 60) return m;
    int first = -1, last = -1;
    for (int i = 0; i < (int)loops.size(); i++)
        if (loops[i].voice == e.voice) first = first < 0 ? i : first, last = i;
    if (first < 0) return m;
    int low = first;
    while (low < last && loops[low + 1].rpm <= s.rpm) low++;
    int high = std::min(low + 1, last);
    float heard = s.rpm * (1 + s.flutter);
    float part = low == high ? 0 : std::clamp(std::log(s.rpm / loops[low].rpm) / std::log(loops[high].rpm / loops[low].rpm), 0.f, 1.f);
    float revs = std::clamp(s.rpm / e.redline, 0.f, 1.f), loud = e.loud * (0.3f + 0.3f * revs + 0.4f * s.load * (0.45f + 0.55f * revs)) * std::min(1.f, s.rpm / e.idle);
    part = std::clamp((part - 0.2f) / 0.6f, 0.f, 1.f);
    m.low = low, m.lowLoud = loud * std::max(0.f, std::cos(part * 1.5708f)), m.lowPitch = std::clamp(heard / loops[low].rpm, 0.3f, 3.f);
    if (high != low && part > 0) m.high = high, m.highLoud = loud * std::sin(part * 1.5708f), m.highPitch = std::clamp(heard / loops[high].rpm, 0.3f, 3.f);
    m.pull = s.rpm < e.idle * 1.25f ? 1 : std::clamp(0.08f + 1.1f * s.load, 0.f, 1.f);
    return m;
}

Extra extraOf(const State& s, const Engine& e, Map map, int stage) {
    Extra x;
    if (s.rpm < 60) return x;
    float revs = std::clamp(s.rpm / e.redline, 0.f, 1.f), size = std::max(e.turbo, stage >= 3 ? 0.8f : map == Map::Smoke ? 1.f : 0.f);
    if (map == Map::Smoke) x.coal = e.loud * (0.16f + 0.16f * revs + 0.5f * s.load * (0.5f + 0.5f * revs)), x.coalPitch = 0.62f + 0.75f * revs;
    x.spool = 0.3f * size * s.spool * s.spool * (map == Map::Smoke ? 1.35f : 1.f), x.spoolPitch = 0.45f + 0.75f * s.spool;
    return x;
}

float windOf(float speed) {
    speed = std::isfinite(speed) ? std::fabs(speed) : 0;
    float fast = std::clamp((speed - 40) / 180, 0.f, 1.f);
    return 0.55f * std::pow(fast, 1.5f);
}

static float ease(float x) { x = std::clamp(x, 0.f, 1.f); return x * x * (3 - 2 * x); }

float slipOf(float side, float forward) {
    side = std::isfinite(side) ? std::fabs(side) : 0, forward = std::isfinite(forward) ? std::fabs(forward) : 0;
    return std::clamp(std::max((side - 0.22f) / 0.7f, (forward - 0.8f) / 1.6f), 0.f, 1.f);
}

Tyres tyresOf(float speed, float slide, int sliding, float rain) {
    Tyres t;
    speed = std::isfinite(speed) ? std::fabs(speed) : 0, slide = std::isfinite(slide) ? std::clamp(slide, 0.f, 1.f) : 0, rain = std::isfinite(rain) ? std::clamp(rain, 0.f, 1.f) : 0;
    float fast = std::clamp(speed / 110, 0.f, 1.f), wet = std::clamp(rain * 2.5f, 0.f, 1.f);
    t.road = 0.5f * std::pow(fast, 1.3f) * (1 - 0.55f * wet), t.roadPitch = 0.75f + 0.5f * fast;
    t.wet = wet * (0.75f * std::pow(fast, 0.9f)), t.wetPitch = 0.8f + 0.45f * fast;
    if (sliding > 0 && speed > 6 && slide > 0) {
        float load = std::clamp(speed / 32, 0.25f, 1.f) * std::min(1.f, 0.6f + 0.13f * (float)sliding), dry = 1 - 0.9f * wet;
        float light = ease((slide - 0.12f) / 0.3f), hard = ease((slide - 0.45f) / 0.45f);
        t.scrub = (0.1f * ease(slide / 0.25f) + 0.17f * hard) * load * (1 - 0.4f * wet);
        t.squeal = 0.15f * light * std::sqrt(1 - 0.75f * hard) * load * dry, t.squealPitch = 0.94f + 0.07f * fast + 0.05f * slide;
        t.howl = 0.2f * std::sqrt(hard) * load * dry, t.howlPitch = 0.95f + 0.08f * fast + 0.04f * hard;
        t.wet = std::min(1.f, t.wet + 0.5f * wet * slide * load);
    }
    return t;
}
}
