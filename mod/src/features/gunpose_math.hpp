#pragma once
#include "gunplay_math.hpp"
#include "gunpose_data.hpp"

namespace gunpose {
using feel::Pose;

inline Joint operator*(const Joint& a, const Joint& b) { return {a.at + feel::turn(a.turn, b.at), feel::unit(a.turn * b.turn)}; }
inline Joint inverse(const Joint& a) {
    Q back = feel::inverse(a.turn);
    return {feel::turn(back, a.at) * -1, back};
}
inline Joint mix(const Joint& a, const Joint& b, float t) { return {feel::mix(a.at, b.at, t), feel::mix(a.turn, b.turn, t)}; }
inline float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline V unit(V a) {
    float l = feel::size(a);
    return l > 1e-7f ? a * (1 / l) : V{0, 1, 0};
}
inline Q between(V a, V b) {
    a = unit(a), b = unit(b);
    float d = dot(a, b);
    if (d < -0.9999f) {
        V side = unit(cross(std::abs(a.x) < 0.9f ? V{1, 0, 0} : V{0, 1, 0}, a));
        return {side.x, side.y, side.z, 0};
    }
    V c = cross(a, b);
    return feel::unit(Q{c.x, c.y, c.z, 1 + d});
}
inline V stretch(V p, V s) { return {p.x * s.x, p.y * s.y, p.z * s.z}; }

inline float bump(float t, float from, float to) {
    float x = (t - from) / (to - from);
    return x <= 0 || x >= 1 ? 0 : std::sin(x * 3.14159f);
}
inline float span(float t, float from, float to) { return feel::smooth((t - from) / (to - from)); }

inline float boltBack(bool manual, float sinceFire, float reload, float length) {
    float back = manual ? bump(sinceFire, 0.3f, 0.95f) * 0.075f : bump(sinceFire, 0, 0.085f) * 0.06f;
    return reload < 0 ? back : std::max(back, bump(reload, length * 0.78f, length * 0.98f) * 0.075f);
}
inline float magazineOut(float reload, float length) {
    if (reload < 0) return 0;
    float t = reload / std::max(length, 0.1f);
    return span(t, 0.2f, 0.36f) * (1 - span(t, 0.46f, 0.64f));
}
inline float handOnMagazine(float reload, float length) {
    if (reload < 0) return 0;
    float t = reload / std::max(length, 0.1f);
    return span(t, 0.02f, 0.18f) * (1 - span(t, 0.68f, 0.82f));
}

struct Fit {
    Hold hold;
    Joint right, left, donorToOurs;
    V scale;
};

inline Joint around(V pivot, Q turn, V move) { return {pivot + move - feel::turn(turn, pivot), turn}; }

inline Fit fitOf(const Hold& hold) {
    const Grip& grip = grips[hold.style];
    Fit f;
    f.hold = hold;
    f.scale = hold.stance == Long ? grips[Wrist].scale : grip.scale;
    V ours = stretch(hold.gripTop, f.scale), theirs = stretch(grip.top, grip.scale);
    V down = hold.gripLow - hold.gripTop, reference = grip.low - grip.top;
    float tilt = hold.style == Wrist ? 0 : std::atan2(-down.z, -down.y) - std::atan2(-reference.z, -reference.y);
    f.donorToOurs = around(theirs, feel::euler({tilt * feel::degrees, 0, 0}), ours - theirs);
    f.right = around(ours, feel::euler({hold.handTilt, 0, 0}), hold.handShift) * f.donorToOurs * grip.right;
    f.left = hold.under ? Joint{grip.left.at, grip.left.turn} : f.donorToOurs * grip.left;
    if (hold.under) {
        const Grip& pump = grips[Wrist];
        V support = stretch(hold.support, f.scale), palm = stretch(pump.palm, pump.scale);
        f.left = {pump.left.at - palm + support + V{(pump.palmWide * pump.scale.x - hold.supportWide * f.scale.x) / 2, 0, 0}, pump.left.turn};
    }
    return f;
}

struct Wish {
    float ads = 0, sprint = 0, reload = 0;
    Pose extra;
    V tweak;
    bool useGameLeft = false;
    float gameLeft = 0, magazine = 0, magazineOut = 0, pump = 0;
    Joint gameHand;
};

inline V magazineShift(const Hold& hold, float out) {
    V along = hold.magLow - hold.magTop;
    return along * (0.3f * out / std::max(feel::size(along), 1e-4f));
}
inline V sightAt(const Fit& f) { return stretch({0, f.hold.sight, f.hold.sightRear}, f.scale); }

inline Joint aimed(const Fit& f, V tweak) {
    V sight = sightAt(f);
    float depth = std::max(f.hold.style == Wrist ? 0.085f : 0.092f, 0.026f + sight.z - f.hold.rear * f.scale.z);
    return {V{0, -sight.y, depth - sight.z} + tweak, {}};
}

inline Joint lowered(const Fit& f) {
    const Stance& s = stances[f.hold.stance];
    Q turn = feel::euler(s.hipTurn);
    return {s.hip - feel::turn(turn, stretch(f.hold.gripTop, f.scale)), turn};
}

inline Pose limited(Pose p) {
    p.move = {std::clamp(p.move.x, -0.012f, 0.012f), std::clamp(p.move.y, -0.05f, 0.012f), std::clamp(p.move.z, -0.009f, 0.012f)};
    p.turn = {std::clamp(p.turn.x, -14.f, 30.f), std::clamp(p.turn.y, -35.f, 35.f), std::clamp(p.turn.z, -35.f, 35.f)};
    return p;
}

inline Joint gunAt(const Fit& f, const Wish& w) {
    const Stance& s = stances[f.hold.stance];
    float raised = feel::smooth(w.ads);
    Pose extra = limited(w.extra);
    float back = extra.move.z < -0.003f ? raised * (extra.move.z + 0.003f) : 0;
    Joint base = mix(lowered(f), aimed(f, w.tweak), raised);
    base.at = base.at + V{0, -0.006f, 0} * (raised * (1 - raised) * 4 * 0.5f);
    base.at.z += 0.003f * raised;
    Pose p = Pose{{extra.move.x, extra.move.y, extra.move.z - back}, extra.turn} + Pose{s.runMove, s.runTurn} * (w.sprint * (1 - raised)) + Pose{s.reloadMove, s.reloadTurn} * (w.reload * (1 - 0.6f * raised));
    V pivot = base.at + feel::turn(base.turn, stretch(f.hold.gripTop, f.scale));
    Joint gun = around(pivot, feel::euler(p.turn), p.move) * base;
    float butt = std::min((gun.at + feel::turn(gun.turn, stretch({0, f.hold.sight, f.hold.rear}, f.scale))).z, (gun.at + feel::turn(gun.turn, stretch({0, f.hold.gripLow.y, f.hold.rear}, f.scale))).z);
    float wrist = (gun * f.right).at.z;
    gun.at.z += std::max({0.f, (0.024f - butt) * raised, (0.045f - wrist) * raised});
    return gun;
}

inline Joint leftOnGun(const Fit& f, const Wish& w) {
    Joint left = f.left;
    left.at.z -= w.pump * f.scale.z;
    if (w.magazine > 0) {
        const Grip& pump = grips[Wrist];
        V palm = stretch(pump.palm, pump.scale);
        Joint hand{pump.left.at - palm + stretch(f.hold.magLow + magazineShift(f.hold, w.magazineOut), f.scale), pump.left.turn};
        left = mix(left, hand, w.magazine);
    }
    if (w.useGameLeft && w.gameLeft > 0) left = mix(left, f.donorToOurs * w.gameHand, w.gameLeft);
    return left;
}

struct Arm { V shoulder; Q upper, fore, hand; };

inline Q follow(Q base, V along) { return feel::unit(between(feel::turn(base, {0, 1, 0}), along) * base); }

inline Arm reach(V shoulder, const Joint& hand, V bend, Q restFore, float upper, float fore) {
    Arm arm;
    V to = hand.at - shoulder;
    float apart = feel::size(to), most = (upper + fore) * 0.96f;
    if (apart > most) shoulder = shoulder + unit(to) * (apart - most), to = hand.at - shoulder, apart = most;
    V line = unit(to), out = unit(bend - line * dot(bend, line));
    float along = (upper * upper - fore * fore + apart * apart) / (2 * std::max(apart, 1e-4f));
    float high = std::sqrt(std::max(upper * upper - along * along, 0.f));
    V elbow = shoulder + line * along + out * high;
    arm.shoulder = shoulder;
    arm.hand = hand.turn;
    arm.fore = follow(hand.turn, hand.at - elbow);
    arm.upper = follow(arm.fore * feel::inverse(restFore), elbow - shoulder);
    return arm;
}

struct Result { Joint gun, gunInHand; Arm right, left; };

inline Result solve(const Fit& f, const Wish& w, float upper, float fore) {
    const Stance& s = stances[f.hold.stance];
    Result r;
    r.gun = gunAt(f, w);
    r.gunInHand = inverse(f.right);
    float raised = feel::smooth(w.ads);
    r.right = reach(feel::mix(s.rightShoulder, s.rightShoulderAim, raised), r.gun * f.right, {0.8f, -0.75f, -0.5f}, restForeRight, upper, fore);
    r.left = reach(feel::mix(s.leftShoulder, s.leftShoulderAim, raised), r.gun * leftOnGun(f, w), {-0.6f, -0.9f, -0.1f}, restForeLeft, upper, fore);
    return r;
}
}
