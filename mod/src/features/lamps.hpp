#pragma once
#include "game.hpp"

namespace lamps {
void shot(Vec3 from, Vec3 way, float range);
void blow(Vec3 from, Vec3 way, float range);
void blast(Vec3 at, float radius);
void sparks(Vec3 at, Vec3 way);
}
