#pragma once
#include <algorithm>
#include <cmath>

namespace toss {
struct P { float x = 0, y = 0, z = 0; };
inline P operator+(P a, P b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline P operator-(P a, P b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline P operator*(P a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(P a, P b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(P a) { return std::sqrt(dot(a, a)); }

struct Flight {
    P at, speed;
    float turn = 0, spin = 620, age = 0;
    bool resting = false;
    P next(float dt) const { return at + speed * dt + P{0, -4.9f * dt * dt, 0}; }
    void free(float dt) { at = next(dt), speed.y -= 9.8f * dt, turn += spin * dt, age += dt; }
    bool breaks(P normal, bool glass) const { return glass && -dot(speed, normal) > 2.2f; }
    void bounce(P point, P normal) {
        float in = dot(speed, normal);
        speed = (speed - normal * in) * 0.62f - normal * (in * 0.34f);
        at = point + normal * 0.03f, spin *= 0.5f;
        if (length(speed) < 0.7f && normal.y > 0.6f) resting = true, speed = {}, spin = 0;
    }
};
inline Flight thrown(P eye, P ahead, P right) { return {eye + ahead * 0.5f + right * 0.16f + P{0, -0.08f, 0}, ahead * 9.5f + P{0, 1.9f, 0}}; }
}
