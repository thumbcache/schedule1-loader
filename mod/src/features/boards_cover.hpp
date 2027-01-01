#pragma once
#include "glass_cut.hpp"
#include <array>
#include <functional>

namespace boards {
struct Dot { float x = 0, y = 0, z = 0; };
struct Piece {
    std::vector<Dot> points, normals;
    std::vector<std::array<float, 2>> uv;
    std::vector<int> tris;
    cut::P low, high;
};
enum class Stuff { Cardboard, Plywood, Planks };
struct Cover {
    Stuff stuff = Stuff::Cardboard;
    cut::P up{0, 1};
    std::vector<Piece> pieces;
};
constexpr float overhang = 0.006f, tallest = 0.075f;
Stuff stuffFor(const cut::Shape& rim, bool door, uint32_t seed);
Cover coverOf(const cut::Shape& rim, cut::P up, bool door, uint32_t seed);
Cover coverOf(const cut::Shape& rim, cut::P up, Stuff stuff, uint32_t seed);
bool sliver(const cut::Shape& rim);
cut::Shape widened(const cut::Shape& rim, float by);
}
