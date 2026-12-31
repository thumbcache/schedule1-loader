#pragma once
#include "gunplay_math.hpp"
#include <cstring>

namespace gunpose {
using feel::Q;
using feel::V;

struct Joint { V at; Q turn; };

enum Style { PistolGrip, RevolverGrip, Wrist };
struct Grip {
    Joint right, left;
    Q rightFingers[6], leftFingers[6];
    V scale, top, low, palm;
    float palmWide;
};
extern const Grip grips[3];

struct Stance {
    V hip, hipTurn, runMove, runTurn, reloadMove, reloadTurn;
    V rightShoulder, leftShoulder, rightShoulderAim, leftShoulderAim;
};
enum Carry { Handgun, Long, Short };
extern const Stance stances[3];
extern const Q restForeRight, restForeLeft;

struct Hold {
    const char* id;
    Style style;
    Carry stance;
    V gripTop, gripLow;
    float sight, sightRear, rear;
    bool under = false;
    V support = {};
    float supportWide = 0;
    bool magazine = false;
    V magTop = {}, magLow = {};
    bool pump = false, manual = false;
    V handShift = {};
    float handTilt = 0;
};
extern const Hold holds[];
extern const int holdCount;

const Hold* holdOf(const char* id, bool longGun);
}
