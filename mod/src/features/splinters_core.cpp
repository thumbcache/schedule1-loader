#include "splinters_core.hpp"

namespace splinters {
float Heap::dice() {
    seed = seed * 1664525u + 1013904223u;
    return float(seed >> 8) / 16777216.f;
}

void Heap::burst(V at, V way, int count) {
    V ahead = use::unit(V{way.x, 0, way.z}, {0, 0, 1}), side = use::cross({0, 1, 0}, ahead);
    if (int over = (int)list.size() + count - most; over > 0) list.erase(list.begin(), list.begin() + std::min(over, (int)list.size()));
    for (int i = 0; i < count; i++) {
        float kind = dice(), long_ = kind < 0.14f ? range(0.08f, 0.17f) : kind < 0.5f ? range(0.03f, 0.08f) : range(0.008f, 0.028f);
        float push = dice() < 0.72f ? range(0.8f, 4.6f) : -range(0.4f, 2.2f), quick = 1.2f - std::min(0.7f, long_ * 4);
        Shard s;
        s.size = {range(0.0022f, 0.0045f) + long_ * 0.035f, long_ / 2, range(0.0012f, 0.0028f) + long_ * 0.012f};
        s.at = at + side * range(-0.05f, 0.05f) + V{0, range(-0.22f, 0.22f), 0} + ahead * range(-0.02f, 0.05f);
        s.speed = (ahead * push + side * range(-1.9f, 1.9f) + V{0, range(-0.4f, 2.9f), 0}) * quick;
        s.axis = use::unit(V{range(-1, 1), range(-1, 1), range(-1, 1)}), s.spin = range(200, 1500) * quick;
        s.turn = use::around(use::unit(V{range(-1, 1), range(-1, 1), range(-1, 1)}), range(0, 360));
        s.life = range(17, 26), s.painted = dice() < 0.38f;
        for (float& r : s.ragged) r = range(-1, 1);
        list.push_back(s);
    }
}

static void settle(Shard& s, float ground) {
    V along = use::turn(s.turn, {0, 1, 0}), flat = use::unit(V{along.x, 0, along.z}, {1, 0, 0});
    s.turn = use::yz(flat, {0, 1, 0}), s.at.y = ground + s.size.z, s.speed = {}, s.spin = 0, s.rests = true;
}

static void land(Shard& s, float ground) {
    s.at.y = ground + s.size.z;
    if (s.speed.y > -0.7f) return settle(s, ground);
    s.speed = {s.speed.x * 0.55f, s.speed.y * -0.27f, s.speed.z * 0.55f}, s.spin *= 0.45f;
}

bool Heap::step(float dt, const Ground& ground) {
    bool moved = false;
    for (auto& s : list) {
        s.age += dt, moved |= !s.rests || s.age > s.life - fading;
        for (float left = std::min(dt, 0.1f); left > 0 && !s.rests; left -= 0.01f) {
            float t = std::min(left, 0.01f), drag = std::exp(-t * (0.5f + 0.012f / s.size.y));
            s.speed = {s.speed.x * drag, s.speed.y * drag - 9.81f * t, s.speed.z * drag};
            s.at = s.at + s.speed * t, s.turn = use::unit(use::around(s.axis, s.spin * t) * s.turn);
            if (float floor = ground.under(s.at); s.at.y < floor + s.size.z && s.speed.y < 0) land(s, floor);
        }
    }
    std::erase_if(list, [](auto& s) { return s.age >= s.life; });
    return moved;
}

static void face(Sheet& out, int look, V a, V b, V c) {
    V normal = use::unit(use::cross(b - a, c - a));
    for (V p : {a, b, c}) out.index[look].push_back((int)out.points.size()), out.points.push_back(p), out.normals.push_back(normal);
}

static void shape(const Shard& s, Sheet& out) {
    float whole = use::clamp01((s.life - s.age) / fading);
    auto put = [&](float x, float y, float z) { return s.at + use::turn(s.turn, V{x * s.size.x, y * s.size.y, z * s.size.z} * whole); };
    auto edge = [&](float y, float wide, float shift) { return std::array<V, 4>{put(-wide + shift, y + s.ragged[0] * 0.1f, -1), put(wide + shift, y - s.ragged[1] * 0.1f, -1), put(wide + shift, y + s.ragged[2] * 0.1f, 1), put(-wide + shift, y - s.ragged[3] * 0.1f, 1)}; };
    auto low = edge(-0.45f, 0.85f, s.ragged[4] * 0.12f), high = edge(0.35f, 1, s.ragged[5] * 0.12f);
    V foot = put(s.ragged[1] * 0.7f, -1, s.ragged[2] * 0.6f), tip = put(s.ragged[3] * 0.8f, 1, s.ragged[0] * 0.6f);
    for (int i = 0; i < 4; i++) {
        int k = (i + 1) % 4, look = s.painted && i == 2;
        face(out, look, foot, low[i], low[k]), face(out, look, low[i], high[i], high[k]), face(out, look, low[i], high[k], low[k]), face(out, look, high[i], tip, high[k]);
    }
    for (int i = 0; i < 4; i++)
        for (auto [u, v] : {std::pair{0.5f, 0.f}, {0.f, 0.3f}, {1.f, 0.3f}, {0.f, 0.3f}, {0.f, 0.7f}, {1.f, 0.7f}, {0.f, 0.3f}, {1.f, 0.7f}, {1.f, 0.3f}, {0.f, 0.7f}, {0.5f, 1.f}, {1.f, 0.7f}})
            out.uv.push_back((u + s.ragged[i] * 2) * 0.35f), out.uv.push_back(v * 0.6f + s.ragged[5]);
}

void Heap::draw(Sheet& out) const {
    out = {};
    out.points.reserve(list.size() * corners), out.normals.reserve(list.size() * corners), out.uv.reserve(list.size() * corners * 2);
    for (auto& s : list) shape(s, out);
}

std::vector<unsigned char> grain(int wide) {
    std::vector<unsigned char> out((size_t)wide * wide * 4, 255);
    for (int y = 0; y < wide; y++)
        for (int x = 0; x < wide; x++) {
            float u = x * 6.2831853f / wide, v = y * 6.2831853f / wide, bend = std::sin(v) * 0.5f + std::sin(v * 2 + 1) * 0.2f;
            float line = std::sin(u * 7 + bend) * 0.5f + std::sin(u * 17 + bend * 2 + 2) * 0.3f + std::sin(u * 31 - bend + 4) * 0.2f, tone = 0.84f + line * 0.14f;
            unsigned char* p = &out[((size_t)y * wide + x) * 4];
            p[0] = (unsigned char)(255 * tone), p[1] = (unsigned char)(252 * tone * tone), p[2] = (unsigned char)(246 * tone * tone * tone);
        }
    return out;
}
}
