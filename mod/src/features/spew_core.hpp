#pragma once
#include "use_math.hpp"
#include <vector>

namespace spew {
using use::V;
constexpr int mostDrops = 260, mostSplats = 90;
struct Drop { V at, speed; float size = 0.01f, age = 0, squash = 1; int kind = 0; };
struct Splat { V at, normal; float size = 0.02f, want = 0.05f, age = 0, turn = 0; int kind = 0; };
struct Sheet { std::vector<V> points, normals; std::vector<int> index[2]; };
struct Flow {
    std::vector<Drop> drops;
    std::vector<Splat> splats;
    unsigned seed = 5;
    float owed = 0;
    float dice() { seed = seed * 1664525u + 1013904223u; return float(seed >> 8) / 16777216.f; }
    float range(float a, float b) { return a + (b - a) * dice(); }
    void pour(V mouth, V way, float much, float dt);
    void land(const Drop& d, V at, V normal);
    void step(float dt);
    bool idle() const { return drops.empty() && splats.empty(); }
    void draw(Sheet& out) const;
};
float muchAt(float t);
}
