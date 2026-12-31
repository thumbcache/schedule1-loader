#pragma once
#include "gunpose_math.hpp"
#include <string>

struct Object;

namespace gunpose {
void install(Object* viewmodelAvatar);
bool take(Object* viewmodelAvatar, Object* camera, Object* gun, const std::string& id, bool longGun);
const Hold* holding();
void want(const Wish& wish);
bool showing();
void drop();
}
