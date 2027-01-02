#pragma once
#include "frame.hpp"
#include "moves_body.hpp"

namespace hands {
void wear(Object* avatar, Object* const (&hand)[2], Object* const (&fore)[2], const moves::Figure& f, float shown, float dt);
void off(Object* avatar);
void clear();
}
