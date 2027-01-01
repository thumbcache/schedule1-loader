#include "breakin_core.hpp"
#include "moves_math.hpp"

namespace breakin {
using moves::handOn;
using use::during;
using use::mix;
using use::ramp;

static Q flatFoot(float yaw = 0, float pitch = 0) {
    Q turn = use::euler({pitch, yaw, 0});
    return moves::footOn(use::turn(turn, {0, -0.49f, 0.87f}), use::turn(turn, {0, 0.87f, 0.49f}));
}

static void shoulderTo(Figure& f, int side, V goal) {
    f.hips = {};
    moves::Body b = moves::build(f);
    f.hips = goal - moves::boneAt(b, side > 0 ? moves::RightArm : moves::LeftArm);
}

static void stand(Figure& f, float wide, float apart, float lead) {
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f, ahead = lead * mirror * apart;
        f.foot[i] = {{f.hips.x * 0.6f + mirror * wide, moves::sizes.sole, f.hips.z * 0.4f + ahead}, {f.hips.x + mirror * 0.3f, 0.7f, f.hips.z + 1.2f}, flatFoot(mirror * 10)};
    }
}

static void hang(Figure& f, int i, float forward = 0.08f) {
    float mirror = i ? 1.f : -1.f;
    f.hand[i] = {f.hips + V{mirror * 0.3f, 0.02f, forward}, f.hips + V{mirror * 0.6f, 0.2f, -0.6f}, handOn({0, -1, 0.15f}, {-mirror, 0, 0})};
}

float gapOf(Kind kind, int style) {
    switch (kind) {
    case Kind::Lock: return 0.5f;
    case Kind::Ram: return 0.55f;
    case Kind::Kick: return 0.82f;
    case Kind::Smash: return style < 2 ? 0.44f : 0.82f;
    case Kind::Pull: return 0.5f;
    case Kind::Pry: return 0.5f;
    default: return 0.48f;
    }
}

Tools toolsOf(Kind kind) {
    if (kind == Kind::Lock) return {true, {Tension, Pick}};
    if (kind == Kind::Pry) return {true, {-1, Bar}};
    return {};
}

use::Place toolIn(int kind) {
    Q along = use::yz({0, 0, -1}, {0, 1, 0});
    return {{0, kind == Bar ? 0.08f : 0.085f, 0.026f}, along};
}

V tipOf(int kind) {
    V tip = kind == Pick ? V{0, 0.0046f, 0.105f} : kind == Tension ? V{0.0094f, 0, 0.101f} : V{0, 0.02f, 0.167f};
    use::Place in = toolIn(kind);
    return in.at + use::turn(in.facing, tip);
}
static V tipAt(int kind, V goal, Q hand) { return goal - use::turn(hand, tipOf(kind)); }

static Figure neutral() {
    Figure f;
    f.hips = {0, 0.93f, 0};
    stand(f, 0.1f, 0.05f, 1);
    hang(f, 0), hang(f, 1);
    return f;
}

V standingEye() { return eyeOf(neutral()); }

static Figure reaching(const Job& job, const Beat& beat) {
    const Reach& r = job.reach;
    V base = standOf(r);
    Pose p = armAt(r, beat);
    int i = r.side > 0;
    Figure f;
    float aside = ramp(r.shoulder.z, -0.19f, -0.07f);
    f.pelvis = use::euler({mix(9, 3, aside), r.side * mix(-14, -52, aside), 0}), f.back = {mix(10, 4, aside), r.side * mix(-8, -16, aside), r.side * -3.f};
    shoulderTo(f, r.side, p.shoulder - base);
    V palm = use::unit(V{0, 0, -1} + p.along * p.along.z, {0, -1, 0});
    f.hand[i] = {p.wrist - base, p.elbow - base, handOn(p.along, palm)};
    if (r.braced) f.hand[1 - i] = {r.brace - base, r.brace - base + V{-r.side * 0.25f, -0.4f, -0.15f}, handOn({r.side * 0.25f, 0.95f, 0.05f}, {0, 0, 1})};
    else {
        V down = moves::boneAt(moves::build(f), i ? moves::LeftArm : moves::RightArm) + V{r.side * -0.1f, -0.46f, 0.02f};
        f.hand[1 - i] = {down, down + V{r.side * -0.4f, 0.25f, -0.5f}, handOn({0, -1, 0.15f}, {(float)r.side, 0, 0})};
    }
    stand(f, 0.13f, 0.11f, -(float)r.side);
    float toes = std::max(0.f, f.hips.y - 0.87f);
    for (int k = 0; k < 2; k++) f.foot[k].end.z += f.hips.z * 0.4f, f.foot[k].end.y += toes, f.foot[k].facing = flatFoot(k ? 10 : -10, toes * 220);
    for (auto& foot : f.foot) foot.bend = f.hips + V{r.side * -mix(0.6f, 1.2f, aside), -0.2f, mix(0.7f, 0.1f, aside)};
    f.look = {std::clamp((p.shoulder.y + 0.2f - r.grip.y) * 40, -10.f, 30.f), std::clamp((r.grip.x - p.shoulder.x) * 40, -30.f, 30.f) + r.side * 44 * aside, r.side * 6.f};
    f.curl = mix(26, 48, beat.s) + beat.turned * 14;
    return f;
}

