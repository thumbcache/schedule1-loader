#pragma once
#include "game.hpp"

namespace camera {
enum class Mode { First, Shoulder, Seat };

struct Aim {
    bool shoulder = false, blocked = false;
    Vec3 eye, towards, point;
};

Mode mode();
const Aim& aim();
void lean(Vec3 worldMove, Vec3 turn);
void holdFirst(bool on);
void ownBody(bool on);
void beforeDraw(void (*dress)(), void (*drawn)() = nullptr);
}
