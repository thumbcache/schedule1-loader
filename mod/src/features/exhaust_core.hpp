#pragma once
#include "use_math.hpp"
#include <vector>

namespace exhaust {
using use::V;
constexpr int smokeBands = 6, flameBands = 2, paleBands = 6, paleFirst = smokeBands + flameBands, bands = paleFirst + paleBands, mostPuffs = 1000;
constexpr float darkest = 0.8f, palest = 0.5f;
enum Breath { Vapour, Joint, Bong, Pipe };
struct Puff { V at, speed; float age = 0, life = 1, size = 0.1f, grow = 1, turn = 0, spin = 0, dark = 0; int tile = 0; bool fire = false, pale = false; };
struct Sheet { std::vector<V> points; std::vector<float> uv; std::vector<int> index[bands]; };
struct Plume {
    std::vector<Puff> puffs;
    unsigned seed = 7;
    float dice();
    float range(float low, float high) { return low + (high - low) * dice(); }
    void add(const Puff& p);
    void soot(V pipe, V way, V car, float much, float dt, float& owed);
    void haze(V pipe, V way, V car, float much, float dt, float& owed);
    void dust(V at, V way, float much);
    void rubber(V road, V way, V car, float much, float dt, float& owed);
    void flame(V pipe, V way, V car, float hard);
    void breath(V mouth, V way, V body, float much, Breath kind, float dt, float& owed);
    void wisp(V tip, V body, float much, float dt, float& owed);
    void step(float dt, V wind);
    void draw(V eye, V right, V up, Sheet& out) const;
};
int bandOf(float alpha, bool pale = false);
float alphaOf(const Puff& p);
float levelOf(int band, bool pale = false);
std::vector<unsigned char> picture(int wide);
}
