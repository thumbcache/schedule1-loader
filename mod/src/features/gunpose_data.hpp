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
    V hip;
    float hipRoll;
    V runMove, runTurn, reloadMove, reloadTurn;
    V rightShoulder, leftShoulder, rightShoulderAim, leftShoulderAim;
};
enum Carry { Handgun, Long, Short };
extern const Stance stances[3];
extern const Q restForeRight, restForeLeft;

enum Feed { Box, Shells, Break, Cylinder };
enum Work { NoWork, SlideOver, SlideSide, BoltRight, PumpSlide, LeverRight };
struct Hold {
    const char* id = "";
    Style style = PistolGrip;
    Carry stance = Handgun;
    Feed feed = Box;
    Work work = NoWork;
    V gripTop = {}, gripLow = {};
    V handShift = {};
    float handTilt = 0;
    float sight = 0, sightRear = 0, rear = 0;
    bool under = false;
    V support = {};
    float supportWide = 0;
    bool magazine = false;
    V magTop = {}, magLow = {};
    V handle = {};
    float travel = 0.075f;
    V port = {}, hinge = {};
    float cycle = 0;
    bool sealed = false, known = true;
};
extern const Hold holds[];
extern const int holdCount;

enum Shape { ShapeHandgun, ShapeRevolver, ShapeLong };
const Hold* holdOf(const char* id);
Hold holdFor(const char* id, Shape shape, float top, float rear);
}
