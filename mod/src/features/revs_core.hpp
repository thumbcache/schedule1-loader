#pragma once
#include <algorithm>
#include <cmath>

namespace revs {
struct Pedals { bool gas = false, brake = false; float speed = 0, turbine = 0, dt = 0; };
struct Hold {
    bool held = false, parked = false;
    float foot = 0, heat = 0, launch = 0, still = 0, power = 0;
    float throttle = 0;
};

inline void step(Hold& h, const Pedals& p) {
    float dt = std::clamp(p.dt, 0.f, 0.1f), speed = std::isfinite(p.speed) ? p.speed : 0, revs = std::clamp(p.turbine, 0.f, 1.f);
    bool was = h.held;
    if (!p.brake) h.held = false;
    else if (p.gas) h.held = true;
    float want = p.gas ? 1.f : 0.f;
    h.foot += std::clamp(want - h.foot, -9 * dt, 6 * dt);
    h.parked = h.held && std::fabs(speed) < 7;
    h.throttle = !h.held || h.parked ? 0.f : speed > 0 ? -1.f : 1.f;
    bool burning = h.parked && h.foot > 0.85f && revs > 0.72f;
    h.heat = std::clamp(h.heat + (burning ? dt / 0.9f : -dt / 0.7f), 0.f, 1.f);
    if (was && !h.held && p.gas && std::fabs(speed) < 9) h.launch = 1.9f, h.power = 0.35f + 0.65f * revs;
    else if (!h.held && p.gas && h.still > 0.3f && std::fabs(speed) < 9 && h.launch <= 0) h.launch = 0.9f, h.power = 0.4f;
    h.still = std::fabs(speed) < 1.5f && !p.gas ? h.still + dt : 0;
    h.launch = p.gas && !p.brake && std::fabs(speed) < 70 ? std::max(0.f, h.launch - dt) : 0;
}

inline float rubberOf(const Hold& h) { return std::clamp(std::max(h.heat > 0.35f ? (h.heat - 0.35f) / 0.65f * 0.8f : 0.f, h.power * std::min(1.f, h.launch / 0.5f)), 0.f, 1.f); }
}
