#include "toll_poses.hpp"
#include "moves_math.hpp"

namespace toll {
using moves::Figure;
using moves::handOn;
using use::Q;
using use::V;

static Q foot(float yaw, float pitch) {
    Q turn = use::euler({pitch, yaw, 0});
    return moves::footOn(use::turn(turn, {0, -0.49f, 0.87f}), use::turn(turn, {0, 0.87f, 0.49f}));
}

static Figure upright() {
    Figure f;
    f.hips = {0, 1.03f, 0};
    f.back = {3, 0, 0};
    for (int i = 0; i < 2; i++) {
        float m = i ? 1.f : -1.f;
        f.foot[i] = {{m * 0.11f, 0.112f, 0}, {m * 0.2f, 0.5f, 1.4f}, foot(m * 8, 0)};
        f.hand[i] = {{m * 0.27f, 0.99f, 0.05f}, {m * 0.7f, 1.1f, -0.7f}, handOn({0, -0.3f, 1}, {-m, 0, 0})};
    }
    return f;
}

static float heave(float t) { return use::pulse(t, 0.85f, 1.3f, 2.1f) + 0.85f * use::pulse(t, 2.2f, 2.6f, 3.3f) + 0.45f * use::pulse(t, 3.6f, 3.9f, 4.35f); }

Figure sick(float t) {
    float down = use::during(t, 0, 0.6f, sickTime - 0.7f, sickTime), h = heave(t), breath = std::sin(t * 4.6f) * 0.006f * (1 - std::min(1.f, h)), sway = std::sin(t * 1.9f) * 0.014f;
    Figure f = upright();
    f.hips = {sway, 0.63f - 0.03f * h + breath, -0.36f};
    f.pelvis = use::euler({20 + 6 * h, 0, sway * 60}), f.back = {22 + 15 * h, 0, 2}, f.look = {18 - 10 * h, 0, 0};
    for (int i = 0; i < 2; i++) {
        float m = i ? 1.f : -1.f;
        f.foot[i] = {{m * 0.19f, 0.112f, m * 0.04f}, {m * 0.42f, 0.5f, 1.2f}, foot(m * 16, 0)};
    }
    moves::Body legs = moves::build(f);
    for (int i = 0; i < 2; i++) {
        float m = i ? 1.f : -1.f;
        V knee = moves::boneAt(legs, i ? moves::RightShin : moves::LeftShin), hip = moves::boneAt(legs, i ? moves::RightThigh : moves::LeftThigh), along = use::unit(knee - hip);
        V top = use::unit(use::cross(along, {1, 0, 0}) * -1.f);
        if (top.y < 0) top = -top;
        f.hand[i] = {knee - along * 0.11f + top * 0.085f + V{m * 0.012f, 0, 0}, {m * 0.62f, 0.95f, -0.1f}, handOn(use::unit(along + V{-m * 0.28f, 0, 0}), -top)};
    }
    f.curl = 30;
    return moves::mixed(upright(), f, down);
}

static V eyeIn(const Figure& f) {
    moves::Body b = moves::build(f);
    return moves::boneAt(b, moves::Head) + use::turn(b.turn[moves::Head], {0, 0.09f, 0.1f});
}
V sickLean(float t) { return eyeIn(sick(t)) - eyeIn(upright()); }
V sickMouth(float t) {
    moves::Body b = moves::build(sick(t));
    return moves::boneAt(b, moves::Head) + use::turn(b.turn[moves::Head], {0, 0.015f, 0.115f});
}
V sickWay(float t) {
    moves::Body b = moves::build(sick(t));
    return use::unit(use::turn(b.turn[moves::Head], {0, -0.25f, 1}) + V{0, 0.1f, 0});
}

Figure kneeling(float t, float pressed) {
    float down = use::ramp(t, 0, 0.6f), breath = std::sin(t * 4.1f);
    Figure f = upright();
    f.hips = {0.02f, 0.47f + breath * 0.004f - 0.012f * pressed, -0.02f + 0.02f * pressed};
    f.pelvis = use::euler({30, 0, 0}), f.back = {38 + breath + 5 * pressed, 0, 0}, f.look = {-4 + 3 * pressed, 3 * std::sin(t * 1.7f), 0};
    f.foot[1] = {{0.15f, 0.112f, 0.27f}, {0.24f, 0.6f, 1.2f}, foot(8, 0)};
    f.foot[0] = {{-0.13f, 0.14f, -0.42f}, {-0.17f, 0.05f, 0.7f}, foot(-4, 58)};
    f.hand[1] = {{0.0f, 0.36f - 0.05f * pressed, 0.47f}, {0.65f, 0.6f, 0.05f}, handOn({-0.15f, -0.8f, 0.5f}, {-0.9f, 0, -0.2f})};
    f.hand[0] = {{-0.17f, 0.3f, 0.44f}, {-0.65f, 0.6f, 0.05f}, handOn({0.2f, -0.35f, 0.9f}, {0, -0.9f, -0.35f})};
    f.curl = 46;
    float lift = std::sin(down * 3.14159f);
    Figure mixed = moves::mixed(upright(), f, down);
    mixed.foot[0].end.y += 0.07f * lift, mixed.foot[1].end.y += 0.06f * lift;
    return moves::loosened(moves::within(mixed), 75);
}

float lyingAt(float t) { return use::ramp(t, 0.15f, 1.1f); }

static Figure folding() {
    Figure f = upright();
    f.hips = {0.03f, 0.52f, -0.02f};
    f.pelvis = use::euler({22, 0, 5}), f.back = {24, 0, 6}, f.look = {28, 0, 8};
    for (int i = 0; i < 2; i++) {
        float m = i ? 1.f : -1.f;
        f.foot[i] = {{m * 0.13f, 0.13f, -0.3f}, {m * 0.22f, 0.1f, 0.8f}, foot(m * 8, 42)};
        f.hand[i] = {{m * 0.34f, 0.45f, 0.25f}, {m * 0.8f, 0.7f, -0.2f}, handOn({m * 0.1f, -0.6f, 0.8f}, {-m, 0, 0})};
    }
    return f;
}

Figure collapsing(float t) {
    if (t < 0.6f) return moves::mixed(upright(), folding(), use::ramp(t, 0, 0.6f));
    return moves::mixed(folding(), moves::fallen(1, t * 0.55f), use::ramp(t, 0.6f, 1.15f));
}
}
