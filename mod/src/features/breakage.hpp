#pragma once
#include "use_math.hpp"
namespace breakage {
void shot(use::V from, use::V way, float range);
bool swung(use::V from, use::V way, float range, float strength);
void blast(use::V at, float radius);
}
