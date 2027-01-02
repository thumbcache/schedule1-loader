#include "sparks_core.hpp"
#include <algorithm>
#include <cmath>

namespace sparks {
float Shower::dice() {
    seed = seed * 1664525u + 1013904223u;
    return (float)(seed >> 8) / 16777216.f;
}

void Shower::throwOne(V at, V way, float loose, float fast) {
    if (list.size() >= (size_t)most) return;
    V any{range(-1, 1), range(-1, 1), range(-1, 1)};
    Spark s;
    s.at = at, s.speed = use::unit(way + any * loose) * (fast * range(0.35f, 1));
    s.life = 0.12f + 0.55f * dice() * dice() + 0.12f * dice(), s.size = range(0.0004f, 0.0011f);
    list.push_back(s);
}

void Shower::grind(V at, V way, float much, float dt) {
    flicker += (much * range(0.55f, 1.15f) - flicker) * std::min(1.f, dt * 30);
    source = at, owed += flicker * 950 * dt;
    for (; owed >= 1; owed -= 1) {
        bool stray = dice() < 0.14f;
        throwOne(at, way, stray ? 0.75f : 0.13f, stray ? 3.5f : 8.5f);
    }
}

void Shower::burst(V at, V way, int count) {
    source = at, flicker = 1;
    for (int i = 0; i < count; i++) throwOne(at, way, 0.9f, 5);
}

void Shower::step(float dt, float ground) {
    dt = std::clamp(dt, 0.f, 0.1f);
    flicker = std::max(0.f, flicker - dt * 9);
    std::vector<Spark> born;
    float keep = std::exp(-1.9f * dt);
    for (auto& s : list) {
        s.age += dt, s.speed = s.speed * keep, s.speed.y -= 9.8f * dt, s.at = s.at + s.speed * dt;
        if (s.at.y < ground + 0.003f) {
            s.at.y = ground + 0.003f;
            if (s.speed.y < 0) s.speed = {s.speed.x * 0.55f + range(-0.3f, 0.3f), -s.speed.y * range(0.15f, 0.42f), s.speed.z * 0.55f + range(-0.3f, 0.3f)};
            s.hit = true;
        }
        if (s.split || s.age < s.life * 0.45f) continue;
        s.split = true;
        if (dice() > 0.3f) continue;
        for (int i = 0; i < 4; i++) {
            Spark small_ = s;
            small_.age = 0, small_.life = range(0.05f, 0.13f), small_.size = s.size * 0.6f;
            small_.speed = s.speed * 0.6f + V{range(-1.6f, 1.6f), range(-1.2f, 1.8f), range(-1.6f, 1.6f)};
            born.push_back(small_);
        }
    }
    std::erase_if(list, [](const Spark& s) { return s.age >= s.life; });
    for (auto& s : born)
        if (list.size() < (size_t)most) list.push_back(s);
}

int heatOf(const Spark& s) {
    float left = 1 - s.age / s.life;
    return left > 0.68f ? 0 : left > 0.4f ? 1 : left > 0.18f ? 2 : 3;
}

static void quad(Sheet& out, int heat, V a, V b, V side, float from, float to) {
    int first = (int)out.points.size();
    for (V p : {a + side * -1.f, a + side, b + side, b + side * -1.f}) out.points.push_back(p);
    for (float v : {from, 0.f, to, 0.f, to, 1.f, from, 1.f}) out.uv.push_back(v);
    for (int i : {0, 2, 1, 0, 3, 2}) out.index[heat].push_back(first + i);
}

void Shower::draw(V eye, V right, V up, Sheet& out) const {
    out.points.clear(), out.uv.clear();
    for (auto& i : out.index) i.clear();
    for (auto& s : list) {
        float far_ = use::length(s.at - eye), fast = use::length(s.speed);
        if (far_ < 0.14f || fast < 0.01f) continue;
        V way = s.speed * (1 / fast), side = use::cross(way, eye - s.at);
        if (use::length(side) < 0.0001f) continue;
        float long_ = std::clamp(fast * 0.017f, 0.005f, 0.15f) * (s.hit ? 0.6f : 1);
        quad(out, heatOf(s), s.at - way * long_, s.at, use::unit(side) * std::max(s.size, far_ * 0.0008f), 0, 0.5f);
    }
    if (flicker > 0.05f && use::length(source - eye) > 0.14f) {
        float wide = 0.012f + 0.016f * std::min(flicker, 1.2f);
        quad(out, 0, source - up * wide, source + up * wide, right * wide, 0.5f, 1);
    }
}

std::vector<unsigned char> picture(int wide) {
    std::vector<unsigned char> out((size_t)wide * wide * 4);
    for (int y = 0; y < wide; y++)
        for (int x = 0; x < wide; x++) {
            bool glow = x >= wide / 2;
            float u = ((float)(x % (wide / 2)) + 0.5f) / (float)(wide / 2), v = ((float)y + 0.5f) / (float)wide, a = u * 2 - 1, b = v * 2 - 1, light;
            if (glow) {
                float away = std::min(1.f, std::sqrt(a * a + b * b));
                light = std::pow(1 - away, 2.6f);
            } else {
                float across = std::max(0.f, 1 - a * a), head = use::clamp01((1 - v) / 0.06f);
                light = across * across * std::pow(v, 1.5f) * head;
            }
            unsigned char* p = &out[((size_t)y * wide + x) * 4];
            p[0] = p[1] = p[2] = p[3] = (unsigned char)(255 * use::clamp01(light));
        }
    return out;
}
}
