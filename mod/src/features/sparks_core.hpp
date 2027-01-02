#pragma once
#include "use_math.hpp"
#include <vector>

namespace sparks {
using use::V;
constexpr int heats = 4, most = 700;
struct Spark { V at, speed; float age = 0, life = 1, size = 0.001f; bool split = false, hit = false; };
struct Sheet { std::vector<V> points; std::vector<float> uv; std::vector<int> index[heats]; };
struct Shower {
    std::vector<Spark> list;
    unsigned seed = 11;
    float owed = 0, flicker = 0;
    V source;
    float dice();
    float range(float low, float high) { return low + (high - low) * dice(); }
    void throwOne(V at, V way, float loose, float fast);
    void grind(V at, V way, float much, float dt);
    void burst(V at, V way, int count);
    void step(float dt, float ground);
    void draw(V eye, V right, V up, Sheet& out) const;
};
int heatOf(const Spark& s);
std::vector<unsigned char> picture(int wide);
}
