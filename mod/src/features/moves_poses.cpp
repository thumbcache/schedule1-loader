#include "moves_math.hpp"

namespace moves {
static Q flatFoot(float yaw = 0, float pitch = 0) {
    Q turn = use::euler({pitch, yaw, 0});
    return footOn(use::turn(turn, {0, -0.49f, 0.87f}), use::turn(turn, {0, 0.87f, 0.49f}));
}

Figure sliding(float time, float lean) {
    float drop = use::ramp(time, 0, 0.3f), hit = std::exp(-std::max(0.f, time - 0.22f) * 9) * drop, shake = std::sin(time * 23) * 0.006f + std::sin(time * 37) * 0.003f, sway = std::sin(time * 3.1f);
    Figure start, f;
    start.hips = {0, 0.74f, -0.04f};
    start.pelvis = use::euler({6, 0, 3}), start.back = {16, 6, 0}, start.look = {-8, 0, 0};
    start.foot[1] = {{0.11f, 0.13f, 0.38f}, {0.18f, 1.1f, 0.9f}, flatFoot(4, -12)};
    start.foot[0] = {{-0.1f, 0.18f, -0.3f}, {-0.3f, 0.5f, 0.9f}, flatFoot(-8, 44)};
    start.hand[0] = {{-0.36f, 0.78f, 0.16f}, {-0.6f, 0.9f, -0.5f}, handOn({-0.1f, -0.3f, 0.9f}, {0.7f, -0.7f, 0})};
    start.hand[1] = {{0.36f, 0.84f, 0.12f}, {0.6f, 0.9f, -0.5f}, handOn({0.1f, -0.2f, 0.9f}, {-0.7f, -0.7f, 0})};
    f.hips = {0, 0.2f + shake - 0.025f * hit, -0.1f};
    f.pelvis = use::euler({-48 - 4 * hit, 0, 8 + lean + sway * 1.5f});
    f.back = {34 + 6 * hit, 14 + sway * 3, -6}, f.look = {22 - 4 * hit, -8 - sway * 3, 0};
    f.foot[1] = {{0.13f, 0.13f + shake, 0.72f}, {0.18f, 0.75f, 0.35f}, flatFoot(8, -38)};
    f.foot[0] = {{-0.1f, 0.1f, 0.3f}, {-0.42f, 0.62f, 0.25f}, flatFoot(-22, 12)};
    f.hand[0] = {{-0.38f - 0.02f * sway, 0.11f + std::abs(shake), -0.44f + 0.03f * sway}, {-0.6f, 0.4f, -0.6f}, handOn({-0.35f, -0.15f, -0.9f}, {0, -1, 0.2f})};
    f.hand[1] = {{0.4f + 0.03f * sway, 0.52f + shake - 0.05f * hit + 0.02f * std::sin(time * 4.3f), 0.06f}, {0.6f, 0.35f, -0.3f}, handOn({0.4f, 0.25f, 0.88f}, {-0.3f, -0.9f, 0.2f})};
    f.curl = 14;
    return loosened(within(mixed(start, f, drop)));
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
    float press = use::pulse(share, 0.08f, 0.5f, 0.96f), step = use::ramp(share, 0.22f, 0.5f), land = use::ramp(share, 0.62f, 1), trail = use::ramp(share, 0.38f, 0.68f), high = use::ramp(top, 1.25f, 1.7f);
    Figure f;
    f.hips = {0.03f * press, 0.96f - 0.27f * press + 0.07f * high, -0.1f + 0.1f * pushed};
    f.pelvis = use::euler({8 + 32 * press - 6 * high, -6 * press, 3 * press}), f.back = {14 + 12 * press - 14 * high, 5 * press, -2 * press}, f.look = {-12 - 24 * press - 14 * high, 0, 0};
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f, swing = mirror * 0.1f * land;
        float grip = std::max(top + 0.02f, 0.3f), let = std::max(use::ramp(1.0f - grip, 0, 0.72f), use::ramp(share, 0.55f, 0.85f));
        V hold{mirror * 0.25f, grip, std::clamp(away + 0.06f, 0.16f, 0.42f)}, free_{mirror * 0.34f, f.hips.y + 0.1f + 0.05f * press, 0.16f - 0.12f * press - swing};
        f.hand[i] = {use::mix(hold, free_, let), {mirror * 0.65f, f.hips.y + 0.3f, -0.45f}, use::mix(handOn({mirror * -0.15f, 0.25f * high - 0.05f, 1}, {0, -1, 0.25f * high - 0.05f}), handOn({mirror * 0.05f, -0.75f, 0.6f}, {-mirror, 0, 0.1f}), let)};
    }
    f.foot[1] = {use::mix(use::mix(V{0.12f, 0.12f, -0.1f}, V{0.14f, 0.44f, 0.27f}, step), V{0.12f, sizes.sole, 0.12f}, land), {0.22f, 1.1f, 1.1f}, flatFoot(5, use::mix(use::mix(34, 8, step), 0, land))};
    f.foot[0] = {use::mix(use::mix(V{-0.12f, 0.11f, -0.14f}, V{-0.13f, 0.36f, -0.3f}, trail), V{-0.11f, sizes.sole + 0.03f, -0.12f}, land), {-0.22f, 0.8f, 1.1f}, flatFoot(-5, use::mix(use::mix(35, 58, trail), 16, land))};
    f.curl = use::mix(10, 26, land);
    return loosened(within(f), 78);
}

