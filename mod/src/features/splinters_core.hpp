#pragma once
#include "use_math.hpp"
#include <array>
#include <vector>

namespace splinters {
using use::Q;
using use::V;
constexpr int looks = 2, most = 260, corners = 48;
constexpr float fading = 1.5f;
struct Shard {
    V at, speed, axis{0, 1, 0}, size;
    Q turn;
    float spin = 0, age = 0, life = 20, ragged[6] = {};
    bool painted = false, rests = false;
};
struct Ground { V at, way; float inside = 0, outside = 0; float under(V p) const { return use::dot(p - at, way) > 0 ? inside : outside; } };
struct Sheet { std::vector<V> points, normals; std::vector<float> uv; std::vector<int> index[looks]; };
struct Heap {
    std::vector<Shard> list;
    unsigned seed = 29;
    float dice();
    float range(float low, float high) { return low + (high - low) * dice(); }
    void burst(V at, V way, int count);
    bool step(float dt, const Ground& ground);
    void draw(Sheet& out) const;
};
std::vector<unsigned char> grain(int wide);
}
