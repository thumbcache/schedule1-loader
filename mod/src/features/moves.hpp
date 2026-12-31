#pragma once
#include "use_math.hpp"

struct Object;
struct Frame;

namespace moves {
void chase(Object* officer, float seconds);
bool lying();
bool caught();
void drawRules();

enum class Act { None, Slide, Climb, Vault, Fall };
struct Doing {
    Act act = Act::None;
    use::Place root;
    float time = 0, lean = 0, height = 0, distance = 0.42f, top = 0, rung = 0.3f, reach = 0, risen = 0, share = 0, down = 0;
};
const Doing& doing();
}
