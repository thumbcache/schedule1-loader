#include "touch_core.hpp"
#include <algorithm>
#include <cmath>

namespace robbery::touch {
static constexpr float nearest = 1.05f, arm = 1.75f;

Found car(Spot eye, Spot way, const Box& box) {
    const float from[3] = {eye.x, eye.y, eye.z}, to[3] = {way.x, way.y, way.z};
    const float low[3] = {box.low.x, box.low.y, box.low.z}, high[3] = {box.high.x, box.high.y, box.high.z};
    float in = -1e9f, out = 1e9f;
    int face = -1;
    for (int i = 0; i < 3; i++) {
        if (!(high[i] > low[i])) return {};
        if (std::fabs(to[i]) < 1e-6f) {
            if (from[i] < low[i] || from[i] > high[i]) return {};
            continue;
        }
        float a = (low[i] - from[i]) / to[i], b = (high[i] - from[i]) / to[i];
        if (a > b) std::swap(a, b);
        if (a > in) in = a, face = i;
        out = std::min(out, b);
    }
    if (face < 0 || in < 0 || in > out || in > arm) return {};
    Found f;
    f.at = {eye.x + way.x * in, eye.y + way.y * in, eye.z + way.z * in};
    float gapX = std::max({low[0] - eye.x, eye.x - high[0], 0.f}), gapZ = std::max({low[2] - eye.z, eye.z - high[2], 0.f});
    if (std::hypot(gapX, gapZ) > nearest) return {};
    float size = high[2] - low[2], along = (f.at.z - low[2]) / size;
    if (face == 0 && along > 0.28f && along < 0.76f) f.part = AtDoor, f.out = {way.x > 0 ? -1.f : 1.f, 0, 0};
    else if ((face == 2 && way.z > 0) || (face == 1 && along < 0.2f && eye.z < low[2])) f.part = AtBoot, f.out = {0, 0, -1}, f.at.z = low[2];
    return f.part == None ? Found{} : f;
}

bool faces(Spot eye, Spot way, Spot target, const Rule& rule) {
    float x = target.x - eye.x, z = target.z - eye.z, away = std::hypot(x, z), flat = std::hypot(way.x, way.z);
    if (away > rule.reach || flat < 0.05f) return false;
    float ahead = (x * way.x + z * way.z) / flat, aside = std::fabs(x * way.z - z * way.x) / flat;
    if (away > 0.35f && (ahead <= 0 || aside > rule.wide)) return false;
    return std::fabs(eye.y + way.y / flat * std::max(ahead, 0.f) - target.y) <= rule.tall;
}
}
