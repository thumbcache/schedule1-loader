#pragma once
#include "moves_body.hpp"

namespace toll {
constexpr float sickTime = 5.2f, sickAt = 1.25f, kneelTime = 2.5f;
moves::Figure sick(float time);
moves::Figure kneeling(float time, float pressed);
moves::Figure collapsing(float time);
float lyingAt(float time);
use::V sickLean(float time);
use::V sickMouth(float time);
use::V sickWay(float time);
}
