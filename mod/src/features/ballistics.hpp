#pragma once
#include "gunplay_math.hpp"
#include <algorithm>
#include <cmath>
#include <string>

namespace feel {
struct Load { float speed, zero, range; };
inline Load loadOf(const std::string& ammo) {
    if (ammo == "shell") return {150, 12, 45};
    if (ammo == "rifle") return {330, 40, 200};
    if (ammo == "sniper") return {520, 80, 350};
    return {170, 18, 90};
}

struct Scatter {
    float steady = 0.2f, hip = 2, heat = 0;
    static Scatter of(float least, float most, bool pellets) {
        Scatter s;
        if (pellets) s.steady = least * 0.35f, s.hip = most * 0.4f;
        else s.steady = std::clamp(least * 0.06f, 0.02f, 0.4f), s.hip = std::clamp(most * 0.13f, 1.f, 3.4f);
        return s;
    }
    void shot(bool pellets) { heat = std::min(heat + (pellets ? 0.05f : 0.14f), 1.f); }
    void rest(float dt) { heat *= std::exp(-4.5f * dt); }
    float now(float ads, float speed, bool grounded, bool crouched) const {
        float moving = std::min(speed / 3.25f, 2.f) * (grounded ? 1 : 0) + (grounded ? 0 : 2.f);
        float loose = hip * (1 + 0.45f * moving) * (crouched ? 0.75f : 1), tight = steady * (1 + 0.6f * moving);
        return loose + (tight - loose) * ads + hip * heat * (1 - 0.8f * ads);
    }
};

inline constexpr float gravity = 9.81f;
inline float riseFor(const Load& l) { return gravity * l.zero / (2 * l.speed * l.speed); }
inline float dropAt(const Load& l, float along) { return along * riseFor(l) - gravity * along * along / (2 * l.speed * l.speed); }
inline float gapOf(float spread, float fov, float height) { return std::tan(spread * 0.01745329f) / std::tan(std::clamp(fov, 5.f, 150.f) * 0.00872665f) * height / 2; }

inline V swing(V from, V to, V way) {
    V axis{from.y * to.z - from.z * to.y, from.z * to.x - from.x * to.z, from.x * to.y - from.y * to.x};
    float along = from.x * to.x + from.y * to.y + from.z * to.z;
    if (along < -0.99f) return to;
    V across{axis.y * way.z - axis.z * way.y, axis.z * way.x - axis.x * way.z, axis.x * way.y - axis.y * way.x};
    return way * along + across + axis * ((axis.x * way.x + axis.y * way.y + axis.z * way.z) / (1 + along));
}

template <class Cast> V landing(const Load& l, V from, V ahead, Cast&& cast) {
    float flat = std::max(std::sqrt(ahead.x * ahead.x + ahead.z * ahead.z), 0.f);
    V last = from;
    float step = std::max(5.f, l.range / 30);
    for (float along = step; along < l.range + step; along += step) {
        float at = std::min(along, l.range);
        V next = from + ahead * at + V{0, dropAt(l, at) * flat, 0};
        V hit;
        if (cast(last, next, hit)) return hit;
        last = next;
    }
    return last;
}
}
