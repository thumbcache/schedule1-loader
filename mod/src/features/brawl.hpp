#pragma once
#include "brawl_core.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include <functional>

namespace brawl {
struct Setup { float skill = 0.5f, pace = 1, damage = 10; unsigned seed = 1; };
bool take(int corner, Object* npc, const Setup& setup);
void drop(int corner);
void dropAll();
bool taken(int corner);
void round(Object* player, float dt, const std::function<void(int who, Verdict how)>& landed);
void rest(float dt);
void winner(int corner);
}
