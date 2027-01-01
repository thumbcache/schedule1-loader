#include "damage_core.hpp"
#include <algorithm>
#include <cmath>

namespace damage {
Box boxOf(const float* p, size_t count) {
    Box b;
    for (int a = 0; a < 3; a++) b.lo[a] = b.hi[a] = count ? p[a] : 0;
    for (size_t i = 0; i < count; i++)
        for (int a = 0; a < 3; a++) b.lo[a] = std::min(b.lo[a], p[i * 3 + a]), b.hi[a] = std::max(b.hi[a], p[i * 3 + a]);
    return b;
}

static float roll(unsigned& state) {
    state = state * 1664525u + 1013904223u;
    return (state >> 8 & 0xFFFF) / 65535.f;
}

std::vector<Dent> dentsOf(int seed, int stage) {
    static const int counts[] = {0, 5, 12, 22};
    unsigned state = 7919u * (unsigned)(seed + 1);
    for (int i = 0; i < 4; i++) roll(state);
    std::vector<Dent> out;
    for (int i = 0; i < counts[std::clamp(stage, 0, 3)]; i++) {
        Dent d;
        d.axis = roll(state) < 0.4f ? 2 : 0;
        d.side = roll(state) < (d.axis == 2 ? 0.7f : 0.5f) ? 1.f : -1.f;
        d.u = 0.12f + 0.76f * roll(state);
        d.v = 0.25f + 0.35f * roll(state);
        d.radius = 0.1f + 0.2f * roll(state) * roll(state) + 0.05f * roll(state);
        d.depth = d.radius * (0.22f + 0.2f * roll(state));
        out.push_back(d);
    }
    return out;
}

static void tilt(float* n, int axis, const float* slope) {
    float along = n[axis], low = std::max(0.2f, 1 + slope[axis]);
    for (int a = 0; a < 3; a++) n[a] -= slope[a] * along / low;
    float length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (length > 1e-4f)
        for (int a = 0; a < 3; a++) n[a] /= length;
}

int press(float* p, float* normals, size_t count, const Box& box, const std::vector<Dent>& dents) {
    int moved = 0;
    for (size_t i = 0; i < count; i++) {
        float* v = p + i * 3;
        float push[3] = {}, slopes[3][3] = {};
        for (auto& d : dents) {
            int other = d.axis == 0 ? 2 : 0;
            float edge = d.side > 0 ? box.hi[d.axis] : box.lo[d.axis];
            float inside = (edge - v[d.axis]) * d.side;
            float du = v[other] - (box.lo[other] + d.u * (box.hi[other] - box.lo[other]));
            float dv = v[1] - (box.lo[1] + d.v * (box.hi[1] - box.lo[1]));
            float square = d.radius * d.radius, away = (du * du + dv * dv) / square;
            if (away >= 1 || inside > 0.7f) continue;
            float fade = std::min(1.f, (0.7f - inside) / 0.3f), size = -d.side * d.depth * fade;
            push[d.axis] += size * (1 - away) * (1 - away);
            slopes[d.axis][other] += size * -4 * (1 - away) * du / square;
            slopes[d.axis][1] += size * -4 * (1 - away) * dv / square;
        }
        if (push[0] == 0 && push[2] == 0) continue;
        for (int a : {0, 2}) {
            v[a] += std::clamp(push[a], -0.09f, 0.09f);
            if (normals && push[a] != 0) tilt(normals + i * 3, a, slopes[a]);
        }
        moved++;
    }
    return moved;
}

float felt(float along, float mine, float other) {
    float share = other <= 0 ? 1 : other / (other + std::max(mine, 1.f));
    return std::isfinite(along) ? std::fabs(along) * share : 0;
}
}
