#pragma once
#include "module.hpp"
#include "moves.hpp"

namespace moves::look {
void prepare(const Frame& f);
void lunge(Object* officer, float seconds);
void share(Act act);
bool climb(Object* ladder, use::V feet, Doing& out);
void leave();
}
