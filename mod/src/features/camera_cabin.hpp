#pragma once
#include "camera_math.hpp"
#include "il2cpp.hpp"

namespace camera::cabin {
bool enter(Object* player, Object* vehicle);
void leave();
bool known(Object* vehicle);
void show(Object* vehicle);
bool inside();
bool eye(use::Place& out);
void follow(float dt);
float speed();
}