static float jitter(float t, float seed) { return std::sin(t * 7.3f + seed) * 0.5f + std::sin(t * 12.7f + seed * 2.3f) * 0.3f + std::sin(t * 21.1f + seed * 1.7f) * 0.2f; }

static Figure picking(const Job& job, float share, float time) {
    float high = std::clamp(-job.floor, 0.7f, 1.35f), work = during(share, 0.05f, 0.14f, 0.86f, 0.92f), last = ramp(share, 0.9f, 0.98f);
    float busy = work * (0.35f + 0.65f * ramp(std::sin(time * 2.1f), -0.3f, 0.5f));
    V lock{0, high, gapOf(Kind::Lock)};
    Figure f;
    f.pelvis = use::euler({10, 8, 0}), f.back = {24, -6 + jitter(time * 0.3f, 4) * 2, 0}, f.look = {12, 0, 7 + jitter(time * 0.4f, 1) * 3};
    f.hips = {-0.04f, std::clamp(high - 0.44f, 0.42f, 0.86f) + jitter(time * 0.25f, 2) * 0.006f, -0.06f};
    f.foot[0] = {{-0.15f, moves::sizes.sole, 0.2f}, {-0.3f, 0.75f, 1.2f}, flatFoot(-8)};
    float back = ramp(0.86f - f.hips.y, 0, 0.3f);
    f.foot[1] = {{0.13f, moves::sizes.sole + 0.05f * back, mix(-0.12f, -0.34f, back)}, {0.25f, 0.25f, 1.1f}, flatFoot(10, 42 * back)};
    V pick = lock + V{jitter(time, 0) * 0.0015f, 0.003f + jitter(time, 3) * 0.002f, 0.006f + std::sin(time * 4.7f) * 0.008f} * busy;
    V hold = lock + V{0, -0.007f, 0.004f};
    float roll = jitter(time * 0.8f, 5) * 8 * busy + last * 55, bend = jitter(time * 0.4f, 8) * 4 * work + last * 38;
    Q right = use::around({0, 0, 1}, -roll) * handOn({-0.2f, -0.08f - jitter(time * 0.9f, 7) * 0.05f * busy, 1}, {-0.75f, -0.6f, 0}), left = use::around({0, 0, 1}, bend) * handOn({0.25f, 0.42f, 0.88f}, {0.7f, -0.5f, 0.1f});
    f.hand[1] = {tipAt(Pick, pick, right), {0.42f, high - 0.3f, 0.05f}, right};
    f.hand[0] = {tipAt(Tension, hold, left), {-0.42f, high - 0.35f, 0.05f}, left};
    f.curl = 42;
    return f;
}

struct Swing { float back = 0, hit = 0; };
static Swing swingAt(const Job& job, float share, float wind, float strike, float away) {
    Swing best;
    for (auto& b : blows(job)) {
        float t = (share - b.at) * job.seconds;
        float hit = t < 0 ? ramp(t, -strike, 0) : 1 - ramp(t, 0.05f, away);
        float back = ramp(t, -wind, -strike) * (1 - ramp(t, -strike, -strike * 0.25f));
        best.hit = std::max(best.hit, hit), best.back = std::max(best.back, back);
    }
    return best;
}

