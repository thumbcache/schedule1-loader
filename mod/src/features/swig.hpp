#pragma once
#include "substances.hpp"

namespace substances {
enum class Vessel { Bottle, Can, Flask, Shot, Tumbler, Stem };
struct Swallow {
    Dose dose;
    Vessel vessel = Vessel::Flask;
    int left = 1, full = 1;
    float abv = 0;
    unsigned colour = 0xC98316;
    bool sealed = false;
    std::function<int()> take = nullptr;
};
bool drink(const Swallow& swallow);
bool drinking();
}
