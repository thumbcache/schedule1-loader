#pragma once
#include "use_math.hpp"

namespace use {
enum Side { Left, Right };
enum Part { Arm, Fore, Hand, Index1, Index2, Index3, Thumb1, Thumb2, Thumb3, PartCount };
enum Trunk { Spine, Spine1, Spine2, TrunkCount };
extern const char* const partNames[PartCount];
extern const char* const trunkNames[TrunkCount];
extern const Q trunkRest[TrunkCount], shoulderRest[2];

struct Rig {
    V arm[2];
    Q shoulder[2];
    float upper = 0, fore = 0;
    V knuckle[2], thumb[2];
    V fingerTip[2][3], thumbTip[2][3];
};
Rig standardRig();

struct Grip {
    V at;
    Q facing;
    float curl = 20, thumb = 10, thumbIn = 0;
    float wrap = 0;
};
struct Arm3 { Q part[PartCount]; };

V holdPoint(const Rig& rig, Side side, const Grip& grip);
Arm3 solve(const Rig& rig, Side side, const Grip& grip, V elbow, float* missing = nullptr);
Place handOf(const Rig& rig, Side side, const Grip& grip);
}
