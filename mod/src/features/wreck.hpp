#pragma once
#include "use_math.hpp"
struct Object;

namespace wreck {
void hit(Object* vehicle, const float* at, const float* normal, float change);
void prick(Object* vehicle, use::V wheel);
void shot(use::V from, use::V way, float range);
}
