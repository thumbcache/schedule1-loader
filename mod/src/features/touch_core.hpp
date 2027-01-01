#pragma once
#include "loot_types.hpp"

namespace robbery::touch {
enum Part { None = 0, AtDoor = 1, AtBoot = 2 };
struct Box { Spot low, high; };
struct Found {
    Part part = None;
    Spot at, out;
};
Found car(Spot eye, Spot way, const Box& box);
struct Rule { float reach, wide, tall; };
constexpr Rule door{1.7f, 0.65f, 3}, thing{1.9f, 0.5f, 0.8f};
bool faces(Spot eye, Spot way, Spot target, const Rule& rule);
}
