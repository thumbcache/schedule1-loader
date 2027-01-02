#pragma once
#include "game.hpp"
#include <string>

namespace heli {
bool call(const std::string& who, Vec3 at);
void recall();
bool flying();
}
