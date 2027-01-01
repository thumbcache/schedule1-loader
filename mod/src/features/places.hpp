#pragma once
#include "game.hpp"
#include <vector>

struct Object;

namespace places {
void shot(Vec3 from, Vec3 way, float range);
bool hush(int kind, Object* source);
struct Bay { Vec3 at; float yaw = 0; };
std::vector<Bay> bays();
Object* yardPrompt();
}
