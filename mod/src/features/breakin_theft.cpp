#include "breakin_parts.hpp"

namespace breakin {
using moves::handOn;
using use::during;
using use::mix;
using use::ramp;

static constexpr float knob = -0.36f;
static float seatHigh(const Job& job) { return std::clamp(-job.floor, 0.3f, 1.4f); }

V handleAt(const Job& job, float t) {
    float angle = doorAngle * use::smooth((t - unlatchPull) * doorRate) * use::turnsToRadians, wide = job.reach.deep;
    return {knob - wide * (1 - std::cos(angle)), std::clamp(-job.floor, 0.75f, 1.35f), gapOf(Kind::Unlatch) - wide * std::sin(angle)};
}

V seatAt(const Job& job) { return {-0.15f, seatHigh(job), gapOf(Kind::Climb) + job.reach.deep}; }

V gripAt(const Job& job, float t) {
    V in{-0.1f, std::min(1.42f, seatHigh(job) + 0.3f), gapOf(Kind::Drag) + job.reach.deep - 0.2f}, out{0.16f, std::min(1.12f, seatHigh(job) + 0.3f), 0.3f};
    float pull = ramp(t, dragPull - 0.1f, dragPull + 0.34f), set = use::pulse(t, 0.52f, 0.66f, dragPull);
    V p = mix(in, out, pull) + V{0.1f, -0.03f, 0} * std::sin(pull * 3.14159f);
    return p + V{0, -0.015f, -0.03f} * set + V{0.16f, -0.1f, 0.02f} * ramp(t, dragPull + 0.3f, dragPull + 0.56f);
}

static float letAt(const Job& job) {
    float t = unlatchPull;
    while (t < unlatchPull + 0.5f && gapOf(Kind::Unlatch) - handleAt(job, t).z < 0.3f) t += 0.01f;
    return t;
}

static Figure unlatching(const Job& job, float t) {
    float grab = ramp(t, 0, 0.24f), pull = use::pulse(t, 0.24f, unlatchPull + 0.16f, 0.75f), free_ = letAt(job), let = ramp(t, free_, free_ + 0.2f), step = ramp(t, unlatchPull, unlatchPull + 0.4f), done = ramp(t, unlatchPull + 0.34f, unlatchTime);
    float tall = ramp(-job.floor, 0.85f, 1.15f);
    V knobNow = handleAt(job, std::min(t, free_ + 0.06f));
    Figure f;
    f.pelvis = use::euler({mix(20, 11, tall) - 12 * pull, -18 + 8 * step, 0}), f.back = {mix(20, 10, tall) * (1 - 0.6f * step) - 8 * pull, -10 - 4 * pull, 2 * pull}, f.look = {mix(0, 10, tall), -14 + 8 * done, 0};
    f.hips = {0.03f * pull + 0.1f * step, mix(0.97f, 1.0f, tall) - 0.02f * pull + 0.02f * done, 0.02f - 0.09f * pull - 0.1f * step};
    stand(f, 0.12f, 0.1f, 1);
    f.foot[0].end.z += 0.05f;
    f.foot[1].end.z -= 0.1f * step, f.foot[1].end.y += 0.04f * use::pulse(t, unlatchPull, unlatchPull + 0.2f, unlatchPull + 0.4f);
    Q hold = use::around({0, 1, 0}, -30 * ramp(t, unlatchPull, unlatchPull + 0.34f)) * handOn({0.28f, 0.2f, 0.94f}, {0.1f, 0.96f, -0.2f});
    V rest = f.hips + V{-0.27f, 0.1f, 0.22f}, on = knobNow - use::turn(hold, {0, 0.1f, 0.03f});
    Q easy = handOn({0.2f, -0.2f, 0.95f}, {0.8f, -0.5f, 0});
    f.hand[0] = {mix(mix(rest, on, grab), rest + V{-0.1f, 0.06f, -0.04f}, let), {-0.55f, knobNow.y - 0.42f, -0.3f}, use::mix(use::mix(easy, hold, grab), easy, let)};
    hang(f, 1, 0.16f);
    f.hand[1].end = f.hand[1].end + V{0.05f, 0.1f, 0.04f} * pull;
    f.curl = 26, f.grasp[0] = OnHandle, f.grasped[0] = grab * (1 - let);
    return f;
}

static Figure tugging(const Job& job, float t) {
    float share = use::clamp01(t / job.seconds), swing = 0.5f - 0.5f * std::cos(share * 8 * 3.14159f), a = 0.7f + 0.5f * (job.own ? use::clamp01(job.press) : swing);
    Figure f = unlatching(job, 0.24f);
    V knobNow = handleAt(job, 0);
    float low = 1 - ramp(-job.floor, 0.72f, 1.2f);
    f.hips = {-0.02f + 0.02f * a, 0.98f - 0.3f * low - 0.03f * a, -0.03f - 0.03f * low - 0.05f * a}, f.pelvis = use::euler({12 - 9 * a, -18 + 5 * a, 0}), f.back = {10 - 8 * a, -10 + 4 * a, 0}, f.look = {14, -16, 0};
    f.foot[0].end.z += 0.05f, f.foot[1].end.z -= 0.1f;
    Q flat = handOn({0.12f, 0.94f, 0.2f}, {-0.1f, -0.2f, 1});
    V brace{0.17f, std::min(knobNow.y + 0.2f, 1.42f), gapOf(Kind::Tug) + 0.005f};
    f.hand[1] = {brace - use::turn(flat, {0, 0.08f, 0.022f}), {0.6f, knobNow.y - 0.35f, -0.25f}, flat};
    return f;
}

static Figure dragging(const Job& job, float t) {
    float in = ramp(t, 0, 0.5f), yank = ramp(t, dragPull - 0.1f, dragPull + 0.34f), fling = ramp(t, dragPull + 0.26f, dragPull + 0.56f), over = ramp(t, dragPull + 0.62f, dragTime), high = ramp(seatHigh(job), 0.75f, 1.15f);
    float deep = in * (1 - yank);
    V grip = gripAt(job, t);
    Figure f;
    f.hips = {0.02f - 0.04f * yank, mix(1.0f, mix(0.8f, 0.96f, high), deep) - 0.025f * yank * (1 - over), mix(0, mix(-0.07f, 0.1f, high), deep) - 0.16f * yank + 0.08f * over};
    f.pelvis = use::euler({mix(5, mix(36, 16, high), deep) - 8 * yank * (1 - over), 8 * deep + 26 * yank * (1 - over), 0});
    f.back = {mix(6, mix(30, 14, high), deep) - 6 * yank * (1 - over), 4 * deep + 18 * yank * (1 - over), 0};
    f.look = {mix(8, mix(-26, -6, high), deep) + 6 * yank, mix(0, 14, yank) * (1 - over), 0};
    stand(f, 0.15f, 0.12f, -1);
    f.foot[0].end.z = 0.13f;
    f.foot[1].end = f.foot[1].end + V{0.05f, 0, -0.2f} * yank + V{0, 0.07f * use::pulse(t, dragPull - 0.06f, dragPull + 0.12f, dragPull + 0.32f), 0}, f.foot[1].facing = flatFoot(14 + 22 * yank, 30 * deep);
    f.foot[1].end.y += 0.055f * deep;
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f;
        V cloth = grip + V{mirror * 0.085f + 0.01f, i ? 0.05f : -0.1f, 0};
        Q hold = use::around({0, 1, 0}, 34 * yank) * handOn({mirror * -0.24f, 0.02f, 0.97f}, {-mirror, -0.35f, -0.1f}), rest = handOn({mirror * -0.2f, -0.45f, 0.86f}, {-mirror, -0.3f, 0});
        V ready = f.hips + V{mirror * 0.24f, 0.16f, 0.26f};
        f.hand[i] = {mix(mix(ready, cloth - use::turn(hold, {0, 0.088f, 0.034f}), in), ready, over), f.hips + V{mirror * 0.6f, -0.1f, -0.35f}, use::mix(use::mix(rest, hold, in), rest, over)};
        f.grasp[i] = OnCloth, f.grasped[i] = ramp(t, 0.46f, 0.64f) * (1 - fling);
    }
    f.curl = 22;
    return f;
}

