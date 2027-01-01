#pragma once
#include "moves_body.hpp"

namespace toll {
constexpr float sickTime = 3.2f, sickAt = 1.3f, kneelTime = 2.5f;
moves::Figure sick(float time);
moves::Figure kneeling(float time, float pressed);
moves::Figure collapsing(float time);
float lyingAt(float time);
use::V sickLean(float time);
}