static Figure ramming(const Job& job, float share, float time) {
    Swing s = swingAt(job, share, 0.62f, 0.2f, 0.4f);
    float gap = gapOf(Kind::Ram);
    Figure f;
    f.pelvis = use::euler({6 + s.hit * 8, -50 - s.hit * 8 + s.back * 12, 0}), f.back = {8 + s.hit * 8, -14.f - s.hit * 8, 0}, f.look = {4, 46, 0};
    float z = mix(gap - 0.24f - s.back * 0.2f, gap - 0.085f, s.hit);
    shoulderTo(f, 1, {0.02f, 1.36f - s.back * 0.03f - s.hit * 0.04f + std::sin(time * 3) * 0.004f, z});
    moves::Body b = moves::build(f);
    V chest = moves::boneAt(b, moves::Spine2), ahead = use::turn(b.turn[moves::Spine2], {0, 0, 1}), right = use::turn(b.turn[moves::Spine2], {1, 0, 0});
    f.hand[1] = {chest + ahead * 0.21f + right * 0.03f + V{0, -0.06f, 0}, chest - right * 0.05f + ahead * 0.15f + V{0, -0.7f, 0}, handOn(-right + V{0, 0.3f, 0}, -ahead)};
    f.hand[0] = {chest + ahead * 0.25f + right * 0.08f + V{0, -0.13f, 0}, chest - right * 0.35f + ahead * 0.1f + V{0, -0.3f, 0}, handOn(right + V{0, 0.2f, 0}, -ahead)};
    float push = s.hit - s.back;
    f.foot[1] = {{0.12f, moves::sizes.sole, 0.12f + push * 0.03f}, f.hips + V{0.3f, -0.2f, 1}, flatFoot(-20)};
    f.foot[0] = {{-0.16f, moves::sizes.sole + s.hit * 0.03f, -0.3f}, f.hips + V{-0.5f, -0.2f, 0.9f}, flatFoot(-50, s.hit * 24)};
    f.curl = 70;
    return f;
}

static Figure kicking(const Job& job, float share, float time) {
    Swing s = swingAt(job, share, 0.6f, 0.17f, 0.45f);
    float up = std::max(s.back, s.hit), high = std::clamp(-job.floor - 0.12f, 0.6f, 0.95f);
    Figure f;
    f.pelvis = use::euler({up * -14 - s.hit * 8, up * -10, 0}), f.back = {6 + up * 10 + s.hit * 8, up * 12, 0}, f.look = {8 + up * 4, 0, 0};
    f.hips = {-0.03f - up * 0.05f, 0.88f + s.hit * 0.015f + std::sin(time * 3) * 0.003f, -0.04f - s.back * 0.05f + s.hit * 0.1f};
    V rest{0.13f, moves::sizes.sole, -0.14f}, knee{0.1f, 0.62f, 0.2f}, door{0.05f, high, gapOf(Kind::Kick) - moves::sizes.sole - 0.005f};
    V foot = mix(mix(rest, knee, s.back), door, s.hit);
    f.foot[1] = {foot, {0.24f, 1.5f, 0.75f}, use::mix(flatFoot(8), flatFoot(4, -72), use::clamp01(s.back * 0.45f + s.hit))};
    f.foot[0] = {{-0.12f, moves::sizes.sole, 0.02f}, {-0.3f, 0.5f, 1.2f}, flatFoot(-18)};
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f;
        f.hand[i] = {f.hips + V{mirror * (0.3f + up * 0.05f), 0.24f + up * 0.1f, 0.18f - (i ? up * 0.14f : up * -0.06f)}, f.hips + V{mirror * 0.7f, 0.1f, -0.4f}, handOn({mirror * -0.2f, 0.5f, 0.8f}, {-mirror, 0, 0.2f})};
    }
    f.curl = 78;
    return f;
}

