#pragma once
#include "gangs_core.hpp"

namespace gangs {
struct Flat { float x = 0, y = 0; };
struct Sheet {
    Flat at, right, forward;
    Flat put(float x, float z) const { return {at.x + right.x * x + forward.x * z, at.y + right.y * x + forward.y * z}; }
};
struct Turf {
    int size = 0;
    Flat low, high;
    std::vector<signed char> street, other;
    std::vector<unsigned char> edge, rim;
};
struct Shade { int owner = -1, rival = -1; };

bool sound(const Sheet& s);
Turf survey(const Sheet& s, int size);
std::vector<Shade> shades(const Board& b, const bool* open);
std::vector<unsigned char> paintTurf(const Turf& t, const std::vector<Shade>& all);
unsigned sideColour(int side);
}
