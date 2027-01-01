#pragma once
#include "guests_core.hpp"
#include "moves_body.hpp"

namespace guests {
struct Bearing {
    float time = 0, drunk = 0, high = 0, wall = 0.34f, sole = moves::sizes.sole;
    Stuff stuff = Stuff::None;
    unsigned seed = 0;
    bool lean = false, doze = false, glass = false, atTable = false;
    Act act = Act::None;
    float actTime = 0, turn = 0, nod = 0;
    bool looking = false;
};
struct Stance {
    moves::Figure figure;
    float neck = 0;
};
Stance stanceOf(const Bearing& b);
struct Stagger { float roll = 0, pitch = 0, head = 0, aside = 0; };
Stagger walkOf(const Bearing& b);
void toward(Stance& shown, const Stance& next, float share);
}
