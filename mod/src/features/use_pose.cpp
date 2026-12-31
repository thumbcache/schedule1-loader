#include "use_pose.hpp"

namespace use {
const char* const partNames[PartCount] = {"Arm", "ForeArm", "Hand", "HandIndex1", "HandIndex2", "HandIndex3", "HandThumb1", "HandThumb2", "HandThumb3"};
const char* const trunkNames[TrunkCount] = {"Spine", "Spine1", "Spine2"};
const Q trunkRest[TrunkCount] = {{0.0024f, 0, 0, 1}, {}, {}};
const Q shoulderRest[2] = {{0.5755f, -0.4102f, 0.5773f, 0.4089f}, {0.5783f, 0.4083f, -0.5745f, 0.4109f}};
static constexpr float unitSize = 25;
static const Q fingerRest[2][3] = {
    {{-0.0361f, -0.0003f, 0.0088f, 0.9993f}, {0.1597f, 0, 0, 0.9872f}, {0.0594f, 0, 0, 0.9982f}},
    {{0.039f, -0.0006f, -0.0166f, 0.9991f}, {0.1118f, 0, 0, 0.9937f}, {-0.034f, 0, 0, 0.9994f}}};
static const Q thumbRest[2][3] = {
    {{0, 0, -0.3154f, 0.949f}, {0.0389f, 0, 0, 0.9992f}, {0.0107f, 0, 0, 0.9999f}},
    {{0, 0, 0.3307f, 0.9437f}, {0.041f, 0, 0, 0.9992f}, {0.0071f, 0, 0, 1}}};

Rig standardRig() {
    Rig r;
    V container{0.0139f, -0.1303f, 0.0008f};
    V chest{0, 0.0036500f * unitSize, 0};
    for (int s = 0; s < 2; s++) {
        float m = s == Left ? 1.f : -1.f;
        r.shoulder[s] = unit(trunkRest[0] * shoulderRest[s]);
        r.arm[s] = container + chest + turn(r.shoulder[s], V{0, 0.0010243f, 0} * unitSize);
        r.knuckle[s] = V{0, 0.000756f, 0.0000053f} * unitSize;
        r.thumb[s] = V{0.000226f * m, 0.000355f, 0} * unitSize;
        r.fingerTip[s][0] = V{0, 0.00033f, 0} * unitSize;
        r.fingerTip[s][1] = V{0, 0.000263f, 0} * unitSize;
        r.fingerTip[s][2] = V{0, 0.000191f, 0} * unitSize;
        r.thumbTip[s][0] = V{-0.00003f * m, 0.000335f, 0} * unitSize;
        r.thumbTip[s][1] = V{0.000049f * m, 0.000238f, 0} * unitSize;
        r.thumbTip[s][2] = V{-0.0000186f * m, 0.000169f, 0} * unitSize;
    }
    r.upper = 0.0025156f * unitSize;
    r.fore = 0.0025964f * unitSize;
    return r;
}

static void fingers(Side side, const Grip& g, Q* out) {
    static const float share[3] = {0.42f, 0.36f, 0.22f};
    float in = side == Left ? 1.f : -1.f;
    for (int i = 0; i < 3; i++) out[Index1 + i] = fingerRest[side][i] * around({1, 0, 0}, g.curl * share[i]);
    out[Thumb1] = around({0, 0, 1}, g.thumbIn * in) * around({0, 1, 0}, -g.thumb * in) * thumbRest[side][0];
    out[Thumb2] = thumbRest[side][1] * around({1, 0, 0}, g.thumb * 0.25f);
    out[Thumb3] = thumbRest[side][2] * around({1, 0, 0}, g.thumb * 0.2f);
}

static V tip(V at, const V* steps, const Q* turns) {
    Q facing;
    for (int i = 0; i < 3; i++) facing = facing * turns[i], at = at + turn(facing, steps[i]);
    return at;
}

V holdPoint(const Rig& rig, Side side, const Grip& g) {
    if (g.wrap < 0) return {side == Left ? 0.0093f : -0.0093f, 0.0262f, 0.0012f};
    if (g.wrap > 0) return rig.knuckle[side] + V{0, 0.0015f, g.wrap + 0.0028f};
    Q parts[PartCount];
    fingers(side, g, parts);
    V finger = tip(rig.knuckle[side], rig.fingerTip[side], parts + Index1);
    V thumb = tip(rig.thumb[side], rig.thumbTip[side], parts + Thumb1);
    return mix(finger, thumb, 0.5f);
}

Place handOf(const Rig& rig, Side side, const Grip& g) { return {g.at - turn(g.facing, holdPoint(rig, side, g)), g.facing}; }

Arm3 solve(const Rig& rig, Side side, const Grip& g, V elbow, float* missing) {
    Arm3 out;
    fingers(side, g, out.part);
    Place hand = handOf(rig, side, g);
    V from = rig.arm[side], line = hand.at - from;
    float reach = length(line), most = (rig.upper + rig.fore) * 0.999f, least = std::fabs(rig.upper - rig.fore) + 0.002f;
    if (missing) *missing = std::max(0.f, reach - most);
    float d = std::clamp(reach, least, most);
    V along = unit(line, {0, 0, 1});
    V out1 = elbow - from;
    V bend = unit(out1 - along * dot(out1, along), {0, -1, 0});
    float a = (rig.upper * rig.upper - rig.fore * rig.fore + d * d) / (2 * d);
    V joint = from + along * a + bend * std::sqrt(std::max(0.f, rig.upper * rig.upper - a * a));
    V wrist = from + along * d;
    float side1 = side == Left ? 1.f : -1.f;
    auto bone = [&](V y) {
        y = unit(y);
        V toward = unit(-bend - y * dot(-bend, y), {0, 1, 0});
        V x = toward * side1;
        return fromAxes(x, y, cross(x, y));
    };
    Q upper = bone(joint - from), fore = bone(wrist - joint);
    float twist = twistOf(inverse(fore) * hand.facing);
    upper = upper * around({0, 1, 0}, twist * 0.15f);
    fore = fore * around({0, 1, 0}, twist * 0.6f);
    out.part[Arm] = unit(inverse(rig.shoulder[side]) * upper);
    out.part[Fore] = unit(inverse(upper) * fore);
    out.part[Hand] = unit(inverse(fore) * hand.facing);
    return out;
}
}
