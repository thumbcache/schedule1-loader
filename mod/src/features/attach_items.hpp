#pragma once
#include "attach_plan.hpp"

struct Object;

namespace attach {
void hookItems();
void registerParts();
bool ready(const std::string& id);
Object* glow(float power);
std::vector<Stack> stacksIn(const std::vector<Object*>& slots);
bool apply(const std::vector<Object*>& slots, const Plan& plan);
GunRules rulesOf(const std::string& id);
Numbers bareNumbers(const std::string& gun);
}
