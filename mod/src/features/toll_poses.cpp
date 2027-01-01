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
    f.hips = {0, 0.985f, 0};
    f.back = {3, 0, 0};
    for (int i = 0; i < 2; i++) {
        float m = i ? 1.f : -1.f;
        f.foot[i] = {{m * 0.11f, 0.09f, 0}, {m * 0.2f, 0.5f, 1.4f}, foot(m * 8, 0)};
        f.hand[i] = {{m * 0.25f, 0.88f, 0.08f}, {m * 0.7f, 1.1f, -0.7f}, handOn({0, -0.3f, 1}, {-m, 0, 0})};
    }
    return f;
}

static float heave(float t) { return use::pulse(t, 0.95f, 1.25f, 1.7f) + 0.75f * use::pulse(t, 1.75f, 2.0f, 2.45f); }

Figure sick(float t) {
    float down = use::during(t, 0, 0.55f, sickTime - 0.6f, sickTime), h = heave(t), sway = std::sin(t * 2.3f) * 0.012f;
    Figure f = upright();
    f.hips = {sway, 0.8f - 0.02f * h, -0.2f};
    f.pelvis = use::euler({40 + 5 * h, 0, 0}), f.back = {34 + 13 * h, 0, 2}, f.look = {-6 - 14 * h, 0, 0};
    for (int i = 0; i < 2; i++) {
        float m = i ? 1.f : -1.f;
        f.foot[i] = {{m * 0.17f, 0.09f, m * 0.05f}, {m * 0.34f, 0.5f, 1.2f}, foot(m * 14, 0)};
    }
    f.hand[1] = {{0.2f, 0.6f, 0.17f}, {0.75f, 0.85f, -0.15f}, handOn({-0.25f, -0.55f, 0.8f}, {0, -0.8f, -0.55f})};
    f.hand[0] = {{-0.2f, 0.6f, 0.12f}, {-0.75f, 0.85f, -0.2f}, handOn({0.25f, -0.55f, 0.8f}, {0, -0.8f, -0.55f})};
    f.curl = 24;
    return moves::mixed(upright(), f, down);
}

V sickLean(float t) {
    float down = use::during(t, 0, 0.55f, sickTime - 0.6f, sickTime);
    return {0, (-0.36f - 0.04f * heave(t)) * down, 0};
}

Figure kneeling(float t, float pressed) {
    float down = use::ramp(t, 0, 0.4f);
    Figure f = upright();
    f.hips = {0.02f, 0.47f, -0.02f};
    f.pelvis = use::euler({30, 0, 0}), f.back = {40, 0, 0}, f.look = {-4, 0, 0};
    f.foot[1] = {{0.15f, 0.09f, 0.27f}, {0.24f, 0.6f, 1.2f}, foot(8, 0)};
    f.foot[0] = {{-0.13f, 0.14f, -0.42f}, {-0.17f, 0.05f, 0.7f}, foot(-4, 58)};
    f.hand[1] = {{0.0f, 0.36f - 0.05f * pressed, 0.47f}, {0.65f, 0.6f, 0.05f}, handOn({-0.15f, -0.8f, 0.5f}, {-0.9f, 0, -0.2f})};
    f.hand[0] = {{-0.17f, 0.3f, 0.44f}, {-0.65f, 0.6f, 0.05f}, handOn({0.2f, -0.35f, 0.9f}, {0, -0.9f, -0.35f})};
    f.curl = 46;
    return moves::mixed(upright(), f, down);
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
