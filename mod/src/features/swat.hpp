#pragma once
#include "police.hpp"

namespace swat {
void tick(const std::vector<crime::Suspect>& all, bool on, float dt);
void leave();
}
