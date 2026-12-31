#pragma once
#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace use {
constexpr float turnsToRadians = 0.01745329252f;

struct V {
    float x = 0, y = 0, z = 0;
    V operator+(V o) const { return {x + o.x, y + o.y, z + o.z}; }
    V operator-(V o) const { return {x - o.x, y - o.y, z - o.z}; }
    V operator-() const { return {-x, -y, -z}; }
    V operator*(float s) const { return {x * s, y * s, z * s}; }
};
struct Q {
    float x = 0, y = 0, z = 0, w = 1;
    Q operator*(Q b) const {
        return {w * b.x + x * b.w + y * b.z - z * b.y, w * b.y - x * b.z + y * b.w + z * b.x,
                w * b.z + x * b.y - y * b.x + z * b.w, w * b.w - x * b.x - y * b.y - z * b.z};
    }
};

inline float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(V a) { return std::sqrt(dot(a, a)); }
inline V unit(V a, V other = {0, 1, 0}) { float l = length(a); return l > 1e-9f ? a * (1 / l) : other; }
inline V mix(V a, V b, float t) { return a + (b - a) * t; }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline float clamp01(float t) { return std::clamp(t, 0.f, 1.f); }
inline float smooth(float t) { t = clamp01(t); return t * t * (3 - 2 * t); }
inline float ramp(float t, float from, float to) { return smooth((t - from) / (to - from)); }
inline float pulse(float t, float from, float peak, float to) { return t < peak ? ramp(t, from, peak) : 1 - ramp(t, peak, to); }

inline float during(float t, float in, float full, float fade, float out) { return ramp(t, in, full) * (1 - ramp(t, fade, out)); }

inline Q inverse(Q q) { return {-q.x, -q.y, -q.z, q.w}; }
inline Q unit(Q q) {
    float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return l > 1e-9f ? Q{q.x / l, q.y / l, q.z / l, q.w / l} : Q{};
}
inline float dot(Q a, Q b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
inline V turn(Q q, V v) {
    V u{q.x, q.y, q.z}, t = cross(u, v) * 2;
    return v + t * q.w + cross(u, t);
}
inline Q around(V axis, float degrees) {
    float h = degrees * turnsToRadians / 2, s = std::sin(h);
    V a = unit(axis);
    return {a.x * s, a.y * s, a.z * s, std::cos(h)};
}
inline Q euler(V degrees) { return around({0, 1, 0}, degrees.y) * around({1, 0, 0}, degrees.x) * around({0, 0, 1}, degrees.z); }
inline Q mix(Q a, Q b, float t) {
    float s = dot(a, b) < 0 ? -1.f : 1.f;
    return unit(Q{mix(a.x, b.x * s, t), mix(a.y, b.y * s, t), mix(a.z, b.z * s, t), mix(a.w, b.w * s, t)});
}

inline Q fromAxes(V x, V y, V z) {
    float t = x.x + y.y + z.z;
    if (t > 0) {
        float s = std::sqrt(t + 1) * 2;
        return unit(Q{(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, s / 4});
    }
    if (x.x > y.y && x.x > z.z) {
        float s = std::sqrt(1 + x.x - y.y - z.z) * 2;
        return unit(Q{s / 4, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s});
    }
    if (y.y > z.z) {
        float s = std::sqrt(1 + y.y - x.x - z.z) * 2;
        return unit(Q{(y.x + x.y) / s, s / 4, (z.y + y.z) / s, (z.x - x.z) / s});
    }
    float s = std::sqrt(1 + z.z - x.x - y.y) * 2;
    return unit(Q{(z.x + x.z) / s, (z.y + y.z) / s, s / 4, (x.y - y.x) / s});
}
inline Q yz(V along, V facing) {
    V y = unit(along), x = unit(cross(y, facing), {1, 0, 0});
    return fromAxes(x, y, cross(x, y));
}
inline float twistOf(Q q) { return std::remainder(2 * std::atan2(q.y, q.w), 6.2831853f) / turnsToRadians; }

struct Place { V at; Q facing; };
inline Place operator*(Place a, Place b) { return {a.at + turn(a.facing, b.at), a.facing * b.facing}; }
}
