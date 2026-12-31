#pragma once
#include "gunplay_math.hpp"
#include "gunpose_act.hpp"

namespace gunpose {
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
    Clock clock;
};

inline V sightAt(const Fit& f) { return stretch({0, f.hold.sight, f.hold.sightRear}, f.scale); }

inline Joint aimed(const Fit& f, V tweak) {
    V sight = sightAt(f);
    float depth = std::max(f.hold.style == Wrist ? 0.085f : 0.092f, 0.026f + sight.z - f.hold.rear * f.scale.z);
    return {V{0, -sight.y, depth - sight.z} + tweak, {}};
}

constexpr float converge = 25;

inline Q towardsMiddle(const Fit& f, V hip, float roll) {
    float ahead = converge * f.scale.z, up = hip.y + (f.hold.sight - f.hold.gripTop.y) * f.scale.y;
    return feel::euler({std::atan2(up, ahead) * feel::degrees, -std::atan2(hip.x, ahead) * feel::degrees, roll});
}

inline Joint lowered(const Fit& f) {
    const Stance& s = stances[f.hold.stance];
    Q turn = towardsMiddle(f, s.hip, s.hipRoll);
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
    Pose p = Pose{{extra.move.x, extra.move.y, extra.move.z - back}, extra.turn} + Pose{s.runMove, s.runTurn} * (w.sprint * (1 - raised)) + tiltOf(f.hold, s, w.clock) * (w.reload * (1 - 0.6f * raised));
    p = p + jolt(f.hold, w.clock) * (1 - 0.7f * raised) + carried(f.hold, w.clock);
    if (w.clock.inspect >= 0) p = p + posed(lookOf(f.hold, w.clock.look), w.clock.inspect) * (w.clock.calm * (1 - raised));
    V pivot = base.at + feel::turn(base.turn, stretch(f.hold.gripTop, f.scale));
    Joint gun = around(pivot, feel::euler(p.turn), p.move) * base;
    float butt = std::min((gun.at + feel::turn(gun.turn, stretch({0, f.hold.sight, f.hold.rear}, f.scale))).z, (gun.at + feel::turn(gun.turn, stretch({0, f.hold.gripLow.y, f.hold.rear}, f.scale))).z);
    float wrist = (gun * f.right).at.z;
    gun.at.z += std::max({0.f, (0.024f - butt) * raised, (0.045f - wrist) * raised});
    return gun;
}

inline Q facing(V fingers, V palm) {
    V y = unit(fingers), z = unit(palm - y * dot(palm, y)), x = cross(y, z);
    float t = x.x + y.y + z.z;
    if (t > 0) return feel::unit(Q{y.z - z.y, z.x - x.z, x.y - y.x, 1 + t});
    if (x.x > y.y && x.x > z.z) return feel::unit(Q{1 + x.x - y.y - z.z, y.x + x.y, z.x + x.z, y.z - z.y});
    if (y.y > z.z) return feel::unit(Q{y.x + x.y, 1 + y.y - x.x - z.z, z.y + y.z, z.x - x.z});
    return feel::unit(Q{z.x + x.z, z.y + y.z, 1 + z.z - x.x - y.y, x.y - y.x});
}
inline Joint grasp(V point, V fingers, V palm, V inHand) {
    Q turn = facing(fingers, palm);
    return {point - feel::turn(turn, inHand), turn};
}
constexpr V leftGrasp{0.004f, 0.0165f, 0.0085f}, leftPinch{0.005f, 0.021f, 0.009f}, rightGrasp{-0.003f, 0.018f, 0.0095f};
constexpr V flipPivot{-0.0079f, 0.019f, 0};
constexpr float flipOpen = 75, leverOpen = -49, breakOpenTurn = 32;

inline V swung(V point, V pivot, Q turn) { return pivot + feel::turn(turn, point - pivot); }

inline Joint hinged(const Fit& f, const Joint& hand, float degrees) {
    return around(stretch(f.hold.hinge, f.scale), feel::euler({degrees, 0, 0}), {}) * hand;
}

