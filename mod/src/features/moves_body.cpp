#include "moves_body.hpp"

namespace moves {
const char* const boneNames[BoneCount] = {"Hips", "Spine", "Spine1", "Spine2", "Neck", "Head", "LeftShoulder", "LeftArm", "LeftForeArm", "LeftHand", "RightShoulder", "RightArm", "RightForeArm", "RightHand", "LeftUpLeg", "LeftLeg", "LeftFoot", "RightUpLeg", "RightLeg", "RightFoot"};
const int boneParents[BoneCount] = {-1, Hips, Spine, Spine1, Spine2, Neck, Spine2, LeftShoulder, LeftArm, LeftFore, Spine2, RightShoulder, RightArm, RightFore, Hips, LeftThigh, LeftShin, Hips, RightThigh, RightShin};

const Sizes sizes = {
    {{-0.0808f, -0.0583f, 0.0135f}, {0.0808f, -0.0583f, 0.0135f}},
    {{-0.0473f, 0.1395f, 0}, {0.0473f, 0.1395f, 0}},
    {{0, 0.1042f, 0}, {0, 0.1216f, 0}, {0, 0.139f, 0}},
    {0, 0.156f, 0}, {0, 0.1f, 0.01f},
    0.4531f, 0.4295f, 0.1024f, 0.2516f, 0.2596f, 0.085f, 0.115f};

static const Q shoulderRest[2] = {{0.5755f, -0.4102f, 0.5773f, 0.4089f}, {0.5783f, 0.4083f, -0.5745f, 0.4109f}};
static constexpr Bone armOf[2] = {LeftShoulder, RightShoulder}, legOf[2] = {LeftThigh, RightThigh};

struct Bent { V joint, end, bend; float missing; };
static Bent reachFor(V from, V to, V hint, float upper, float lower) {
    V line = to - from;
    float full = use::length(line), most = (upper + lower) * 0.998f, d = std::clamp(full, std::abs(upper - lower) + 0.01f, most);
    V along = use::unit(line, {0, -1, 0}), aside = hint - from;
    V bend = use::unit(aside - along * use::dot(aside, along), {0, 0, 1});
    float a = (upper * upper - lower * lower + d * d) / (2 * d);
    return {from + along * a + bend * std::sqrt(std::max(0.f, upper * upper - a * a)), from + along * d, bend, std::max(0.f, full - most)};
}

static void bendArm(Body& b, int side, const Limb& hand, V from) {
    Bent arm = reachFor(from, hand.end, hand.bend, sizes.upper, sizes.fore);
    float mirror = side ? -1.f : 1.f;
    auto bone = [&](V y) {
        y = use::unit(y);
        V x = use::unit(-arm.bend - y * use::dot(-arm.bend, y), {0, 1, 0}) * mirror;
        return use::fromAxes(x, y, use::cross(x, y));
    };
    Q upper = bone(arm.joint - from), fore = bone(arm.end - arm.joint);
    float twist = use::twistOf(use::inverse(fore) * hand.facing);
    twist *= 1 - use::ramp(std::abs(twist), 95, 180);
    int first = armOf[side];
    b.turn[first + 1] = upper * use::around({0, 1, 0}, twist * 0.15f);
    b.turn[first + 2] = fore * use::around({0, 1, 0}, twist * 0.6f);
    b.turn[first + 3] = hand.facing;
    b.missing = std::max(b.missing, arm.missing);
}

static void bendLeg(Body& b, int side, const Limb& foot, V from) {
    Bent leg = reachFor(from, foot.end, foot.bend, sizes.upLeg, sizes.shin);
    int first = legOf[side];
    b.turn[first] = use::yz(leg.joint - from, leg.bend);
    b.turn[first + 1] = use::yz(leg.end - leg.joint, leg.bend);
    b.turn[first + 2] = foot.facing;
    b.missing = std::max(b.missing, leg.missing);
}

Body build(const Figure& f) {
    Body b;
    b.hips = f.hips, b.turn[Hips] = f.pelvis;
    for (int i = 0; i < 3; i++) b.turn[Spine + i] = b.turn[Spine + i - 1] * use::euler(f.back * (1 / 3.f));
    b.turn[Neck] = b.turn[Spine2] * use::euler(f.look * 0.4f), b.turn[Head] = b.turn[Neck] * use::euler(f.look * 0.6f);
    for (int side = 0; side < 2; side++) {
        b.turn[armOf[side]] = use::unit(b.turn[Spine2] * shoulderRest[side]);
        bendArm(b, side, f.hand[side], boneAt(b, side ? RightArm : LeftArm));
        bendLeg(b, side, f.foot[side], b.hips + use::turn(b.turn[Hips], sizes.thigh[side]));
        for (int i = 0; i < 4; i++) b.share[armOf[side] + i] = f.arms[side];
        for (int i = 0; i < 3; i++) b.share[legOf[side] + i] = f.legs;
    }
    b.share[Hips] = f.legs;
    for (int i = Spine; i <= Head; i++) b.share[i] = f.trunk;
    return b;
}

static V stepTo(Bone bone) {
    switch (bone) {
    case Spine: return sizes.spine[0];
    case Spine1: return sizes.spine[1];
    case Spine2: return sizes.spine[2];
    case Neck: return sizes.neck;
    case Head: return sizes.head;
    case LeftShoulder: return sizes.shoulder[0];
    case RightShoulder: return sizes.shoulder[1];
    case LeftArm: case RightArm: return {0, sizes.armOut, 0};
    case LeftFore: case RightFore: return {0, sizes.upper, 0};
    case LeftHand: case RightHand: return {0, sizes.fore, 0};
    case LeftThigh: return sizes.thigh[0];
    case RightThigh: return sizes.thigh[1];
    case LeftShin: case RightShin: return {0, sizes.upLeg, 0};
    case LeftFoot: case RightFoot: return {0, sizes.shin, 0};
    default: return {};
    }
}

V boneAt(const Body& b, Bone bone) {
    int parent = boneParents[bone];
    return parent < 0 ? b.hips : boneAt(b, (Bone)parent) + use::turn(b.turn[parent], stepTo(bone));
}

Figure within(Figure f) {
    for (int turn = 0; turn < 2; turn++) {
        Body b = build(f);
        for (int i = 0; i < 2; i++) {
            V root = boneAt(b, i ? RightArm : LeftArm), line = f.hand[i].end - root;
            float far_ = use::length(line), most = (sizes.upper + sizes.fore) * 0.985f;
            if (far_ > most) f.hand[i].end = root + line * (most / far_);
        }
    }
    return f;
}

Figure loosened(Figure f, float most) {
    Body b = build(f);
    for (int i = 0; i < 2; i++) {
        int hand = i ? RightHand : LeftHand;
        if (f.grasp[i]) continue;
        V fore = use::unit(boneAt(b, (Bone)hand) - boneAt(b, (Bone)(hand - 1))), along = use::turn(f.hand[i].facing, {0, 1, 0});
        float bent = std::acos(std::clamp(use::dot(fore, along), -1.f, 1.f)) / use::turnsToRadians;
        if (bent <= most) continue;
        V axis = use::unit(use::cross(along, fore), use::turn(f.hand[i].facing, {1, 0, 0}));
        f.hand[i].facing = use::around(axis, bent - most) * f.hand[i].facing;
    }
    return f;
}

Q handOn(V fingers, V palm) {
    V y = use::unit(fingers), z = use::unit(palm - y * use::dot(palm, y), {0, 0, 1});
    return use::fromAxes(use::cross(y, z), y, z);
}

Q footOn(V toe, V up) { return use::yz(toe, up); }

Figure mixed(const Figure& a, const Figure& b, float t) {
    Figure f = b;
    f.hips = use::mix(a.hips, b.hips, t), f.pelvis = use::mix(a.pelvis, b.pelvis, t);
    f.back = use::mix(a.back, b.back, t), f.look = use::mix(a.look, b.look, t), f.curl = use::mix(a.curl, b.curl, t);
    auto limb = [&](const Limb& x, const Limb& y) { return Limb{use::mix(x.end, y.end, t), use::mix(x.bend, y.bend, t), use::mix(x.facing, y.facing, t)}; };
    for (int i = 0; i < 2; i++) f.hand[i] = limb(a.hand[i], b.hand[i]), f.foot[i] = limb(a.foot[i], b.foot[i]);
    for (int i = 0; i < 2; i++) f.grasp[i] = t < 0.5f ? a.grasp[i] : b.grasp[i], f.grasped[i] = t < 0.5f ? a.grasped[i] : b.grasped[i];
    return f;
}
}
