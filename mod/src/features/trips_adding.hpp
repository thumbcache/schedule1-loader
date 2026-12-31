#pragma once
#include "module.hpp"

namespace trips::adding {
void install();
void tick(const Frame& f);
void leave();
void sober(Object* player);
bool washed();
bool muffles(Object* player);
}