inline Joint leftAt(const Fit& f, Spot spot, const Parts& p, const Clock& c, const Joint& gun) {
    const Hold& h = f.hold;
    if (spot == Rest) {
        Joint rest = f.left;
        if (h.work == PumpSlide) rest.at.z -= p.bolt * f.scale.z;
        return h.feed == Break ? hinged(f, rest, breakOpenTurn * p.hinge) : rest;
    }
    if (spot == Away) return inverse(gun) * Joint{{-0.050f, -0.105f, 0.050f}, grips[Wrist].left.turn};
    if (spot == Pouch) return inverse(gun) * Joint{{-0.034f, -0.086f, 0.062f}, grips[Wrist].left.turn};
    if (spot == Mag) {
        V palm = stretch(grips[Wrist].palm, grips[Wrist].scale);
        return Joint{stretch(h.magLow + p.magazine, f.scale), feel::euler(p.magazineTurn)} * Joint{grips[Wrist].left.at - palm, grips[Wrist].left.turn};
    }
    if (spot == Handle) {
        V at = stretch(h.handle - V{0, 0, p.slide}, f.scale);
        return h.work == SlideSide ? grasp(at, {0.35f, 0.25f, 0.9f}, {0.9f, -0.35f, -0.2f}, leftGrasp) : grasp(at, {0.9f, 0.1f, 0.35f}, {0.1f, -1, 0.1f}, leftGrasp);
    }
    if (h.feed == Cylinder) {
        Q turn = feel::euler({0, 0, flipOpen * c.flip});
        V middle = swung({0.0015f, 0.042f, 0}, flipPivot, turn);
        if (spot == Crane) return grasp(stretch(middle + feel::turn(turn, {-0.02f, 0, 0}), f.scale), {0.3f, 0.45f, 0.8f}, {0.85f, -0.4f, 0}, leftGrasp);
        float back = spot == PortIn ? -0.05f : spot == Port ? -0.085f : -0.16f;
        V aside = spot == Near ? V{-0.05f, -0.07f, 0} : V{};
        return grasp(stretch(V{middle.x, middle.y, back} + aside, f.scale), {0.35f, 0.2f, 0.9f}, {0.75f, -0.65f, 0}, leftPinch);
    }
    if (h.feed == Break) {
        V at = h.port + V{0, 0, spot == PortIn ? -0.005f : -0.06f};
        return hinged(f, grasp(stretch(at, f.scale), {0.45f, -0.1f, 0.9f}, {0.4f, -0.9f, 0}, leftPinch), breakOpenTurn * p.hinge);
    }
    if (spot == Port || spot == PortIn) {
        V at = h.port + (spot == Port ? V{-0.01f, -0.05f, -0.03f} : V{});
        return grasp(stretch(at, f.scale), {0.45f, 0.3f, 0.85f}, {0.15f, 1, -0.3f}, leftPinch);
    }
    return f.left;
}

inline Joint rightAt(const Fit& f, Spot spot, const Parts& p) {
    if (spot == Handle) return grasp(stretch(f.hold.handle - V{0, 0, p.bolt}, f.scale), {-0.45f, 0.35f, 0.85f}, {-0.85f, 0.1f, -0.5f}, rightGrasp);
    return f.hold.work == LeverRight ? hinged(f, f.right, leverOpen * p.lever) : f.right;
}

inline Joint blended(const Joint& a, const Joint& b, const Move& m, V bow) {
    if (m.from == m.to) return a;
    Joint j = mix(a, b, m.mix);
    j.at = j.at + bow * (4 * m.mix * (1 - m.mix));
    return j;
}

constexpr V leftBow{-0.024f, 0.006f, 0}, leftBowUnder{-0.03f, -0.02f, 0}, rightBow{0.045f, 0, 0}, rightBowBack{0.04f, -0.024f, -0.02f};
constexpr V leftLetGo{-0.02f, -0.003f, 0}, rightLetGo{0.012f, -0.006f, 0};

