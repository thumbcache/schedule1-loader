#pragma once
#include "use_math.hpp"

namespace moves::fall {
bool start(use::V way, float strength, float seconds);
bool running();
void stop();
void hold();

struct Now { float lying = 0, time = 0, strength = 0, push = 0; use::V way{0, 0, 1}; };
enum class Change { None, Down, Up };
void allow(bool ready);
Change step(float dt);
const Now& now();
void clear();
}
