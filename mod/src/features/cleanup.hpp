#pragma once
#include "cleanup_core.hpp"
#include "game.hpp"

namespace cleanup {
Options options();
bool sheltered(Vec3 at);
bool owned(Vec3 at);
}