inline Joint leftBy(const Fit& f, const Clock& c, const Parts& p, const Joint& gun) {
    Move m = leftMove(f.hold, c);
    bool over = (m.from == Handle || m.to == Handle) && m.from != m.to;
    return blended(leftAt(f, m.from, p, c, gun), leftAt(f, m.to, p, c, gun), m, !over ? V{-0.005f, -0.004f, 0} : f.hold.under ? leftBowUnder : leftBow);
}

inline Joint rightBy(const Fit& f, const Clock& c, const Parts& p) {
    Move m = rightMove(f.hold, c);
    return blended(rightAt(f, m.from, p), rightAt(f, m.to, p), m, f.hold.cycle > 0 ? rightBowBack : rightBow);
}

inline Clock plain(Clock c) { return c.inspect = -1, c; }
inline bool fading(const Clock& c) { return c.inspect >= 0 && c.calm < 1; }

inline Joint faded(const Joint& rest, const Joint& hand, float calm, V bow) {
    Joint j = mix(rest, hand, calm);
    float apart = std::min(feel::size(rest.at - hand.at) / 0.02f, 1.f);
    j.at = j.at + bow * (4 * calm * (1 - calm) * apart);
    return j;
}

inline Joint leftOnGun(const Fit& f, const Wish& w, const Parts& p, const Joint& gun) {
    Joint hand = leftBy(f, w.clock, p, gun);
    return fading(w.clock) ? faded(leftBy(f, plain(w.clock), p, gun), hand, w.clock.calm, leftLetGo) : hand;
}

inline Joint rightOnGun(const Fit& f, const Wish& w, const Parts& p) {
    Joint hand = rightBy(f, w.clock, p);
    return fading(w.clock) ? faded(rightBy(f, plain(w.clock), p), hand, w.clock.calm, rightLetGo) : hand;
}

inline float offRest(const Move& m) { return (m.from == Rest ? 0 : 1 - m.mix) + (m.to == Rest ? 0 : m.mix); }

struct Arm { V shoulder; Q upper, fore, hand; };

inline Q follow(Q base, V along) { return feel::unit(between(feel::turn(base, {0, 1, 0}), along) * base); }

struct Elbows {
    V out[2];
    bool known = false;
    float dt = 0;
};

inline V eased(V out, V before, V line, float dt) {
    V flat = before - line * dot(before, line);
    if (feel::size(flat) < 0.05f) return out;
    flat = unit(flat);
    float along = std::clamp(dot(flat, out), -1.f, 1.f), turn = std::acos(along) * (1 - std::exp(-9 * dt));
    V side = out - flat * along;
    if (feel::size(side) < 1e-4f) side = cross(line, flat) * (along < 0 ? 1.f : 0.f);
    return feel::size(side) < 1e-6f ? out : unit(flat * std::cos(turn) + unit(side) * std::sin(turn));
}

inline float strain(V elbow, const Joint& hand, V fingers) {
    float bent = std::acos(std::clamp(dot(fingers, unit(hand.at - elbow)), -1.f, 1.f)), cost = bent * bent;
    for (int i = 0; i < 4; i++) {
        V p = feel::mix(elbow, hand.at, i * 0.22f);
        float close = std::max(0.f, 0.048f - feel::size(p)) / 0.01f, high = p.z > 0 ? std::max(0.f, p.y + 0.024f) / 0.01f : 0;
        cost += 2 * close * close + 0.6f * high * high;
    }
    return cost;
}

inline V easiest(V shoulder, V line, float along, float high, const Joint& hand, V bend) {
    constexpr int steps = 40;
    V down = unit(bend - line * dot(bend, line)), side = cross(line, down), fingers = feel::turn(hand.turn, {0, 1, 0});
    auto at = [&](float i) { return down * std::cos(i * 6.2831853f / steps) + side * std::sin(i * 6.2831853f / steps); };
    auto cost = [&](int i) { return strain(shoulder + line * along + at(float(i)) * high, hand, fingers) + 0.35f * (1 - std::cos(i * 6.2831853f / steps)); };
    int best = 0;
    float least = cost(0);
    for (int i = 1; i < steps; i++)
        if (float c = cost(i); c < least) least = c, best = i;
    float before = cost(best - 1), after = cost(best + 1), curve = before - 2 * least + after;
    return at(best + (curve > 1e-6f ? std::clamp((before - after) / (2 * curve), -0.5f, 0.5f) : 0));
}

