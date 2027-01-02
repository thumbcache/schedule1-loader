#include "heli_core.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace heli {
static constexpr float pi = 3.14159265f;
static float flat(P a, P b) { return std::hypot(a.x - b.x, a.z - b.z); }
static float wrap(float a) { return std::remainder(a, 2 * pi); }

bool Alarm::step(int level, float dt) {
    wait = std::max(0.f, wait - dt);
    heat = level >= 4 ? heat + dt * 6 : level == 3 ? heat + dt : 0;
    if (heat < 25 || wait > 0) return false;
    heat = 0, wait = pause;
    return true;
}

Flight start(P focus, float angle, float ground) {
    Flight f;
    f.stage = Stage::Coming;
    f.at = {focus.x + std::sin(angle) * 340, std::max(ground, focus.y) + 75, focus.z + std::cos(angle) * 340};
    f.yaw = wrap(angle + pi), f.turn = angle;
    f.speed = {std::sin(f.yaw) * 30, 0, std::cos(f.yaw) * 30};
    return f;
}

static P aimOf(Flight& f, const Goal& g, float dt) {
    if (f.stage == Stage::Leaving) return {f.at.x + std::sin(f.turn) * 200, std::max(g.roof + clear, g.focus.y + 80), f.at.z + std::cos(f.turn) * 200};
    float away = flat(f.at, g.focus);
    if (away < round * 2.2f) f.stage = Stage::Circling;
    if (away > round * 4) f.stage = Stage::Coming;
    if (f.stage == Stage::Coming) f.turn = std::atan2(f.at.x - g.focus.x, f.at.z - g.focus.z);
    else f.turn = wrap(f.turn + 0.28f * dt);
    return {g.focus.x + std::sin(f.turn) * round, std::max(g.roof + clear, g.focus.y + above), g.focus.z + std::cos(f.turn) * round};
}

static void lean(Flight& f, float ax, float az, float dt) {
    float s = std::sin(f.yaw), c = std::cos(f.yaw), ahead = ax * s + az * c, side = ax * c - az * s, ease = 1 - std::exp(-dt * 2.5f);
    float cruise = (f.speed.x * s + f.speed.z * c) * 0.006f;
    f.pitch += (std::clamp(ahead * 0.035f + cruise, -0.32f, 0.32f) - f.pitch) * ease;
    f.roll += (std::clamp(side * 0.05f, -0.42f, 0.42f) - f.roll) * ease;
}

void fly(Flight& f, const Goal& g, float dt) {
    if (f.stage == Stage::Off || dt <= 0) return;
    dt = std::min(dt, 0.1f);
    f.clock += dt, f.calm = g.wanted ? 0 : f.calm + dt;
    if (f.stage != Stage::Leaving && (f.calm > 6 || f.clock > longest)) f.stage = Stage::Leaving, f.turn = f.yaw;
    if (f.stage == Stage::Leaving && g.watcher > 320) return void(f.stage = Stage::Off);
    P aim = aimOf(f, g, dt);
    float dx = aim.x - f.at.x, dz = aim.z - f.at.z, far_ = std::hypot(dx, dz), most = std::min(40.f, far_ * 0.55f);
    float wx = far_ > 0.01f ? dx / far_ * most : 0, wz = far_ > 0.01f ? dz / far_ * most : 0;
    float ax = (wx - f.speed.x) * 1.4f, az = (wz - f.speed.z) * 1.4f, size = std::hypot(ax, az);
    if (size > 8) ax *= 8 / size, az *= 8 / size;
    f.speed.x += ax * dt, f.speed.z += az * dt;
    float climb = std::clamp((aim.y - f.at.y) * 0.8f, -6.f, 11.f);
    f.speed.y += std::clamp(climb - f.speed.y, -9 * dt, 9 * dt);
    f.at = {f.at.x + f.speed.x * dt, f.at.y + f.speed.y * dt, f.at.z + f.speed.z * dt};
    bool quick = std::hypot(f.speed.x, f.speed.z) > 13 || f.stage == Stage::Leaving;
    float want = quick ? std::atan2(f.speed.x, f.speed.z) : std::atan2(g.focus.x - f.at.x, g.focus.z - f.at.z) - 0.9f;
    f.yaw = wrap(f.yaw + std::clamp(wrap(want - f.yaw), -0.85f * dt, 0.85f * dt));
    lean(f, ax, az, dt);
}

void follow(Flight& f, const Flight& told, float age, float dt) {
    if (f.stage == Stage::Off || flat(f.at, told.at) > 60) return void(f = told);
    float ease = 1 - std::exp(-dt * 2), ahead = std::min(age, 2.f);
    P want{told.at.x + told.speed.x * ahead, told.at.y + told.speed.y * ahead, told.at.z + told.speed.z * ahead};
    P was = f.speed;
    f.stage = told.stage;
    f.speed = {was.x + (told.speed.x - was.x) * ease, was.y + (told.speed.y - was.y) * ease, was.z + (told.speed.z - was.z) * ease};
    f.at = {f.at.x + f.speed.x * dt + (want.x - f.at.x) * ease, f.at.y + f.speed.y * dt + (want.y - f.at.y) * ease, f.at.z + f.speed.z * dt + (want.z - f.at.z) * ease};
    f.yaw = wrap(f.yaw + wrap(told.yaw - f.yaw) * ease);
    f.pitch += (told.pitch - f.pitch) * ease, f.roll += (told.roll - f.roll) * ease;
    f.clock += dt;
}

P lampAt(P focus, bool seen, float clock) {
    if (seen) return {focus.x + std::sin(clock * 1.7f) * 0.5f, focus.y, focus.z + std::cos(clock * 1.3f) * 0.5f};
    float wide = 5 + 4 * std::sin(clock * 0.37f);
    return {focus.x + std::sin(clock * 0.8f) * wide, focus.y, focus.z + std::cos(clock * 0.63f) * wide};
}

std::string pack(const Told& t) {
    char text[256];
    const Flight& f = t.flight;
    snprintf(text, sizeof text, "1;%s;%d;%.1f;%.1f;%.1f;%.1f;%.1f;%.1f;%.2f;%.2f;%.2f;%.1f;%.1f;%.1f", t.who.c_str(), (int)f.stage, f.at.x, f.at.y, f.at.z, f.speed.x, f.speed.y, f.speed.z, f.yaw, f.pitch, f.roll, t.focus.x, t.focus.y, t.focus.z);
    return text;
}

bool unpack(const std::string& text, Told& t) {
    Told r;
    char who[40] = {};
    int stage = 0, used = 0;
    Flight& f = r.flight;
    if (text.size() > 250 || sscanf(text.c_str(), "1;%39[0-9A-Za-z];%d;%f;%f;%f;%f;%f;%f;%f;%f;%f;%f;%f;%f%n", who, &stage, &f.at.x, &f.at.y, &f.at.z, &f.speed.x, &f.speed.y, &f.speed.z, &f.yaw, &f.pitch, &f.roll, &r.focus.x, &r.focus.y, &r.focus.z, &used) != 14 || used != (int)text.size()) return false;
    if (stage < 0 || stage > (int)Stage::Leaving) return false;
    for (float v : {f.at.x, f.at.y, f.at.z, f.speed.x, f.speed.y, f.speed.z, f.yaw, f.pitch, f.roll, r.focus.x, r.focus.y, r.focus.z})
        if (!std::isfinite(v) || std::fabs(v) > 5000) return false;
    r.who = who, f.stage = (Stage)stage;
    return t = r, true;
}
}
