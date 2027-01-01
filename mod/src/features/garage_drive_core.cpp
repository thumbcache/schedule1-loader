#include "garage_drive_core.hpp"
#include <algorithm>
#include <cmath>

namespace garage {
static constexpr float rad = 0.01745329f;

Event step(Visit& v, const Seen& s, float dt) {
    v.clock += dt;
    if (v.stage == Stage::Out) {
        if (s.driving && s.away > armReach) v.armed = true;
        if (!s.driving) v.armed = false;
        if (!v.armed || s.away > spotReach) return Event::None;
        v.armed = false;
        if (!s.allowed) return Event::Refuse;
        v.stage = Stage::Entering, v.clock = 0;
        return Event::Fade;
    }
    if (!s.driving) return v = {}, Event::Abort;
    if (v.stage == Stage::Entering && v.clock >= fadeFor) return v.stage = Stage::Inside, v.clock = 0, Event::Park;
    if (v.stage == Stage::Inside && s.close) return v.stage = Stage::Leaving, v.clock = 0, Event::Fade;
    if (v.stage == Stage::Leaving && v.clock >= fadeFor) return v = {}, Event::Release;
    return Event::None;
}

Shot shotOf(Work w) {
    switch (w) {
        case Work::Finish: return {48, 9, 4.2f, 0.75f};
        case Work::Wheels: return {72, 3, 3.6f, 0.5f};
        case Work::Tint: return {62, 9, 3.6f, 1};
        case Work::Engine:
        case Work::Ecu: return {14, 14, 4, 0.8f};
        case Work::Stash: return {162, 15, 4.2f, 0.8f};
        default: return {38, 11, 4.9f, 0.8f};
    }
}

static float around(float a) { return a - 360 * std::floor((a + 180) / 360); }

void turnShot(Shot& s, float yaw, float pitch, float zoom) {
    s.yaw = around(s.yaw + yaw);
    s.pitch = std::clamp(s.pitch + pitch, 1.f, 42.f);
    s.distance = std::clamp(s.distance + zoom, 2.9f, 5.6f);
}

void ease(Shot& now, const Shot& want, float dt) {
    float k = 1 - std::exp(-std::max(dt, 0.f) * 6);
    now.yaw = around(now.yaw + around(want.yaw - now.yaw) * k);
    now.pitch += (want.pitch - now.pitch) * k;
    now.distance += (want.distance - now.distance) * k;
    now.height += (want.height - now.height) * k;
}

Point eyeOf(Point m, float carYaw, const Shot& s) {
    float a = (carYaw + s.yaw) * rad, p = s.pitch * rad, flat = std::cos(p) * s.distance;
    return {m.x + std::sin(a) * flat, m.y + s.height + std::sin(p) * s.distance, m.z + std::cos(a) * flat};
}

Room shopRoom() { return {{5.39f, 0.1f, -10.21f}, 150, 4.74f, 6.26f, 5}; }

struct Local { float side, ahead; };
static Local toRoom(const Room& r, Point p) {
    float s = std::sin(r.yaw * rad), c = std::cos(r.yaw * rad), x = p.x - r.middle.x, z = p.z - r.middle.z;
    return {x * c - z * s, x * s + z * c};
}
bool insideRoom(const Room& r, Point p, float margin) {
    Local l = toRoom(r, p);
    return std::fabs(l.side) <= r.wide - margin && std::fabs(l.ahead) <= r.deep - margin && p.y >= r.middle.y && p.y <= r.middle.y + r.high;
}
Point holdIn(const Room& r, Point p, float margin) {
    Local l = toRoom(r, p);
    l.side = std::clamp(l.side, margin - r.wide, r.wide - margin), l.ahead = std::clamp(l.ahead, margin - r.deep, r.deep - margin);
    float s = std::sin(r.yaw * rad), c = std::cos(r.yaw * rad);
    return {r.middle.x + l.side * c + l.ahead * s, std::clamp(p.y, r.middle.y + 0.25f, r.middle.y + r.high - 0.4f), r.middle.z - l.side * s + l.ahead * c};
}

Car trialOf(const Car& own, int work, int level) {
    Car c = own;
    if (work < 0 || work > (int)Work::Tint || level < 0 || level >= (int)choices((Work)work).size()) return c;
    c.level[work] = level;
    return c;
}
}
