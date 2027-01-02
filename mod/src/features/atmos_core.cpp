#include "atmos_core.hpp"
#include <algorithm>
#include <cmath>

namespace atmos {
const std::vector<std::string>& levelNames() {
    static const std::vector<std::string> names{"Off, as the game has it", "Soft", "Strong"};
    return names;
}
float beamGain(Level l) { return l == Level::Strong ? 3.6f : l == Level::Soft ? 2.f : 1.f; }

static float bump(float hour, float from, float peakA, float peakB, float to) {
    if (hour < from) hour += 24;
    if (hour <= from || hour >= to) return 0;
    float v = hour < peakA ? (hour - from) / (peakA - from) : hour > peakB ? (to - hour) / (to - peakB) : 1;
    return v * v * (3 - 2 * v);
}
static float levelled(Level l) { return l == Level::Strong ? 1.f : l == Level::Soft ? 0.5f : 0.f; }

Layer ground(Level l, float hour, float damp, float roof) {
    float time = std::max(bump(hour, 20, 24, 30.5f, 34), 0.12f), wet = std::clamp(damp, 0.f, 1.f);
    return {levelled(l) * (0.05f + 0.4f * time * (0.55f + 0.45f * wet) + 0.12f * wet) * std::clamp(roof, 0.f, 1.f), 1.5f + 0.9f * time + 0.6f * wet, 0, 14, 0.25f};
}
Layer bank(Level l, float hour, float damp, float roof) {
    float time = bump(hour, 18, 21, 31, 35), wet = std::clamp(damp, 0.f, 1.f);
    return {levelled(l) * (0.02f + 0.1f * time + 0.08f * wet) * (0.4f + 0.6f * std::clamp(roof, 0.f, 1.f)), 9, 15, 42, 0.7f};
}
float ease(float now, float want, float rate, float dt) { return now + (want - now) * (1 - std::exp(-rate * std::clamp(dt, 0.f, 0.25f))); }

Loose looseOf(const std::string& name) {
    std::string n = name.substr(0, name.find('('));
    while (!n.empty() && (n.back() == ' ' || n.back() == '_')) n.pop_back();
    static const std::pair<const char*, Loose> known[] = {
        {"trafficcone", {2.6f, 0.15f, 0.7f}}, {"outdoor chair", {3.2f, 0.2f, 0.85f}}, {"Laundromat Chair", {4, 0.2f, 0.85f}}, {"Barber chair", {0, 0, 0}},
        {"GarbageBag01", {3.5f, 0.9f, 0.5f}}, {"whisky bottle", {0.7f, 0.1f, 0.3f}}, {"Bottle", {0.5f, 0.1f, 0.3f}}, {"Bin", {5, 0.3f, 0.8f}},
        {"Chair_Business", {6, 0.3f, 1}}, {"pointer road sign", {4, 0.3f, 0.9f}}};
    for (auto& [key, what] : known)
        if (n == key) return what;
    return {};
}

Kick kick(float dx, float dy, float dz, float vx, float vz, float mass) {
    float away = std::hypot(dx, dz), fast = std::hypot(vx, vz);
    if (mass <= 0 || away > 0.62f || fast < 0.8f || std::fabs(dy) > 1.3f) return {};
    if (away < 0.001f) dx = vx / fast, dz = vz / fast, away = 1;
    float toward = (dx * vx + dz * vz) / (away * fast);
    if (toward < 0.15f) return {};
    float push = std::min(fast, 7.f) * 1.15f * toward / std::sqrt(std::max(1.f, mass / 2.5f));
    return {(dx / away * 0.45f + vx / fast * 0.55f) * push, push * 0.32f, (dz / away * 0.45f + vz / fast * 0.55f) * push, true};
}

bool onLine(const float* from, const float* way, float range, const float* at, float radius, float* where) {
    float d[3], t = 0, gap = 0;
    for (int i = 0; i < 3; i++) d[i] = at[i] - from[i], t += d[i] * way[i];
    if (t < 0 || t > range) return false;
    for (int i = 0; i < 3; i++) { where[i] = from[i] + way[i] * t; gap += (at[i] - where[i]) * (at[i] - where[i]); }
    return gap <= radius * radius;
}
}
