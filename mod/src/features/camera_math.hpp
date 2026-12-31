#pragma once
#include "use_math.hpp"

namespace camera {
using use::Q;
using use::V;

inline float toward(float from, float to, float rate, float dt) { return to + (from - to) * std::exp(-rate * dt); }
inline Q looking(V ahead) {
    V z = use::unit(ahead, {0, 0, 1}), x = use::unit(use::cross({0, 1, 0}, z), {1, 0, 0});
    return use::fromAxes(x, use::cross(z, x), z);
}
inline V ahead(Q q) { return use::turn(q, {0, 0, 1}); }

struct Shoulder {
    static constexpr float radius = 0.17f, nearest = 3.5f, farthest = 120, aside = 0.44f, above = 0.12f;
    float side = 1, reach = 0, focus = 20, blend = 0;

    template <class Cast> use::Place step(use::Place eye, float wantedSide, float distance, float hit, bool on, float dt, Cast&& cast) {
        blend = std::clamp(blend + (on ? dt : -dt) / 0.28f, 0.f, 1.f);
        side = toward(side, wantedSide, 9, dt);
        focus = std::exp(toward(std::log(focus), std::log(std::clamp(hit, nearest, farthest)), 14, dt));
        V up{0, 1, 0}, forward = ahead(eye.facing), right = use::unit(use::turn(eye.facing, {1, 0, 0}), {1, 0, 0});
        float high = cast(eye.at, up, above);
        V pivot = eye.at + up * high;
        float out = cast(pivot, right * (side < 0 ? -1.f : 1.f), std::abs(side) * aside);
        pivot = pivot + right * (side < 0 ? -out : out);
        float room = cast(pivot, forward * -1, distance);
        reach = room < reach ? room : toward(reach, room, 5, dt);
        V at = pivot - forward * reach;
        Q facing = looking(eye.at + forward * focus - at);
        float t = use::smooth(blend);
        return {use::mix(eye.at, at, t), use::mix(eye.facing, facing, t)};
    }
    void rest() { *this = {side, 0, 20, 0}; }
};

struct FreeLook {
    float yaw = 0, pitch = 0, idle = 0;
    void step(float x, float y, bool moving, bool returns, float dt) {
        bool still = std::abs(x) + std::abs(y) < 0.01f;
        idle = still ? idle + dt : 0;
        yaw = std::clamp(yaw + x, -155.f, 155.f);
        pitch = std::clamp(pitch - y, -55.f, 60.f);
        if (returns && moving && idle > 1.6f) yaw = toward(yaw, 0, 3, dt), pitch = toward(pitch, 0, 3, dt);
    }
    Q turn() const { return use::euler({pitch, yaw, 0}); }
    V move() const {
        float side = std::clamp(std::abs(yaw) - 60, 0.f, 95.f) / 95;
        return {(yaw > 0 ? 0.10f : -0.10f) * side, 0, 0.05f * side};
    }
};

struct Lens {
    float shown = 0;
    float step(float wanted, float dt) { return shown = shown < 1 ? wanted : std::abs(shown - wanted) < 0.02f ? wanted : toward(shown, wanted, 7, dt); }
};

inline float tangent(float degrees) { return std::tan(degrees * use::turnsToRadians / 2); }
inline float heldScale(float lens, float foot, float held) {
    if (lens < 5 || foot < 5 || held < 5) return 1;
    float wanted = held * std::min(1.f, lens / foot);
    return std::clamp(tangent(lens) / tangent(wanted), 0.4f, 2.5f);
}
}
