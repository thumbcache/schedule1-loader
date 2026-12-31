#pragma once
#include "gunpose_look.hpp"

namespace gunpose {
enum Phase { Ready, Open, Load, Close, Swap };
struct Clock {
    Phase phase = Ready;
    float t = 0, length = 1;
    bool empty = true;
    float fired = 9;
    float draw = 9, holster = -1, inspect = -1;
    float flip = 0, pump = 0;
    int look = 0;
    float calm = 1;
};

struct Timing { bool magazine = false; float start = 0.5f, each = 0.5f, end = 0.3f; };

inline void enter(Clock& c, Phase phase, float length) { c.phase = phase, c.t = 0, c.length = std::max(length, 0.05f); }

template <typename More> void follow(Clock& c, const Timing& timing, bool reloading, bool loaded, float dt, More more) {
    if (!reloading) {
        c.phase = Ready, c.t = 0;
        return;
    }
    if (c.phase == Ready) return enter(c, timing.magazine ? Swap : Open, timing.start);
    c.t += dt / c.length;
    if (c.phase == Open && c.t >= 1) enter(c, Load, timing.each);
    if (c.phase == Load && loaded) {
        if (more()) enter(c, Load, timing.each);
        else enter(c, Close, timing.end + 0.05f);
    }
    if (c.phase == Load && c.t > 1.25f) enter(c, Close, timing.end);
    c.t = std::min(c.t, 1.3f);
}

struct Parts {
    float bolt = 0, slide = 0, lever = 0, hinge = 0, flip = 0, spin = 0;
    V magazine, magazineTurn;
};

inline constexpr Step swapLeft[] = {{0, Rest}, {0.11f, Mag}, {0.64f, Mag}, {0.82f, Rest}};
inline constexpr Step swapSlide[] = {{0, Rest}, {0.11f, Mag}, {0.62f, Mag}, {0.73f, Handle}, {0.87f, Handle}, {1, Rest}};
inline constexpr Step swapBolt[] = {{0.62f, Rest}, {0.73f, Handle}, {0.87f, Handle}, {1, Rest}};
inline constexpr Step cycleBolt[] = {{0.14f, Rest}, {0.32f, Handle}, {0.74f, Handle}, {0.95f, Rest}};
inline constexpr Step openAway[] = {{0, Rest}, {1, Pouch}};
inline constexpr Step openBreak[] = {{0.5f, Rest}, {1, Pouch}};
inline constexpr Step openCylinder[] = {{0, Rest}, {0.3f, Crane}, {0.7f, Crane}, {1, Near}};
inline constexpr Step loadShell[] = {{0, Pouch}, {0.46f, Port}, {0.62f, PortIn}, {0.66f, PortIn}, {1, Pouch}};
inline constexpr Step loadRound[] = {{0, Near}, {0.4f, Port}, {0.6f, PortIn}, {0.68f, PortIn}, {1, Near}};
inline constexpr Step closeAway[] = {{0, Pouch}, {0.95f, Rest}};
inline constexpr Step closeBreak[] = {{0, Pouch}, {0.5f, Rest}};
inline constexpr Step closeCylinder[] = {{0, Near}, {0.4f, Crane}, {0.85f, Crane}, {1, Rest}};
inline constexpr Step drawLeft[] = {{0.3f, Away}, {0.9f, Rest}};
inline constexpr Step holsterLeft[] = {{0, Rest}, {0.55f, Away}};

inline constexpr Beat magazineBeats[] = {{0.12f, 0}, {0.21f, 1}, {0.34f, 2}, {0.42f, 2}, {0.54f, 1}, {0.62f, 0}};
inline constexpr Beat rackBeats[] = {{0.75f, 0}, {0.81f, 1}, {0.84f, 1}, {0.87f, 0}};
inline constexpr Beat boltBeats[] = {{0.36f, 0}, {0.5f, 1}, {0.55f, 1}, {0.7f, 0}};
inline constexpr Beat pumpBeats[] = {{0.25f, 0}, {0.48f, 1}, {0.54f, 1}, {0.8f, 0}};
inline constexpr Beat breakOpen[] = {{0, 0}, {0.55f, 1}};
inline constexpr Beat breakClose[] = {{0.5f, 1}, {0.9f, 0}};

inline float bump(float t, float from, float to) {
    float x = (t - from) / (to - from);
    return x <= 0 || x >= 1 ? 0 : std::sin(x * 3.14159f);
}

inline Clock unrolled(const Hold& h, Clock c) {
    if (c.phase != Swap || h.feed == Box) return c;
    float edge = std::min(0.3f / std::max(c.length, 0.6f), 0.2f);
    if (c.t < edge) return c.phase = Open, c.t /= edge, c;
    if (c.t > 1 - edge) return c.phase = Close, c.t = (c.t - 1 + edge) / edge, c;
    float count = std::max(1.f, std::round(c.length * (1 - 2 * edge) / 0.55f)), at = (c.t - edge) / (1 - 2 * edge) * count;
    return c.phase = Load, c.t = at - std::floor(at), c;
}

inline float cycleOf(const Hold& h, const Clock& c) { return h.cycle > 0 && c.phase == Ready ? c.fired / h.cycle : 2; }

inline void inspectParts(Parts& p, const Hold& h, const Clock& c) {
    const Look& look = lookOf(h, c.look);
    float work = beatAt(look.work, c.inspect) * h.travel * c.calm, view = beatAt(look.view, c.inspect) * c.calm;
    float& part = h.work == SlideOver || h.work == SlideSide ? p.slide : p.bolt;
    part = std::max(part, work);
    if (h.work == LeverRight) p.lever = p.bolt / h.travel;
    p.magazine = p.magazine + (h.magLow - h.magTop) * (beatAt(look.magazine, c.inspect) * c.calm) + V{-0.05f, 0.04f, -0.03f} * view;
    p.magazineTurn = V{-28, 12, 18} * view;
    p.hinge = std::max(p.hinge, beatAt(look.hinge, c.inspect) * c.calm);
    p.flip = beatAt(look.flip, c.inspect) * c.calm;
    p.spin = beatAt(look.spin, c.inspect) * c.calm;
}

inline Parts partsAt(const Hold& h, const Clock& c) {
    Parts p;
    bool automatic = h.stance == Long && h.cycle <= 0;
    if (automatic && c.phase == Ready) p.bolt = bump(c.fired, 0, 0.085f) * 0.06f;
    if (c.phase == Swap && h.feed == Box) {
        float out = beatAt(magazineBeats, c.t);
        V length = h.magLow - h.magTop, pouch{-0.09f, -0.34f, -0.06f};
        p.magazine = length * std::min(out, 1.f) + pouch * std::max(out - 1, 0.f);
        float back = c.empty ? beatAt(rackBeats, c.t) * h.travel : 0;
        (h.work == BoltRight ? p.bolt : p.slide) = back;
    }
    float cycle = cycleOf(h, c);
    if (h.work == BoltRight) p.bolt = std::max(p.bolt, beatAt(boltBeats, cycle) * h.travel);
    if (h.work == PumpSlide || h.work == LeverRight) p.bolt = std::max(c.pump, beatAt(pumpBeats, cycle) * h.travel);
    if (h.work == LeverRight) p.lever = p.bolt / h.travel;
    if (h.feed == Break) p.hinge = c.phase == Open ? beatAt(breakOpen, c.t) : c.phase == Load ? 1 : c.phase == Close ? beatAt(breakClose, c.t) : 0;
    if (c.inspect >= 0) inspectParts(p, h, c);
    return p;
}

inline float drawTime(const Hold& h) { return h.stance == Handgun ? 0.4f : h.stance == Short ? 0.5f : 0.62f; }
inline float holsterTime(const Hold& h) { return h.stance == Handgun ? 0.17f : h.stance == Short ? 0.2f : 0.24f; }

inline Move leftMove(const Hold& h, const Clock& c) {
    if (c.inspect >= 0) return stepAt(lookOf(h, c.look).left, c.inspect);
    if (c.holster >= 0) return stepAt(holsterLeft, c.holster / holsterTime(h));
    if (c.phase == Swap) return h.work == SlideOver && c.empty ? stepAt(swapSlide, c.t) : h.work == SlideSide && c.empty ? stepAt(swapSlide, c.t) : stepAt(swapLeft, c.t);
    if (c.phase == Open) return h.feed == Break ? stepAt(openBreak, c.t) : h.feed == Cylinder ? stepAt(openCylinder, c.t) : stepAt(openAway, c.t);
    if (c.phase == Load) return h.feed == Cylinder ? stepAt(loadRound, c.t) : stepAt(loadShell, c.t);
    if (c.phase == Close) return h.feed == Break ? stepAt(closeBreak, c.t) : h.feed == Cylinder ? stepAt(closeCylinder, c.t) : stepAt(closeAway, c.t);
    return stepAt(drawLeft, c.draw / drawTime(h));
}

inline Move rightMove(const Hold& h, const Clock& c) {
    if (c.inspect >= 0) return stepAt(lookOf(h, c.look).right, c.inspect);
    if (h.work != BoltRight || c.holster >= 0) return {};
    if (c.phase == Swap) return c.empty ? stepAt(swapBolt, c.t) : Move{};
    return stepAt(cycleBolt, cycleOf(h, c));
}

inline Pose rackTilt(const Hold& h) {
    if (h.work == SlideSide) return {{-0.010f, 0.010f, 0.004f}, {-10, -24, -12}};
    if (h.work == BoltRight) return {{-0.010f, 0.007f, 0.005f}, {-9, -8, 30}};
    return h.stance == Handgun ? Pose{{-0.012f, 0.011f, -0.004f}, {-12, -16, 30}} : Pose{{-0.011f, 0.009f, 0.002f}, {-10, -14, 30}};
}

inline Pose tiltOf(const Hold& h, const Stance& s, const Clock& c) {
    Pose life = wander(c.phase == Swap ? c.t * c.length : 0) * 0.6f;
    if (h.feed == Cylinder) return {{-0.012f, 0.012f, 0.004f}, {-16, 14, -4}};
    if (h.feed == Break) return {{-0.010f, 0.010f, 0.004f}, {6, 8, 10}};
    Pose tilt{s.reloadMove, s.reloadTurn};
    if (h.feed == Shells) tilt.turn = s.reloadTurn + V{0, 4, -8};
    float rack = c.phase == Swap && c.empty && h.feed == Box && h.work != NoWork ? feel::smooth((c.t - 0.58f) / 0.15f) : 0;
    return tilt * (1 - rack) + rackTilt(h) * rack + life;
}

inline constexpr feel::Key drawKeys[3][4] = {
    {{0, {{0.012f, -0.075f, -0.012f}, {38, -14, -12}}}, {0.6f, {{-0.0004f, 0.0014f, 0.001f}, {-3.5f, 1, 1.5f}}}, {0.8f, {{0.0002f, -0.0005f, 0}, {1, 0, -0.5f}}}, {1, {}}},
    {{0, {{0.004f, -0.095f, -0.012f}, {30, -34, 24}}}, {0.6f, {{-0.0005f, 0.0012f, 0.001f}, {-2.5f, 2, -2}}}, {0.82f, {{0.0002f, -0.0006f, 0}, {1, -0.5f, 0.5f}}}, {1, {}}},
    {{0, {{0.010f, -0.085f, -0.012f}, {34, -24, 8}}}, {0.6f, {{-0.0004f, 0.0013f, 0.001f}, {-3, 1.5f, -1}}}, {0.82f, {{0.0002f, -0.0005f, 0}, {1, 0, 0.5f}}}, {1, {}}},
};

inline Pose carried(const Hold& h, const Clock& c) {
    if (c.holster >= 0) {
        float t = std::clamp(c.holster / holsterTime(h), 0.f, 1.f), down = t * t * (1.6f - 0.6f * t);
        return drawKeys[h.stance][0].pose * down;
    }
    float t = c.draw / drawTime(h);
    return t >= 1 ? Pose{} : feel::play(drawKeys[h.stance], std::max(t, 0.001f));
}

inline Pose jolt(const Hold& h, const Clock& c) {
    if (c.phase == Swap && h.feed == Box) return Pose{{0, 0.0016f, 0}, {-2.5f, 0, 1}} * bump(c.t, 0.6f, 0.7f) + Pose{{0, 0, -0.0012f}, {-2, 0, 0}} * (c.empty ? bump(c.t, 0.76f, 0.9f) : 0);
    if (c.phase == Load) return Pose{{0, 0.0009f, 0.0006f}, {-1.6f, 0, 0.6f}} * bump(c.t, 0.5f, 0.8f);
    if (c.phase == Close) return Pose{{0, 0.0012f, 0}, {-3, 0, 0}} * bump(c.t, 0.65f, 1);
    float cycle = cycleOf(h, c);
    return Pose{{0.0006f, -0.0008f, -0.0008f}, {1.6f, 1.2f, 2.6f}} * bump(cycle, 0.25f, 0.9f);
}
}