inline Arm reach(V shoulder, const Joint& hand, V bend, Q restFore, float upper, float fore, Elbows* elbows = nullptr, int side = 0) {
    Arm arm;
    V to = hand.at - shoulder;
    float apart = feel::size(to), most = (upper + fore) * 0.96f;
    if (apart > most) shoulder = shoulder + unit(to) * (apart - most), to = hand.at - shoulder, apart = most;
    V line = unit(to);
    float along = (upper * upper - fore * fore + apart * apart) / (2 * std::max(apart, 1e-4f));
    float high = std::sqrt(std::max(upper * upper - along * along, 0.f));
    V out = easiest(shoulder, line, along, high, hand, bend);
    if (elbows && elbows->known) out = eased(out, elbows->out[side], line, elbows->dt);
    if (elbows) elbows->out[side] = out;
    V elbow = shoulder + line * along + out * high;
    arm.shoulder = shoulder;
    arm.hand = hand.turn;
    arm.fore = follow(hand.turn, hand.at - elbow);
    arm.upper = follow(arm.fore * feel::inverse(restFore), elbow - shoulder);
    return arm;
}

struct Result {
    Joint gun, gunInHand, leftHand, rightHand;
    Arm right, left;
    Parts parts;
    float leftOff = 0, rightOff = 0;
};

inline Result solve(const Fit& f, const Wish& wish, float upper, float fore, const Joint* leftNow = nullptr, const Joint* rightNow = nullptr, Elbows* elbows = nullptr) {
    Wish w = wish;
    w.clock = unrolled(f.hold, wish.clock);
    const Stance& s = stances[f.hold.stance];
    Result r;
    r.parts = partsAt(f.hold, w.clock);
    w.clock.flip = std::max(w.clock.flip, r.parts.flip);
    r.gun = gunAt(f, w);
    r.rightHand = rightNow ? *rightNow : rightOnGun(f, w, r.parts);
    r.leftHand = leftNow ? *leftNow : leftOnGun(f, w, r.parts, r.gun);
    r.gunInHand = inverse(r.rightHand);
    r.leftOff = offRest(leftMove(f.hold, w.clock)), r.rightOff = offRest(rightMove(f.hold, w.clock));
    if (fading(w.clock)) {
        float left = offRest(leftMove(f.hold, plain(w.clock))), right = offRest(rightMove(f.hold, plain(w.clock)));
        r.leftOff = left + (r.leftOff - left) * w.clock.calm, r.rightOff = right + (r.rightOff - right) * w.clock.calm;
    }
    float raised = feel::smooth(w.ads);
    r.right = reach(feel::mix(s.rightShoulder, s.rightShoulderAim, raised), r.gun * r.rightHand, {0.8f, -0.75f, -0.5f}, restForeRight, upper, fore, elbows, 0);
    r.left = reach(feel::mix(s.leftShoulder, s.leftShoulderAim, raised), r.gun * r.leftHand, {-0.6f, -0.9f, -0.1f}, restForeLeft, upper, fore, elbows, 1);
    if (elbows) elbows->known = true;
    return r;
}

struct Settle {
    Joint last, from;
    float left = 0;
    bool known = false;
    Joint step(const Joint& target, float dt) {
        float jump = known ? feel::size(target.at - last.at) : 0;
        if (jump > 0.004f + 0.9f * dt) from = last, left = settleTime;
        left = std::max(left - dt, 0.f);
        last = left > 0 ? mix(target, from, feel::smooth(left / settleTime)) : target;
        known = true;
        return last;
    }
    static constexpr float settleTime = 0.14f;
};
}
