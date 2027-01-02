#pragma once
#include "breakin.hpp"
#include "coins_core.hpp"

namespace coins {
const Pot* of(int key);
void tick(const Frame& f, const std::vector<breakin::Work>& all);
void leave();
}
