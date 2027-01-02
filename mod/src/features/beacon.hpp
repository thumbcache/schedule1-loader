#pragma once
#include "il2cpp.hpp"
namespace beacon {
enum class Kind { Medic, Cash };
void wear(Object* van, Kind kind);
void tick(float dt);
void leave();
}