static Figure pulling(const Job& job, float share, float time) {
    Swing s = swingAt(job, share, 0.5f, 0.16f, 0.4f);
    float high = std::clamp(-job.floor, 0.7f, 1.15f), away = s.hit;
    Figure f;
    f.pelvis = use::euler({14 - away * 13, 6, 0}), f.back = {14 - away * 9, 0, 0}, f.look = {12, 0, 0};
    f.hips = {-0.02f, 0.84f - away * 0.05f - s.back * 0.02f + std::sin(time * 3) * 0.003f, 0.05f - away * 0.05f + s.back * 0.02f};
    stand(f, 0.14f, 0.13f, -1);
    V handle{0.05f, high, gapOf(Kind::Pull) - 0.075f};
    f.hand[1] = {handle + V{0.02f, -0.02f, -away * 0.02f}, {0.4f, high - 0.25f, -0.1f}, handOn({-0.5f, 0.1f, 0.85f}, {0, 0.95f, -0.1f})};
    f.hand[0] = {{-0.2f, high + 0.24f, gapOf(Kind::Pull) - 0.045f}, {-0.45f, high - 0.1f, 0}, handOn({0.15f, 0.95f, 0.1f}, {0, 0, 1})};
    f.curl = 52;
    return f;
}

static Figure prying(const Job& job, float share, float time) {
    float high = std::clamp(-job.floor, 1.f, 1.45f), work = during(share, 0.12f, 0.22f, 0.86f, 0.92f), last = ramp(share, 0.91f, 0.97f);
    float rock = std::sin(time * 5.2f) * work * (0.5f + 0.5f * ramp(jitter(time * 0.3f, 2), -0.4f, 0.4f)) + last * 1.8f;
    V gap{0, high, gapOf(Kind::Pry)};
    Figure f;
    f.pelvis = use::euler({7, 10, 0}), f.back = {10 + rock * 2, -8, 0}, f.look = {14, 0, 5};
    f.hips = {-0.03f, 0.89f, -0.07f - rock * 0.012f};
    stand(f, 0.13f, 0.12f, -1);
    Q right = use::around({1, 0, 0}, rock * 9) * handOn({-0.35f, -0.4f, 0.85f}, {-0.5f, -0.75f, -0.3f});
    f.hand[1] = {tipAt(Bar, gap + V{0, 0, 0.008f * work}, right), {0.5f, high - 0.2f, 0}, right};
    f.hand[0] = {{-0.16f, high - 0.12f, gapOf(Kind::Pry) - 0.045f}, {-0.45f, high - 0.45f, 0}, handOn({0.3f, 0.9f, 0.1f}, {0, 0, 1})};
    f.curl = 55;
    return f;
}

static Figure rummaging(const Job& job, float, float time) {
    float high = std::clamp(-job.floor, 0.6f, 1.1f);
    Figure f;
    f.pelvis = use::euler({24, 0, 0}), f.back = {22, jitter(time * 0.35f, 1) * 7, 0}, f.look = {14, jitter(time * 0.4f, 6) * 12, 0};
    f.hips = {0, 0.82f, -0.2f};
    stand(f, 0.15f, 0.08f, 1);
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f, t = time * 0.6f + i * 2.4f;
        f.hand[i] = {{mirror * 0.15f + jitter(t, i * 3.f) * 0.07f, high + 0.04f + std::max(0.f, jitter(t * 1.2f, 2)) * 0.05f, 0.33f + jitter(t * 0.8f, 5) * 0.05f}, {mirror * 0.5f, high - 0.1f, -0.2f}, handOn({mirror * -0.15f, -0.4f, 0.9f}, {0, -0.9f, -0.4f})};
    }
    f.curl = 34;
    return f;
}

static Figure kneeling(const Job& job, float share, float time) {
    Figure f = picking(job, share, time);
    float high = std::clamp(-job.floor, 0.7f, 1.35f), down = ramp(1.2f - high, 0, 0.15f);
    if (down <= 0) return f;
    f.hips.y = mix(f.hips.y, 0.5f + std::max(0.f, high - 1) * 0.5f, down), f.hips.z = mix(f.hips.z, -0.1f, down);
    f.pelvis = use::euler({mix(10, 2, down), 4, 0}), f.back = f.back * mix(1, 0.35f, down), f.look = {mix(12, 2, down), 0, f.look.z};
    f.foot[0].end = mix(f.foot[0].end, V{-0.16f, moves::sizes.sole, 0.24f}, down);
    f.foot[1] = {mix(f.foot[1].end, V{0.13f, 0.13f, -0.46f}, down), {0.2f, -0.5f, 0.6f}, flatFoot(6, 62 * down)};
    return f;
}

