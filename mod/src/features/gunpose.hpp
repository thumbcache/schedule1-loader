#pragma once
#include "gunpose_math.hpp"
#include <string>

struct Object;

namespace gunpose {
struct About {
    std::string id;
    Shape shape = ShapeHandgun;
    float sightUp = 0;
};

void install(Object* viewmodelAvatar);
bool take(Object* viewmodelAvatar, Object* camera, Object* gun, const About& about);
const Hold* holding();
void want(const Wish& wish, float dt);
bool showing();
void drop();

bool leaving();
void leaveStep(Object* viewmodelAvatar, float dt, bool free, bool gunNext, bool otherNext);
void leaveNow();
}
