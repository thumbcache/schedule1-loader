#pragma once
#include "moves_body.hpp"
#include <string>
#include <vector>

namespace cars::seats {
using use::Q;
using use::V;

struct Rim {
    V at;
    float radius = 0.18f, tilt = 20;
    Q facing(float turned = 0) const;
    V on(float degrees, float turned = 0) const;
};
struct Spot {
    V hip;
    float lean = 12, reach = 0.5f, floor = 0;
};
struct Cabin {
    const char* id;
    Rim rim;
    float size;
    std::vector<Spot> spots;
};
struct Sitting {
    moves::Figure figure;
    V at;
    float size = 1;
    V world(V own) const { return at + own * size; }
};

extern const std::vector<Cabin> cabins;
const Cabin* cabinOf(const std::string& id);
const Cabin* cabinLike(const std::string& code);
struct Motion {
    float turned = 0, side = 0, push = 0, gear = 0, gas = 0, brake = 0, settled = 1;
};
Sitting sit(const Cabin& cabin, int spot, float turned = 0);
Sitting ride(const Cabin& cabin, int spot, const Motion& motion);
V eyeOf(const Cabin& cabin, int spot);
int allowed(int own, int total, bool shared);
constexpr float headTop = 0.27f, thigh = 0.075f, steering = 4.5f;
}
