#include "spew_core.hpp"

namespace spew {
float muchAt(float t) { return use::during(t, 1.2f, 1.32f, 1.75f, 2.1f) + 0.8f * use::during(t, 2.5f, 2.6f, 2.95f, 3.3f) + 0.35f * use::during(t, 3.85f, 3.92f, 4.05f, 4.25f); }

void Flow::pour(V mouth, V way, float much, float dt) {
    if (much <= 0.01f) return;
    V side = use::unit(use::cross({0, 1, 0}, way), {1, 0, 0}), up = use::cross(way, side);
    owed += much * 190 * std::min(dt, 0.05f);
    for (; owed >= 1; owed -= 1) {
        if (drops.size() >= mostDrops) drops.erase(drops.begin());
        Drop d;
        float loose = dice() < 0.78f ? 0.06f : 0.24f;
        d.kind = dice() < 0.12f, d.size = d.kind ? range(0.005f, 0.011f) : range(0.008f, 0.019f) * (0.7f + 0.3f * much);
        d.speed = way * range(1.5f, 2.1f) * (0.75f + 0.25f * much) + side * range(-loose, loose) * 2 + up * range(-loose, loose) * 2;
        float ahead = dice() * std::min(dt, 0.05f);
        d.at = mouth + side * range(-0.014f, 0.014f) + d.speed * ahead;
        drops.push_back(d);
    }
}

void Flow::land(const Drop& d, V at, V normal) {
    for (auto& s : splats)
        if (s.kind == d.kind && !d.kind && use::length(s.at - at) < s.size * 0.55f && use::dot(s.normal, normal) > 0.9f) return void(s.want = std::min(0.17f, std::sqrt(s.want * s.want + d.size * d.size * 1.6f)));
    if (splats.size() >= mostSplats) splats.erase(splats.begin());
    splats.push_back({at, normal, d.size, d.kind ? d.size * 1.1f : d.size * range(2.2f, 3.6f), 0, range(0, 6.28f), d.kind});
}

void Flow::step(float dt) {
    for (auto& d : drops) d.at = d.at + d.speed * dt + V{0, -4.9f * dt * dt, 0}, d.speed.y -= 9.8f * dt, d.age += dt;
    std::erase_if(drops, [](const Drop& d) { return d.age > 2.5f; });
    for (auto& s : splats) s.age += dt, s.size += (s.want - s.size) * (1 - std::exp(-5 * dt));
    std::erase_if(splats, [](const Splat& s) { return s.age > 240; });
}

static void blob(Sheet& out, int kind, V at, V tall, float wide, float high, float rough, bool half) {
    constexpr int around = 10, rings = 6;
    V up = use::unit(tall), side = use::unit(use::cross(std::abs(up.y) > 0.9f ? V{1, 0, 0} : V{0, 1, 0}, up)), other = use::cross(up, side);
    int base = (int)out.points.size();
    for (int r = 0; r <= rings; r++) {
        float a = half ? 1.5708f * r / rings : 3.14159f * r / rings, ring = std::sin(a), rise = std::cos(a);
        for (int i = 0; i < around; i++) {
            float b = 6.2831853f * i / around, wave = 1 + (half ? 0.2f * std::sin(b * 2 + rough) + 0.12f * std::sin(b * 3 + rough * 2.3f) : 0.1f * std::sin(b * 2 + rough + a * 3));
            V flat = side * std::cos(b) + other * std::sin(b);
            out.points.push_back(at + flat * (ring * wide * wave) + up * (rise * high));
            out.normals.push_back(use::unit(flat * (ring / std::max(wide, 1e-4f)) + up * (rise / std::max(high, 1e-4f))));
        }
    }
    for (int r = 0; r < rings; r++)
        for (int i = 0; i < around; i++) {
            int a = base + r * around + i, b = base + r * around + (i + 1) % around, c = a + around, d = b + around;
            for (int v : {a, b, c, b, d, c}) out.index[kind].push_back(v);
        }
}

void Flow::draw(Sheet& out) const {
    out.points.clear(), out.normals.clear();
    for (auto& i : out.index) i.clear();
    for (auto& d : drops) {
        float fast = use::length(d.speed), stretch = d.kind ? 1.15f : 1 + std::min(1.9f, fast * 0.42f);
        blob(out, d.kind, d.at, use::unit(d.speed), d.size, d.size * stretch, float(d.size * 1700), false);
    }
    for (auto& s : splats) {
        float fade = use::ramp(240 - s.age, 0, 12);
        blob(out, s.kind, s.at, s.normal, s.size * fade, (s.kind ? s.size * 0.6f : 0.0035f + s.size * 0.05f) * fade, s.turn, true);
    }
}
}
