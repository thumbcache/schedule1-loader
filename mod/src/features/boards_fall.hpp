#pragma once
#include <algorithm>
#include <cmath>

namespace boards {
struct Fall {
    static constexpr float flat = 1.5707963f;
    float room = 1, high = 1, rush = 1.1f, spin = 0.25f;
    float drop = 0, speed = 0, lean = 0, away = 0;
    int bounces = 0;
    bool landed = false, still = false;
    float step(float dt) {
        if (still) return 0;
        away += rush * dt, rush *= std::exp(-dt * (landed ? 7.f : 0.3f));
        if (!landed) {
            speed += 9.81f * dt, drop += speed * dt, lean = std::min(lean + spin * dt, flat * 0.8f);
            if (drop < room) return 0;
            drop = room, landed = true, spin = std::max(spin, 0.6f);
            return std::min(speed / 6, 1.f);
        }
        spin += 1.5f * 9.81f / std::max(high, 0.15f) * std::sin(std::max(lean, 0.05f)) * dt, lean += spin * dt;
        if (lean < flat) return 0;
        float hit = std::min(spin * high / 7, 1.f);
        lean = flat, still = spin < 1.6f || ++bounces > 2, spin = still ? 0 : spin * -0.2f;
        return hit;
    }
};
}
