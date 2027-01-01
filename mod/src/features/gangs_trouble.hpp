#pragma once
#include "gangs_core.hpp"

namespace gangs {
enum class Demand { Coming, Asking, Fighting, Leaving, Over };
enum class Move { None, Ask, Warn, Attack, Take, Go, Shoot, GetOut, Beaten, Escaped, End };

struct Holdup {
    Demand stage = Demand::Coming;
    float clock = 0, drawn = 0;
    int price = 0, taken = 0;
};
struct HoldupEye {
    float away = 1e9f;
    int standing = 0;
    bool holder = true, hurt = false, down = false, busy = false, gun = false, paid = false;
};
Move step(Holdup& h, const HoldupEye& e, float dt);

struct Chase {
    bool foot = false, over = false;
    float clock = 0, apart = 0, stuck = 0, caught = 0, reload = 3;
};
struct ChaseEye {
    float away = 1e9f, speed = 0, theirs = 0;
    int standing = 0;
    bool driving = true, down = false, busy = false;
};
Move step(Chase& c, const ChaseEye& e, float dt);

struct Planner {
    int hour = -1, holdupFrom = 0, chaseFrom = 0, holdupUntil = -1, chaseUntil = -1;
};
struct Mood { bool holdups = true, chases = true, hostile = false; };
void plan(Planner& p, const World& w, const Mood& m, const Dice& dice);
bool wantsHoldup(const Planner& p);
bool wantsChase(const Planner& p);
void happened(Planner& p, bool chase);
int priceFor(float cash);

inline constexpr float askTime = 12, askAt = 4.5f, runAt = 13;
}
