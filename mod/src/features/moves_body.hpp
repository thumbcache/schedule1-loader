#pragma once
#include "use_math.hpp"

namespace moves {
using use::Q;
using use::V;

enum Bone { Hips, Spine, Spine1, Spine2, Neck, Head, LeftShoulder, LeftArm, LeftFore, LeftHand, RightShoulder, RightArm, RightFore, RightHand, LeftThigh, LeftShin, LeftFoot, RightThigh, RightShin, RightFoot, BoneCount };
extern const char* const boneNames[BoneCount];
extern const int boneParents[BoneCount];

struct Limb {
    V end, bend;
    Q facing;
};
struct Figure {
    V hips;
    Q pelvis;
    V back, look;
    Limb hand[2], foot[2];
    float curl = 20;
    int grasp[2] = {0, 0};
    float grasped[2] = {1, 1};
    float arms[2] = {1, 1}, trunk = 1, legs = 1;
};
struct Body {
    V hips;
    Q turn[BoneCount];
    float share[BoneCount];
    float missing = 0;
};
struct Sizes {
    V thigh[2], shoulder[2], spine[3], neck, head;
    float upLeg, shin, armOut, upper, fore, palm, sole;
};
extern const Sizes sizes;

Body build(const Figure& f);
V boneAt(const Body& b, Bone bone);
Figure within(Figure f);
Figure loosened(Figure f, float most = 55);
Q handOn(V rungAlong, V palm);
Q footOn(V toe, V up);
}
