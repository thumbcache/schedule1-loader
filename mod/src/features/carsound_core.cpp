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

std::vector<Shot> step(State& s, const Engine& e, const Input& in) {
    std::vector<Shot> out;
    float dt = std::clamp(in.dt, 0.f, 0.1f), speed = std::isfinite(in.speed) ? std::fabs(in.speed) : 0;
    if (!in.running) {
        s.rpm = toward(s.rpm, 0, 6, dt), s.load = toward(s.load, 0, 10, dt), s.bangs = 0, s.gear = 0, s.boost = 0, s.was = 0, s.ran = false, s.crank = 0, s.flare = 0;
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
    float idle = e.idle * (in.map == Map::Race ? 1.18f : 1.f);
    s.cut = std::max(0.f, s.cut - dt), s.shiftRest = std::max(0.f, s.shiftRest - dt), s.rest = std::max(0.f, s.rest - dt);
    float pops = e.pops * 0.35f;
    if (in.map == Map::Sport) pops = std::max(0.45f, e.pops * 0.8f);
    if (in.map == Map::Bangs) pops = 1;
    if (in.map == Map::Race) pops = 1.2f;
    bool turbo = e.turbo > 0 || in.stage >= 3;

    auto at = [&](int gear) { return e.redline * speed / gearTop(e, gear, in.top); };
    float up = e.redline * (0.5f + 0.44f * foot), down = e.redline * (0.24f + 0.3f * foot);
    if (s.shiftRest <= 0 && s.gear < e.gears - 1 && at(s.gear) > up) {
        s.gear++, s.cut = 0.16f, s.shiftRest = 0.45f;
        if (foot > 0.6f && pops >= 0.45f && chance(s) < pops) out.push_back({0.55f + 0.35f * std::min(pops, 1.f), 0.9f + 0.2f * chance(s)});
    } else if (s.shiftRest <= 0 && s.gear > 0 && at(s.gear) < down && at(s.gear - 1) < e.redline * 0.9f) {
        s.gear--, s.cut = 0.1f, s.shiftRest = 0.3f;
    }

    float want = std::max(at(s.gear), idle);
    if (s.gear == 0) want = std::max(want, idle + foot * (e.redline * 0.42f - idle) * std::clamp(1 - speed / (gearTop(e, 0, in.top) * 0.45f), 0.f, 1.f));
    want = std::max(want, idle * (1 + 0.9f * s.flare));
    want = std::min(want, e.redline * 1.02f);
    s.rpm = toward(s.rpm, want, s.cut > 0 ? 15.f : want > s.rpm ? 9.f : s.gear == 0 && foot < 0.1f ? 3.6f : 7.f, dt);
    s.drift = toward(s.drift, chance(s) * 2 - 1, 7, dt), s.flutter = s.drift * (s.rpm < idle * 1.3f ? 0.03f : 0.007f);
    float pull = s.cut > 0 ? 0 : foot;
    s.load = toward(s.load, pull, 14, dt);

    bool high = s.rpm > e.redline * 0.42f;
    if (foot > 0.5f && high) s.was = std::min(1.f, s.was + dt * 2.5f), s.boost = std::min(1.f, s.boost + dt * 1.4f);
    else if (foot < 0.15f) {
        if (s.was > 0.3f && high && s.rest <= 0) {
            if (pops > 0.1f) s.bangs = (int)std::lround((2 + 7 * chance(s)) * pops), s.nextBang = 0.05f, s.rest = 1.2f;
            if (turbo && s.boost > 0.4f) out.push_back({0.5f * std::max(e.turbo, 0.7f), 0.95f + 0.1f * chance(s), true});
        }
        s.was = 0, s.boost = 0;
    }
    if (foot > 0.3f || s.rpm < e.redline * 0.26f) s.bangs = 0;
    if (s.bangs > 0 && (s.nextBang -= dt) <= 0) {
        float hard = in.map >= Map::Bangs ? 0.75f : 0.4f;
        out.push_back({std::min(1.f, hard * (0.55f + 0.7f * chance(s))), 0.8f + 0.45f * chance(s)});
        s.bangs--, s.nextBang = 0.05f + 0.2f * chance(s) * chance(s) + (chance(s) < 0.2f ? 0.16f : 0.f);
    }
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

float windOf(float speed) {
    speed = std::isfinite(speed) ? std::fabs(speed) : 0;
    float fast = std::clamp((speed - 40) / 180, 0.f, 1.f);
    return 0.55f * std::pow(fast, 1.5f);
}

Tyres tyresOf(float speed, float slide, int sliding, float rain) {
    Tyres t;
    speed = std::isfinite(speed) ? std::fabs(speed) : 0, slide = std::isfinite(slide) ? std::clamp(slide, 0.f, 1.f) : 0, rain = std::isfinite(rain) ? std::clamp(rain, 0.f, 1.f) : 0;
    float fast = std::clamp(speed / 110, 0.f, 1.f), wet = std::clamp(rain * 2.5f, 0.f, 1.f);
    t.road = 0.5f * std::pow(fast, 1.3f) * (1 - 0.55f * wet), t.roadPitch = 0.75f + 0.5f * fast;
    t.wet = wet * (0.75f * std::pow(fast, 0.9f)), t.wetPitch = 0.8f + 0.45f * fast;
    if (sliding > 0 && speed > 6) {
        float grip = std::clamp(0.35f + 0.65f * slide, 0.f, 1.f) * std::min(1.f, 0.55f + 0.15f * (float)sliding) * std::clamp(speed / 30, 0.3f, 1.f);
        t.squeal = 0.85f * grip * (1 - 0.85f * wet), t.squealPitch = 0.86f + 0.1f * fast + 0.14f * slide;
        t.scrub = 0.5f * grip * (1 - 0.3f * wet), t.wet = std::min(1.f, t.wet + 0.45f * wet * grip);
    }
    return t;
}
}