Figure slipping(float sill, float beyond, float share, bool left, float ground) {
    float near_ = use::ramp(beyond, -0.8f, -0.15f), out = use::ramp(beyond, 0.2f, 0.85f), on = near_ * (1 - out), lead = use::ramp(beyond, -0.62f, -0.22f), down = use::ramp(beyond, 0.12f, 0.55f), rise = use::ramp(beyond, -0.3f, -0.02f), trail = use::ramp(beyond, 0.02f, 0.42f);
    Figure f;
    f.hips = {(left ? -0.03f : 0.03f) * on, use::mix(0.98f, std::max(0.5f, sill + 0.5f), on), use::mix(-0.04f, -0.12f, on)};
    f.pelvis = use::euler({6 + 24 * on, (left ? 10.f : -10.f) * on, (left ? -4.f : 4.f) * on}), f.back = {7 + 25 * on, (left ? -8.f : 8.f) * on, 0}, f.look = {-4 - 28 * on, 0, 0};
    int first = left ? 0 : 1;
    float floor_ = std::max(0.115f + ground, f.hips.y - 0.9f), high = std::max(0.14f, sill + 0.22f);
    for (int i = 0; i < 2; i++) {
        float m = i ? 1.f : -1.f, land = i == first ? down : use::ramp(share, 0.74f, 1);
        V foot;
        float pitch;
        if (i == first) foot = use::mix(use::mix(V{m * 0.11f, floor_, -0.02f}, V{m * 0.13f, high, 0.2f}, lead), V{m * 0.11f, floor_, 0.16f}, land), pitch = use::mix(use::mix(4, -6, lead), 2, land);
        else {
            V behind{m * 0.12f, floor_, -0.26f}, over{m * 0.13f, high, 0.06f}, set{m * 0.11f, floor_, -0.08f};
            foot = use::mix(V{use::mix(behind.x, over.x, rise), use::mix(behind.y, over.y, rise), use::mix(behind.z, over.z, trail)}, set, land), pitch = use::mix(use::mix(34, 20, trail), 4, land);
        }
        f.foot[i] = {foot, {m * 0.24f, f.hips.y + 0.1f, 1.3f}, flatFoot(m * 9, pitch)};
        float let = use::ramp(beyond, i == first ? -0.12f : -0.02f, i == first ? 0.55f : 0.7f);
        V grip{m * 0.34f, sill + 0.03f, std::clamp(-beyond + 0.02f, -0.1f, 0.46f)}, free_{m * 0.33f, f.hips.y + 0.1f, 0.14f - m * (left ? -0.08f : 0.08f)};
        f.hand[i] = {use::mix(grip, free_, let), {m * 0.72f, f.hips.y + 0.3f, -0.4f}, use::mix(handOn({m * 0.2f, -0.1f, 1}, {0, -1, -0.1f}), handOn({m * 0.05f, -0.6f, 0.75f}, {-m, 0, 0.1f}), let)};
    }
    f.curl = 18;
    return loosened(within(f), 78);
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
    return mixed(mid, lying(time), use::ramp(down, 0.25f, 1));
}

Figure lunging(float time, V victim) {
    float t = use::ramp(time, 0, 0.42f), step = use::ramp(time, 0, 0.3f), grab = use::ramp(time, 0.28f, 0.45f);
    V reach = use::unit(flat(victim), {0, 0, 1});
    Figure f;
    f.hips = {0, use::mix(0.9f, 0.68f, t), 0.06f + 0.16f * t};
    f.pelvis = use::euler({use::mix(14, 46, t), 0, 0}), f.back = {use::mix(8, 14, t), 0, 0}, f.look = {use::mix(-14, -36, t), 0, 0};
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f, front = i ? step : 1 - step, lift = i ? std::sin(step * 3.14159f) : 0.f;
        V hand = reach * use::mix(0.42f, 1.12f, t) + V{mirror * use::mix(0.3f, 0.17f, grab), use::mix(1.16f, 0.9f, t), 0};
        f.hand[i] = {hand, {mirror * 0.85f, 0.9f, -0.1f}, handOn({mirror * use::mix(0.15f, -0.45f, grab), 0.05f, 1}, {-mirror * 0.8f, -0.4f, 0.2f})};
        f.foot[i] = {{mirror * 0.12f, use::mix(0.17f, sizes.sole, front) + 0.1f * lift, use::mix(-0.38f, 0.42f, front)}, {mirror * 0.2f, 0.6f, 1.3f}, flatFoot(mirror * 4, 42 * (1 - front))};
    }
    f.curl = use::mix(12, 46, grab);
    return loosened(within(f), 65);
}
}
