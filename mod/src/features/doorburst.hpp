#pragma once
#include "use_math.hpp"
struct Frame;
struct Object;

namespace doorburst {
void force(Object* door, use::V lock, use::V inward);
void splinter(use::V lock, use::V inward);
void tick(const ::Frame& f);
void clear();
}