static Figure listening(const Job& job, float share, float time) {
    Figure f = picking(job, share, time);
    float ear = during(share, 0.08f, 0.2f, 0.84f, 0.92f);
    f.look = {4 + jitter(time * 0.3f, 2) * 2, 48 * ear, 14 * ear}, f.back.y -= 12 * ear, f.back.z += 5 * ear;
    f.foot[0].end.x -= 0.05f, f.foot[1].end.x += 0.05f;
    return f;
}

static Figure shoving(const Job& job, float share, float time) {
    Swing s = swingAt(job, share, 0.62f, 0.2f, 0.4f);
    float gap = gapOf(Kind::Ram);
    Figure f;
    f.pelvis = use::euler({8 + s.hit * 12 - s.back * 8, 0, 0}), f.back = {8 + s.hit * 6 - s.back * 6, 0, 0}, f.look = {-6, 0, 0};
    f.hips = {0, 0.88f - s.hit * 0.02f + std::sin(time * 3) * 0.003f, -0.1f - s.back * 0.08f + s.hit * 0.07f};
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f;
        V ready{mirror * 0.2f, 1.2f, gap - 0.27f - s.back * 0.08f}, door{mirror * 0.17f, 1.27f, gap - 0.05f};
        f.hand[i] = {mix(ready, door, s.hit), {mirror * 0.6f, 0.9f, -0.2f}, handOn({mirror * -0.12f, 0.98f, 0.1f}, {0, 0, 1})};
    }
    f.foot[0] = {{-0.13f, moves::sizes.sole, 0.08f}, {-0.25f, 0.7f, 1.2f}, flatFoot(-8)};
    f.foot[1] = {{0.14f, moves::sizes.sole + 0.045f, -0.4f}, {0.25f, 0.6f, 1.1f}, flatFoot(10, 34)};
    f.curl = 8;
    return f;
}

static Figure charging(const Job& job, float share, float time) {
    Swing s = swingAt(job, share, 0.62f, 0.2f, 0.4f);
    Figure f = ramming(job, share, time);
    V shift{0, -0.05f * s.back, -0.05f * s.back};
    f.hips = f.hips + shift;
    for (auto& hand : f.hand) hand.end = hand.end + shift, hand.bend = hand.bend + shift;
    f.foot[1].end.z += 0.03f * s.hit - 0.07f * s.back, f.foot[0].end.z -= 0.05f * s.back;
    f.look.x += 6 * s.back;
    return f;
}

static Figure sideKicking(const Job& job, float share, float time) {
    Swing s = swingAt(job, share, 0.6f, 0.17f, 0.45f);
    float up = std::max(s.back, s.hit), high = std::clamp(-job.floor - 0.12f, 0.6f, 0.92f);
    Figure f;
    f.pelvis = use::euler({0, -72, 0}) * use::euler({0, 0, up * 6 + s.hit * 14}), f.back = {6, 6 * up, 8 * up + s.hit * 10}, f.look = {6, 58, 0};
    f.hips = {0, 0.88f + std::sin(time * 3) * 0.003f, -0.06f - s.back * 0.04f + s.hit * 0.08f};
    V rest{0.02f, moves::sizes.sole, 0.12f}, knee{-0.06f, 0.56f, 0.16f}, door{0.02f, high, gapOf(Kind::Kick) - moves::sizes.sole - 0.005f};
    f.foot[1] = {mix(mix(rest, knee, s.back), door, s.hit), {-0.75f, 1.35f, 0.45f}, mix(flatFoot(-50), flatFoot(-60) * use::euler({0, 0, 78}), use::clamp01(s.back * 0.4f + s.hit))};
    f.foot[0] = {{-0.05f, moves::sizes.sole, -0.12f}, {-1, 0.5f, 0.25f}, flatFoot(-82)};
    f.hand[1] = {f.hips + V{-0.2f, 0.36f, 0.26f}, f.hips + V{0.2f, 0.05f, 0.5f}, handOn({-0.3f, 0.9f, 0.2f}, {-0.8f, 0, 0.3f})};
    f.hand[0] = {f.hips + V{-0.3f, 0.36f, -0.12f}, f.hips + V{0, 0.05f, -0.6f}, handOn({-0.4f, 0.8f, 0.2f}, {0.2f, 0, 0.9f})};
    f.curl = 78;
    return f;
}

