#pragma once
#include "game.hpp"
#include "locks_core.hpp"

namespace locks {
bool shutterDown(int key);
void shot(Vec3 from, Vec3 way, float range);
}
