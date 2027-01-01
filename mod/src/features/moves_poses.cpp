#include "moves_math.hpp"

namespace moves {
static Q flatFoot(float yaw = 0, float pitch = 0) {
    Q turn = use::euler({pitch, yaw, 0});
    return footOn(use::turn(turn, {0, -0.49f, 0.87f}), use::turn(turn, {0, 0.87f, 0.49f}));
}

Figure mixed(const Figure& a, const Figure& b, float t) {
    Figure f = b;
    f.hips = use::mix(a.hips, b.hips, t), f.pelvis = use::mix(a.pelvis, b.pelvis, t);
    f.back = use::mix(a.back, b.back, t), f.look = use::mix(a.look, b.look, t), f.curl = use::mix(a.curl, b.curl, t);
    auto limb = [&](const Limb& x, const Limb& y) { return Limb{use::mix(x.end, y.end, t), use::mix(x.bend, y.bend, t), use::mix(x.facing, y.facing, t)}; };
    for (int i = 0; i < 2; i++) f.hand[i] = limb(a.hand[i], b.hand[i]), f.foot[i] = limb(a.foot[i], b.foot[i]);
    return f;
}

Figure sliding(float time, float lean) {
    float shake = std::sin(time * 23) * 0.008f;
    Figure f;
    f.hips = {0, 0.2f + shake, -0.1f};
    f.pelvis = use::euler({-48, 0, 8 + lean});
    f.back = {34, 14, -6}, f.look = {22, -8, 0};
    f.foot[1] = {{0.13f, 0.13f + shake, 0.72f}, {0.18f, 0.75f, 0.35f}, flatFoot(8, -38)};
    f.foot[0] = {{-0.1f, 0.1f, 0.3f}, {-0.42f, 0.62f, 0.25f}, flatFoot(-22, 12)};
    f.hand[0] = {{-0.36f, 0.16f - shake, -0.42f}, {-0.6f, 0.4f, -0.6f}, handOn({-0.35f, -0.25f, -0.9f}, {0, -1, 0.2f})};
    f.hand[1] = {{0.38f, 0.56f + shake, 0.04f}, {0.6f, 0.35f, -0.3f}, handOn({0.4f, 0.25f, 0.88f}, {-0.3f, -0.9f, 0.2f})};
    f.curl = 14;
    return f;
}

struct Hold { float at, lift; };
static Hold holding(const Ladder& l, float reach, float phase) {
    float step = l.rung * 2, u = (l.height + reach) / step + phase, whole = std::floor(u), t = u - whole;
    float swing = use::ramp(t, 0.45f, 1);
    swing = use::mix(swing, swing > 0.5f ? 1.f : 0.f, l.settle);
    return {std::min((whole - phase + swing) * step - l.height, l.top), std::sin(swing * 3.14159f)};
}

Figure climbing(const Ladder& l) {
    Figure f;
    float sway = std::sin(l.height / l.rung * 3.14159f) * 0.02f * (1 - l.settle);
    f.hips = {sway, 0.93f, l.distance - 0.36f};
    f.pelvis = use::euler({4, 0, sway * 120}), f.back = {4, -sway * 200, 0}, f.look = {-16, 0, 0};
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f, hand = i ? 0.f : 0.5f;
        Hold h = holding(l, 1.64f, hand), s = holding(l, 0.24f, 0.5f - hand);
        f.hand[i] = {{mirror * l.side, h.at - 0.07f, l.distance - 0.06f - h.lift * 0.09f}, {mirror * 0.5f, 0.75f, -0.35f}, handOn({0, 0.94f, 0.34f}, {0, -0.34f, 0.94f})};
        f.foot[i] = {{mirror * 0.12f, std::max(s.at, -l.height) + sizes.sole + 0.02f, l.distance - 0.13f - s.lift * 0.12f}, {mirror * 0.42f, 1.2f, l.distance + 0.5f}, flatFoot(mirror * 8, 6)};
    }
    f.curl = 78;
    return f;
}

Figure overWith(Over over, float top, float away, float share);

