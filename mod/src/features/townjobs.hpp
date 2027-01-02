#pragma once
#include "module.hpp"
#include "game.hpp"
#include <string>

namespace security {
void heard(Vec3 at, const std::string& who, bool seen);
void tick(const Frame& f, bool on, float dt);
void leave();
}
namespace ambulance {
void tick(const Frame& f, bool on, float dt);
void dress(float dt);
void leave();
}
namespace pizza {
void tick(const Frame& f, bool on, float dt);
void dress(float dt);
void leave();
}