static V along(V a, V b, V c, float u) { return mix(mix(a, b, u), mix(b, c, u), u); }

static Figure climbing(const Job& job, float t) {
    V seat = seatAt(job);
    float high = seat.y, gap = gapOf(Kind::Climb), tall = ramp(high, 0.85f, 1.2f), floor = std::max(high - 0.34f, 0.f) + moves::sizes.sole, low = 1 - ramp(high, 0.3f, 0.62f);
    float shift = ramp(t, 0, 0.5f), turn = ramp(t, 0.2f, 1.1f), sit = ramp(t, 0.42f, 1.2f), settle = ramp(t, 1.1f, 1.6f), duck = during(t, 0.04f, 0.42f, 1.15f, 1.65f);
    float in = ramp(t, 0.12f, 0.55f), slide = ramp(t, 0.66f, 1.25f), leave = ramp(t, mix(0.84f, 0.62f, tall), 1.5f), toes = ramp(t, 0.44f, mix(0.86f, 0.7f, tall)) * (1 - leave), yaw = -90 * turn, bow = duck * (1 - 0.72f * ramp(t, 0.5f, 0.95f)), lean_ = duck * ramp(t, 0.5f, 0.95f);
    Figure f;
    V lean{-0.06f, mix(0.8f, 1.02f, tall) - 0.14f * low, mix(0.02f, 0.04f, tall) - 0.16f * low};
    f.hips = mix(mix(V{0, 1.0f, 0}, lean, shift), seat + V{0, -0.07f * settle, 0}, sit) + V{0, mix(0.03f, 0.08f, tall) * std::sin(sit * 3.14159f), 0};
    f.pelvis = use::around({0, 1, 0}, yaw) * use::euler({mix(5, mix(38, 24, tall), bow) - 34 * settle - 8 * lean_ + 12 * low * duck, 0, -10 * duck - mix(16, 8, tall) * lean_});
    f.back = {mix(6, mix(34, 24, tall), bow) + 20 * settle + 16 * low * duck, 0, -6 * duck - (mix(20, 10, tall) + 16 * low) * lean_}, f.look = {mix(6, -20, bow) + 10 * settle, -16 * shift * (1 - turn), 0};
    V knee = use::turn(use::around({0, 1, 0}, yaw), {0, 0, 1});
    V step{-0.28f, std::min(floor, 0.74f), gap + mix(0.3f, 0.1f, tall)}, near_{seat.x - 0.58f, floor, seat.z + 0.1f}, far_{seat.x - 0.55f, floor, seat.z - 0.13f}, sill{-0.34f, std::max(floor, 0.3f) + 0.14f, gap + 0.1f};
    V first = mix(V{0.13f, moves::sizes.sole, -0.05f}, step, in);
    first.y = mix(moves::sizes.sole, step.y, ramp(t, 0.1f, 0.42f)) + 0.15f * std::sin(in * 3.14159f);
    f.foot[1] = {mix(first, near_, slide) + V{0, 0.035f * std::sin(slide * 3.14159f), 0}, f.hips + knee * 0.9f + V{0, 0.7f, 0.06f}, flatFoot(10 - 100 * std::max(in * 0.5f, turn), 22 * std::sin(in * 3.14159f) - 16 * slide)};
    V stood = V{-0.13f, moves::sizes.sole, 0.05f} + V{0, 0.085f, 0.03f} * toes;
    f.foot[0] = {along(stood, sill + V{0, 0.12f, 0}, far_, leave), f.hips + knee * 0.9f + V{0, 0.65f, -0.1f}, flatFoot(-10 - 80 * leave, 50 * toes - 14 * ramp(leave, 0.7f, 1))};
    V wheel{seat.x - 0.47f, high + 0.27f, seat.z}, post{0.12f, std::min(1.3f, high + 0.25f), gap + 0.05f}, door{-0.6f, std::min(1.3f, high + 0.25f), gap - 0.32f};
    Q body = use::around({0, 1, 0}, yaw);
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f, reach = ramp(t, 0.04f, 0.36f), take = i ? ramp(t, 0.62f, 1.2f) : ramp(t, 0.9f, 1.55f);
        Q onPost = i ? handOn({-0.15f, 0.5f, 0.85f}, {-0.85f, 0.1f, 0.3f}) : handOn({-0.55f, -0.1f, 0.83f}, {0, -1, -0.1f});
        Q onRim = handOn({-0.8f, 0.56f, mirror * -0.2f}, {-0.5f, -0.8f, mirror * -0.25f}), idle = handOn({mirror * -0.1f, -0.5f, 0.85f}, {-mirror, -0.2f, 0});
        V ready = f.hips + use::turn(body, {mirror * 0.27f, 0.1f, 0.16f}), held = (i ? post : door) - use::turn(onPost, {0, 0.086f, 0.03f}), rim = wheel + V{0.02f, 0.03f, mirror * 0.15f} - use::turn(onRim, {0, 0.086f, 0.03f});
        V chest = f.hips + use::turn(body, {mirror * 0.24f, 0.22f, 0.36f});
        f.hand[i] = {along(mix(ready, held, reach), mix(held, chest, take), rim, take), f.hips + use::turn(body, {mirror * 0.62f, -0.05f, -0.3f}), use::mix(use::mix(idle, onPost, reach), onRim, take)};
        f.grasp[i] = OnWheel, f.grasped[i] = std::max(ramp(reach, 0.7f, 1) * (1 - ramp(take, 0, 0.25f)), ramp(take, 0.85f, 1)) * 0.95f;
    }
    f.hips.y += 0.004f * std::sin(t * 2.4f), f.curl = 30;
    return f;
}

static Figure climbed(const Job& job, float t) {
    Figure f = natural(climbing(job, t), 58, {0.9f, 0.2f, 0.2f});
    float left = ramp(t, 0.9f, 1.55f), right = ramp(t, 0.62f, 1.2f), reach = ramp(t, 0.04f, 0.36f);
    return rolledTo(f, {mix(60, 23, left), mix(-60, -22, right)}, {mix(-12 * reach, -28, left), mix(-12 * reach, -28, right)});
}

Figure theft(const Job& job, float t) {
    if (job.kind == Kind::Unlatch) return natural(reachedIn(unlatching(job, t), 0.03f, 0.06f), 62);
    if (job.kind == Kind::Tug) return natural(reachedIn(tugging(job, t), 0.03f, 0.06f), 62);
    if (job.kind == Kind::Drag) return natural(reachedIn(dragging(job, t), 0.05f, 0.25f), 62, {1, 0.2f, 0.2f});
    return climbed(job, t);
}
}
