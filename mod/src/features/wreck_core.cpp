#include "wreck_core.hpp"
#include <algorithm>
#include <cmath>

namespace wreck {
Blow blowOf(const Hit& h) {
    float hard = std::clamp((h.change - 2.5f) / 14, 0.f, 1.f);
    return {h.at, use::unit(h.way), 0.2f + 0.45f * hard, 0.02f + 0.2f * hard};
}

Told take(State& s, const Hit& h, float dice) {
    Told t;
    if (!std::isfinite(h.change) || h.change < 4) return t;
    float before = s.engine;
    bool front = h.at.z > h.half.z * 0.55f, side = std::fabs(h.at.x) > h.half.x * 0.7f && std::fabs(h.way.x) > 0.6f;
    if (front) s.engine = std::min(1.f, s.engine + (h.change - 4) * 0.035f);
    else s.engine = std::min(1.f, s.engine + (h.change - 4) * 0.008f);
    t.steam = before < steamFrom && s.engine >= steamFrom, t.smoke = before < smokeFrom && s.engine >= smokeFrom;
    int wheel = (h.at.z < 0 ? 2 : 0) + (h.at.x > 0 ? 1 : 0);
    if (h.change > 9 && h.at.y < h.half.y * 0.3f && std::fabs(h.at.z) > h.half.z * 0.35f && dice < (h.change - 9) * 0.07f && !s.flat[wheel]) s.flat[wheel] = true, t.burst = wheel;
    int door = h.at.x > 0;
    if (side && h.change > 11 && std::fabs(h.at.z) < h.half.z * 0.5f && !s.ajar[door]) s.ajar[door] = true, t.door = door;
    return t;
}

int bend(cardoor::Shape& s, const std::vector<Blow>& blows) {
    int moved = 0;
    for (auto& c : s.corners) {
        V push{}, n = c.normal;
        for (auto& b : blows) {
            V d = c.at - b.at;
            float r2 = b.radius * b.radius, away = dot(d, d) / r2;
            if (away >= 1 || b.radius <= 0) continue;
            float fade = (1 - away) * (1 - away), depth = std::min(b.depth, b.radius * 0.45f);
            push = push + b.way * (depth * fade);
            V slope = d * (-4 * depth * (1 - away) / r2);
            n = n - slope * (dot(n, b.way) / std::max(0.25f, 1 + dot(slope, b.way)));
        }
        float size = std::sqrt(dot(push, push));
        if (size <= 0) continue;
        if (size > 0.28f) push = push * (0.28f / size);
        c.at = c.at + push, moved++;
        if (float l = std::sqrt(dot(n, n)); l > 1e-4f) c.normal = n * (1 / l);
    }
    return moved;
}

Pull pullOf(const State& s, float speed) {
    Pull p;
    float quick = std::clamp(std::fabs(speed) / 12, 0.f, 1.f);
    for (int i = 0; i < 4; i++)
        if (s.flat[i]) p.yaw += (i % 2 ? 1 : -1) * (i < 2 ? 0.55f : 0.25f) * quick, p.slow += 1.1f * quick;
    if (s.engine > smokeFrom) p.slow += (s.engine - smokeFrom) / (1 - smokeFrom) * 3.2f * std::clamp((std::fabs(speed) - 8) / 8, 0.f, 1.f);
    return p;
}

int wheelNear(V at, const V* wheels, int count, float reach) {
    int best = -1;
    for (int i = 0; i < count; i++)
        if (float d = use::length(at - wheels[i]); d < reach) reach = d, best = i;
    return best;
}
}
