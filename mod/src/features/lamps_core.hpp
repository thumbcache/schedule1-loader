#pragma once
#include <algorithm>
#include <cmath>

namespace lamps {
struct P { float x = 0, y = 0, z = 0; };
inline float dot(P a, P b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

inline float struck(P from, P way, float range, P lamp, float radius) {
    P to{lamp.x - from.x, lamp.y - from.y, lamp.z - from.z};
    float along = dot(to, way);
    if (along < 0 || along > range + radius) return -1;
    return dot(to, to) - along * along <= radius * radius ? along : -1;
}

inline float fallen(float seconds) {
    float t = std::clamp(seconds / 1.5f, 0.f, 1.f), lean = t * t * (0.35f + 0.65f * t) * 87;
    if (seconds <= 1.5f) return lean;
    float after = seconds - 1.5f;
    return 87 - std::exp(-after * 5) * std::fabs(std::sin(after * 11)) * 3.5f;
}

inline bool knocksDown(float mass, float speed) { return mass > 300 && speed > 7.5f; }
inline bool mended(int since, int now, float away) { return now - since >= 2 * 1440 && away > 45; }
}
