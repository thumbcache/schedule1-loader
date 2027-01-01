#pragma once
#include <vector>

namespace brawl {
enum class Move { Guard, Jab, Cross, Hook, Uppercut, Block, SlipLeft, SlipRight, LeanBack, HurtHead, HurtBody, Win, Count };
enum class Verdict { Clean, Blocked, Missed };
struct Way { float x = 0, y = 0, z = 0; };
struct Pose {
    Way upper[2], fore[2];
    float lean = 0, twist = 0, tilt = 0, drop = 0, head = 0;
};
Pose mix(const Pose& a, const Pose& b, float part);
Pose poseOf(Move move, float clock, float breath);
float lengthOf(Move move);
float impactOf(Move move);
bool attack(Move move);
bool defence(Move move);
Verdict judge(Move defender, float clock, Move attack);
float strengthOf(Move move);

struct Brain {
    float skill = 0.5f, pace = 1;
    Move move = Move::Guard;
    float clock = 0, wait = 1, turnIn = 2, breath = 0;
    int side = 1, chain = 0;
    bool judged = false, hurtSide = false;
    unsigned luck = 1;
};
struct Seen { float distance = 2; bool threat = false; };
struct Step { bool hit = false; Move with = Move::Guard; float ahead = 0, aside = 0; };
Step think(Brain& b, const Seen& s, float dt);
void hurt(Brain& b, Move with);
void celebrate(Brain& b);
inline constexpr float reach = 1.55f;
}
