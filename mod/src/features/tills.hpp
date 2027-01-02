#pragma once
#include "breakin.hpp"
#include "tills_core.hpp"

namespace tills {
const Till* of(int shop, int key);
void works(const std::vector<breakin::Work>& all);
}