Figure vaulting(float height, float reach, float risen, float share, Over over) {
    float top = height - risen, pushed = use::ramp(share, 0.35f, 0.75f), away = reach * (1 - pushed * 1.5f);
    if (over != Over::Hands) return overWith(over, top, away, share);
    Figure f;
    f.hips = {0, 0.88f, -0.12f * (1 - pushed)};
    f.pelvis = use::euler({use::mix(8, 32, pushed), 0, 0}), f.back = {22, 0, 0}, f.look = {-24, 0, 0};
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f;
        float grip = std::clamp(top + 0.045f, 0.3f, 1.85f), let = use::ramp(1.02f - grip, 0, 0.3f);
        V hand = use::mix(V{mirror * 0.24f, grip, std::clamp(away + 0.05f, 0.12f, 0.42f)}, V{mirror * 0.36f, 0.98f, 0.3f}, let);
        f.hand[i] = {hand, {mirror * 0.6f, 1.25f, -0.3f}, handOn({mirror * -0.15f, -0.1f, 1}, {0, -1, -0.1f})};
    }
    float step = use::ramp(share, 0.25f, 0.6f);
    f.foot[1] = {use::mix(V{0.12f, 0.12f, -0.12f}, V{0.14f, 0.5f, 0.24f}, step), {0.2f, 1.1f, 0.8f}, flatFoot(5, use::mix(35, 5, step))};
    f.foot[0] = {use::mix(V{-0.12f, 0.1f, -0.14f}, V{-0.12f, 0.2f, -0.34f}, step), {-0.2f, 0.7f, 0.8f}, flatFoot(-5, use::mix(35, 58, step))};
    f.curl = 10;
    return f;
}

static Figure tumbling() {
    Figure f;
    f.hips = {0, 0.62f, 0.12f};
    f.pelvis = use::euler({48, 0, 6}), f.back = {12, 0, 0}, f.look = {-28, 0, 0};
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f;
        f.hand[i] = {{mirror * 0.25f, 0.52f, 0.8f}, {mirror * 0.7f, 0.6f, 0.2f}, handOn({mirror * 0.1f, 0.35f, 0.9f}, {0, -0.9f, 0.35f})};
        f.foot[i] = {{mirror * 0.13f, 0.16f - mirror * 0.06f, -0.52f - mirror * 0.12f}, {mirror * 0.2f, 0.1f, 0.6f}, flatFoot(mirror * 8, 55)};
    }
    return f;
}

static Figure lying(float time) {
    float breath = std::sin(time * 3.4f) * 0.006f;
    Figure f;
    f.hips = {0, 0.15f + breath, 0.1f};
    f.pelvis = use::euler({86, 0, 0}), f.back = {-14, 0, 4}, f.look = {-34, 24, 0};
    f.hand[0] = {{-0.36f, 0.05f, 0.86f}, {-0.75f, 0.12f, 0.45f}, handOn({0.25f, 0, 1}, {0, -1, 0})};
    f.hand[1] = {{0.33f, 0.05f, 0.62f}, {0.8f, 0.14f, 0.3f}, handOn({-0.2f, 0, 1}, {0, -1, 0})};
    f.foot[0] = {{-0.15f, 0.1f, -0.79f}, {-0.6f, 0.12f, -0.3f}, footOn({-0.25f, -0.12f, -1}, {0, -1, 0.1f})};
    f.foot[1] = {{0.28f, 0.1f, -0.6f}, {0.9f, 0.12f, -0.1f}, footOn({0.45f, -0.12f, -1}, {0, -1, 0.1f})};
    return f;
}

Figure fallen(float down, float time) {
    Figure mid = tumbling();
    return down < 0.45f ? mid : mixed(mid, lying(time), use::ramp(down, 0.45f, 1));
}

Figure lunging(float time, V victim) {
    float t = use::ramp(time, 0, 0.4f);
    V reach = use::unit(flat(victim), {0, 0, 1});
    Figure f;
    f.hips = {0, use::mix(0.86f, 0.66f, t), 0.1f + 0.12f * t};
    f.pelvis = use::euler({use::mix(18, 46, t), 0, 0}), f.back = {12, 0, 0}, f.look = {-32, 0, 0};
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f, stride = i ? 1.f : -1.f;
        V hand = reach * use::mix(0.7f, 0.86f, t) + V{mirror * 0.2f, use::mix(1.1f, 0.86f, t), 0};
        f.hand[i] = {hand, {mirror * 0.8f, 0.8f, 0.1f}, handOn({mirror * -0.2f, 0.05f, 1}, {-mirror * 0.8f, -0.4f, 0.2f})};
        f.foot[i] = {{mirror * 0.12f, i ? 0.09f : 0.17f, 0.05f + stride * 0.42f}, {mirror * 0.2f, 0.55f, 1.2f}, flatFoot(0, i ? 0.f : 42.f)};
    }
    f.curl = 30;
    return f;
}
}
