#include "use_clips.hpp"

namespace use {
struct Inside { float floor, top, low, high; };

static Inside insideOf(Model vessel) {
    switch (vessel) {
    case WineGlass: return {0.0960f, 0.1880f, 0.012f, 0.0325f};
    case Bong: return {0.0045f, 0.0850f, 0.0390f, 0.0215f};
    case ShotGlass: return {0.0120f, 0.0570f, 0.0168f, 0.0222f};
    case Bottle: return {0.0060f, 0.1900f, 0.0285f, 0.0285f};
    case Liquor: return {0.0060f, 0.1950f, 0.0372f, 0.0372f};
    default: return {0.0116f, 0.0830f, 0.0312f, 0.0368f};
    }
}

static float radiusAt(Model vessel, const Inside& in, float y) {
    float u = clamp01((y - in.floor) / (in.top - in.floor));
    if (vessel == WineGlass) return u < 0.42f ? mix(0.008f, 0.0355f, std::sqrt(u / 0.42f)) : mix(0.0355f, 0.0310f, (u - 0.42f) / 0.58f);
    if (vessel == Bottle && y > 0.128f) return std::max(0.0098f, 0.0285f - (y - 0.128f) * 0.62f);
    if (vessel == Liquor && y > 0.158f) return std::max(0.0108f, 0.0372f - (y - 0.158f) * 0.95f);
    return mix(in.low, in.high, u);
}

static float wall(Model vessel, const Inside& in, float slope, float middle) {
    float y = middle;
    for (int i = 0; i < 6; i++) y = std::clamp(middle + slope * radiusAt(vessel, in, y), in.floor, in.top);
    return y;
}

void liquidShape(const Liquid& l, V* out) {
    Inside in = insideOf(l.vessel);
    V up = turn(inverse(l.place.facing), unit(l.up));
    float side = std::hypot(up.x, up.z), steep = std::min(side / std::max(up.y, 0.12f), 6.f), away = std::atan2(up.z, up.x);
    float low = in.floor - 0.3f, high = in.top + 0.3f, want = mix(in.floor, in.top, clamp01(l.level));
    auto slopeAt = [&](int s) { return -steep * std::cos(6.2831853f * s / liquidColumns - away); };
    for (int i = 0; i < 24; i++) {
        float middle = (low + high) / 2, sum = 0;
        for (int s = 0; s < liquidColumns; s++) sum += wall(l.vessel, in, slopeAt(s), middle);
        (sum / liquidColumns < want ? low : high) = middle;
    }
    float middle = (low + high) / 2, sum = 0;
    for (int s = 0; s < liquidColumns; s++) {
        float a = 6.2831853f * s / liquidColumns, top = wall(l.vessel, in, slopeAt(s), middle);
        sum += top;
        for (int r = 0; r <= liquidRows; r++) {
            float y = mix(in.floor, top, float(r) / liquidRows), wide = radiusAt(l.vessel, in, y);
            out[s * (liquidRows + 1) + r] = {std::cos(a) * wide, y, std::sin(a) * wide};
        }
    }
    out[liquidVertices - 1] = {0, std::clamp(middle, in.floor, sum / liquidColumns), 0};
}

void liquidTriangles(int* out) {
    auto at = [](int s, int r) { return s % liquidColumns * (liquidRows + 1) + r; };
    for (int s = 0; s < liquidColumns; s++) {
        for (int r = 0; r < liquidRows; r++)
            for (int v : {at(s, r), at(s, r + 1), at(s + 1, r + 1), at(s, r), at(s + 1, r + 1), at(s + 1, r)}) *out++ = v;
        for (int v : {at(s, liquidRows), liquidVertices - 1, at(s + 1, liquidRows)}) *out++ = v;
    }
}
}