static Figure braced(const Job& job, float share, float time) {
    Swing s = swingAt(job, share, 0.5f, 0.16f, 0.4f);
    Figure f = pulling(job, share, time);
    float set = ramp(share, 0.02f, 0.12f) * (1 - ramp(share, 0.9f, 0.99f));
    f.hips.y += 0.02f * set, f.hips.z -= 0.064f * set, f.pelvis = use::euler({mix(14, 21, set) - s.hit * 13, 5, 0});
    f.foot[0] = {mix(f.foot[0].end, V{-0.12f, 0.46f, gapOf(Kind::Pull) - moves::sizes.sole - 0.01f}, set), {-0.3f, 1.5f, 0.7f}, mix(flatFoot(-10), flatFoot(-6, -66), set)};
    f.foot[1] = {{0.1f, moves::sizes.sole, mix(-0.1f, -0.04f, set)}, {0.25f, 0.7f, 1.2f}, flatFoot(14)};
    return f;
}

static Figure hauling(const Job& job, float share, float time) {
    Swing s = swingAt(job, share, 0.5f, 0.16f, 0.4f);
    float high = std::clamp(-job.floor, 0.7f, 1.15f);
    Figure f = pulling(job, share, time);
    f.pelvis = use::euler({17 - s.hit * 15, 0, 0}), f.hips = {0.02f, 0.82f - s.hit * 0.05f, 0.05f - s.hit * 0.05f};
    f.hand[0] = {V{-0.05f, high - 0.02f, gapOf(Kind::Pull) - 0.095f - s.hit * 0.02f}, {-0.45f, high - 0.3f, -0.1f}, handOn({0.5f, 0.1f, 0.85f}, {0, 0.95f, -0.1f})};
    f.hand[1].end.x += 0.03f;
    f.curl = 60;
    return f;
}

static Figure leaning(const Job& job, float share, float time) {
    Figure f = prying(job, share, time);
    f.hand[0] = {f.hand[1].end + use::turn(f.hand[1].facing, {0, -0.02f, 0}) + V{-0.06f, -0.03f, -0.07f}, {-0.5f, f.hand[1].end.y - 0.3f, 0}, handOn({0.55f, -0.1f, 0.8f}, {0.5f, -0.8f, 0})};
    f.pelvis = use::euler({10, -6, 0}), f.back = {f.back.x + 5, 4, 0};
    f.foot[0].end.z += 0.06f, f.foot[1].end.z -= 0.08f;
    return f;
}

static Figure wedged(const Job& job, float share, float time) {
    Figure f = prying(job, share, time);
    float set = ramp(share, 0.02f, 0.12f) * (1 - ramp(share, 0.9f, 0.99f));
    f.foot[0] = {mix(f.foot[0].end, V{-0.13f, 0.4f, gapOf(Kind::Pry) - moves::sizes.sole - 0.01f}, set), {-0.3f, 1.4f, 0.7f}, mix(flatFoot(-10), flatFoot(-6, -66), set)};
    f.foot[1].end.z = mix(f.foot[1].end.z, -0.05f, set);
    f.hips.z -= 0.03f * set;
    return f;
}

static Figure digging(const Job& job, float share, float time) {
    float high = std::clamp(-job.floor, 0.6f, 1.1f);
    Figure f = rummaging(job, share, time);
    f.pelvis = use::euler({20, -12, 0}), f.back.y -= 10;
    f.hand[0] = {{-0.26f, high + 0.1f, 0.3f}, {-0.6f, high + 0.1f, -0.2f}, handOn({0.1f, 0.3f, 0.95f}, {0, -0.95f, 0.3f})};
    f.hand[1].end.z += 0.03f, f.hand[1].end.y -= 0.03f;
    return f;
}

static Figure tossing(const Job& job, float, float time) {
    Figure f = rummaging(job, 0, time);
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f, turn = std::sin(time * 3.1f + i * 3.14f), out = ramp(turn, 0.1f, 0.95f);
        f.hand[i].end = f.hand[i].end + V{mirror * 0.14f * out, 0.13f * out, -0.05f * out};
    }
    f.back.y += std::sin(time * 3.1f) * 8, f.look.y += std::sin(time * 3.1f) * 10;
    return f;
}

static Figure elbowing(const Job& job, float share, float time) {
    Swing s = swingAt(job, share, 0.45f, 0.14f, 0.34f);
    float high = std::clamp(-job.floor, 1.f, 1.45f), guard = during(share, 0.02f, 0.14f, 0.9f, 0.99f);
    Figure f;
    f.pelvis = use::euler({6, -46 - s.hit * 16 + s.back * 20, 0}), f.back = {6 + s.hit * 6, -14 - s.hit * 16 + s.back * 20, 0}, f.look = {4 + guard * 10, 30 - guard * 50, 0};
    f.hips = {-0.04f, 0.9f, -0.06f - s.back * 0.05f + s.hit * 0.07f};
    stand(f, 0.15f, 0.13f, 1);
    moves::Body b = moves::build(f);
    V shoulder = moves::boneAt(b, moves::RightArm), elbow = mix(shoulder + V{0.06f, -0.17f, 0.12f}, V{0.06f, high, gapOf(Kind::Smash) - 0.04f}, s.hit);
    f.hand[1] = {mix(shoulder + V{-0.14f, -0.12f, 0.24f}, shoulder + V{-0.24f, -0.02f, 0.08f}, s.hit), elbow + (elbow - shoulder) * 2, handOn({-0.95f, 0.15f, 0.1f}, {0, -1, 0})};
    V face = moves::boneAt(b, moves::Head);
    f.hand[0] = {mix(f.hips + V{-0.3f, 0.05f, 0.1f}, face + V{-0.04f, 0.03f, 0.2f}, guard), f.hips + V{-0.6f, 0.2f, 0.2f}, handOn({0.5f, 0.8f, 0}, {0.2f, 0, -1})};
    f.curl = 72 + std::sin(time * 3) * 2;
    return f;
}

static Figure booting(const Job& job, float share, float time) {
    Job low = job;
    low.kind = Kind::Kick, low.floor = std::max(job.floor, -0.95f);
    return kicking(low, share, time);
}

static Figure styled(const Job& job, float share, float time) {
    int way = std::clamp(job.style, 0, stylesOf(job.kind) - 1);
    switch (job.kind) {
    case Kind::Lock: return way == 1 ? kneeling(job, share, time) : listening(job, share, time);
    case Kind::Ram: return way == 1 ? moves::mirrored(ramming(job, share, time)) : way == 2 ? shoving(job, share, time) : charging(job, share, time);
    case Kind::Kick: return way == 1 ? moves::mirrored(kicking(job, share, time)) : way == 2 ? sideKicking(job, share, time) : moves::mirrored(sideKicking(job, share, time));
    case Kind::Pull: return way == 1 ? braced(job, share, time) : hauling(job, share, time);
    case Kind::Pry: return way == 1 ? leaning(job, share, time) : wedged(job, share, time);
    case Kind::Smash: return way == 1 ? moves::mirrored(elbowing(job, share, time)) : way == 2 ? booting(job, share, time) : moves::mirrored(booting(job, share, time));
    default: return way == 1 ? digging(job, share, time) : tossing(job, share, time);
    }
}

Figure figureOf(const Job& job, float share, float time, const Beat& beat) {
    if (job.style > 0 && !armIn(job.kind)) return styled(job, share, time);
    switch (job.kind) {
    case Kind::Reach: case Kind::Grab: return reaching(job, beat);
    case Kind::Lock: return picking(job, share, time);
    case Kind::Ram: return ramming(job, share, time);
    case Kind::Kick: return kicking(job, share, time);
    case Kind::Pull: return pulling(job, share, time);
    case Kind::Pry: return prying(job, share, time);
    case Kind::Rummage: return rummaging(job, share, time);
    case Kind::Smash: return elbowing(job, share, time);
    default: return neutral();
    }
}
}
