#include "moves_math.hpp"

namespace moves {
static constexpr float whole = 6.2831853f;

static Q sole(float yaw, float pitch) {
    Q turn = use::euler({pitch, yaw, 0});
    return footOn(use::turn(turn, {0, -0.49f, 0.87f}), use::turn(turn, {0, 0.87f, 0.49f}));
}

Figure mirrored(const Figure& f) {
    auto flip = [](V v) { return V{-v.x, v.y, v.z}; };
    auto turn = [](Q q) { return Q{q.x, -q.y, -q.z, q.w}; };
    Figure m = f;
    m.hips = flip(f.hips), m.pelvis = turn(f.pelvis), m.back = {f.back.x, -f.back.y, -f.back.z}, m.look = {f.look.x, -f.look.y, -f.look.z};
    for (int i = 0; i < 2; i++) {
        const Limb &h = f.hand[1 - i], &t = f.foot[1 - i];
        m.hand[i] = {flip(h.end), flip(h.bend), handOn(flip(use::turn(h.facing, {0, 1, 0})), flip(use::turn(h.facing, {0, 0, 1})))};
        m.foot[i] = {flip(t.end), flip(t.bend), footOn(flip(use::turn(t.facing, {0, 1, 0})), flip(use::turn(t.facing, {0, 0, 1})))};
        m.arms[i] = f.arms[1 - i];
    }
    return m;
}

static Figure within(Figure f) {
    for (int turn = 0; turn < 2; turn++) {
        Body b = build(f);
        for (int i = 0; i < 2; i++) {
            V root = boneAt(b, i ? RightArm : LeftArm), line = f.hand[i].end - root;
            float far_ = use::length(line), most = (sizes.upper + sizes.fore) * 0.985f;
            if (far_ > most) f.hand[i].end = root + line * (most / far_);
        }
    }
    return f;
}

struct Manner { float lean, bow, nod, roll, twist, sway, swing, elbow, apart, lift, bounce, toes; };
static const Manner manners[3][styles] = {
    {{3, 2, 0, 1.5f, 5, 0.012f, 0.24f, 0.10f, 0.095f, 0.09f, 0.024f, 7},
     {0, -4, -2, 4.5f, 9, 0.03f, 0.3f, 0.06f, 0.125f, 0.08f, 0.028f, 14},
     {5, 12, 9, 1, 3, 0.01f, 0.13f, 0.12f, 0.08f, 0.075f, 0.018f, 3},
     {6, 1, -2, 2, 7, 0.008f, 0.32f, 0.2f, 0.08f, 0.12f, 0.028f, 5}},
    {{7, 2, -2, 2, 9, 0.01f, 0.26f, 0.8f, 0.085f, 0.2f, 0.035f, 5},
     {4, 0, -3, 3.5f, 6, 0.02f, 0.18f, 0.55f, 0.11f, 0.15f, 0.028f, 10},
     {11, 7, 2, 1.5f, 11, 0.008f, 0.3f, 0.95f, 0.075f, 0.24f, 0.04f, 3},
     {6, 9, 7, 4, 12, 0.025f, 0.2f, 0.45f, 0.1f, 0.13f, 0.03f, 8}},
    {{13, 3, -8, 2, 13, 0.006f, 0.34f, 1, 0.07f, 0.34f, 0.045f, 2},
     {8, -2, -5, 2, 10, 0.006f, 0.4f, 1.1f, 0.065f, 0.4f, 0.04f, 1},
     {18, 7, -14, 3, 15, 0.012f, 0.3f, 0.8f, 0.085f, 0.3f, 0.05f, 5},
     {10, 5, -4, 5, 18, 0.02f, 0.36f, 0.6f, 0.1f, 0.28f, 0.055f, 9}}};

Pace paceFor(float speed, Pace before) {
    float slack = 0.25f;
    auto past = [&](Pace p, float at) { return speed > at + (before >= p ? -slack : slack); };
    return past(Pace::Run, 5.1f) ? Pace::Run : past(Pace::Jog, 2.6f) ? Pace::Jog : past(Pace::Walk, 0.45f) ? Pace::Walk : Pace::Stand;
}

float strideOf(Pace pace, float speed) {
    if (pace == Pace::Walk) return std::clamp(0.72f + speed * 0.36f, 0.85f, 1.278f);
    if (pace == Pace::Jog) return std::clamp(1.1f + speed * 0.3f, 1.7f, 2.28f);
    return std::clamp(1.5f + speed * 0.25f, 2.6f, 3.28f);
}

Figure striding(const Gait& g) {
    const Manner& m = manners[std::clamp((int)g.pace - 1, 0, 2)][g.style % styles];
    static constexpr float duties[3] = {0.61f, 0.36f, 0.25f}, highs[3] = {0.984f, 0.962f, 0.95f};
    int kind = std::clamp((int)g.pace - 1, 0, 2);
    bool walk = kind == 0;
    float stride = strideOf(g.pace, g.speed), duty = duties[kind], reach = std::min(duty * stride, walk ? 0.78f : 0.8f) / 2;
    float ahead = g.way.z, beside = g.way.x, along = std::abs(ahead), backwards = ahead < -0.3f ? -1.f : 1.f;
    reach *= 1 - 0.35f * std::abs(beside);
    Figure f;
    float beat = g.phase * whole;
    float rise = std::cos(beat * 2 - duty * whole) * (walk ? 1.f : -1.f);
    f.hips = {std::sin(beat) * m.sway, highs[kind] + rise * m.bounce, 0};
    f.pelvis = use::euler({m.lean * 0.55f * (backwards > 0 ? along : -0.4f), std::sin(beat) * m.twist * 0.5f * along, std::sin(beat) * m.roll - beside * 3});
    f.back = {m.lean * 0.45f + m.bow, -std::sin(beat) * m.twist * 1.5f, -std::sin(beat) * m.roll * 0.9f};
    f.look = {m.nod - m.lean * 0.5f - m.bow * 0.5f, std::sin(beat) * m.twist, 0};
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f, u = std::fmod(g.phase + (i ? 0.f : 0.5f), 1.f), off, up, pitch;
        if (u < duty) {
            float t = u / duty;
            off = reach * (1 - 2 * t), up = 0;
            pitch = walk ? use::mix(-20, 0, use::ramp(t, 0, 0.16f)) + use::ramp(t, 0.7f, 1) * 34 : use::mix(-6, 0, use::ramp(t, 0, 0.2f)) + use::ramp(t, 0.5f, 1) * 42;
            up = use::ramp(t, 0.7f, 1) * (walk ? 0.055f : 0.075f);
        } else {
            float t = (u - duty) / (1 - duty);
            off = use::mix(-reach, reach, use::smooth(t));
            float start = walk ? 0.055f : 0.075f;
            up = start * (1 - use::ramp(t, 0, 0.35f)) + m.lift * std::sin(std::pow(t, walk ? 0.8f : 0.62f) * whole / 2);
            pitch = use::mix(walk ? 34.f : 42.f, walk ? 48.f : 74.f, use::ramp(t, 0, 0.2f)) * (1 - use::ramp(t, 0.25f, 0.8f)) + (walk ? -20.f : -6.f) * use::ramp(t, 0.6f, 1);
        }
        V step = V{beside * off, 0, ahead * off};
        float line = mirror * m.apart + step.x;
        f.foot[i] = {{line, sizes.sole + up, step.z + 0.02f - (walk ? 0 : 0.05f)}, {mirror * 0.16f + line * 0.3f, 0.7f, 1.4f}, sole(mirror * m.toes, pitch * (backwards > 0 ? 1 : 0.35f) * std::max(0.45f, along))};
        float arm = -std::sin((g.phase + (i ? 0.f : 0.5f)) * whole + whole * 0.25f) * m.swing * std::max(0.35f, along) * backwards;
        float bent = std::min(m.elbow, 1.f), forward = std::max(0.f, arm), behind = std::max(0.f, -arm);
        V low{mirror * (0.27f + m.sway), f.hips.y - 0.12f + std::abs(arm) * 0.25f, 0.04f + arm * 1.05f};
        V high{mirror * (0.25f - forward * 0.25f), f.hips.y + 0.16f + forward * 0.62f - behind * 0.2f, 0.18f + arm * 0.8f};
        V hand = use::mix(low, high, bent);
        f.hand[i] = {hand, {mirror * 0.42f, f.hips.y + 0.05f, -0.55f - behind}, handOn(use::mix(V{mirror * 0.05f, -1, 0.15f + arm}, V{-mirror * 0.15f, 0.35f + forward, 0.95f}, bent), {-mirror, 0, bent * 0.15f})};
    }
    f.curl = kind == 2 ? (g.style == 1 ? 12.f : 72.f) : kind == 1 ? 58.f : 26.f;
    f = within(f);
    if (float gone = build(f).missing; gone > 0) f.hips.y -= gone * 1.25f;
    return f;
}

Figure jumping(int style, float time, float rise, float speed) {
    float up = use::ramp(rise, -1.5f, 2.5f), land = use::ramp(-rise, 2.5f, 7), open = use::ramp(time, 0, 0.16f);
    Figure f;
    f.hips = {0, 0.9f, 0};
    f.pelvis = use::euler({use::mix(10, -2, up) + std::min(speed, 6.f) * 1.2f, 0, 0}), f.back = {use::mix(12, 2, up), 0, 0}, f.look = {use::mix(6, -8, up), 0, 0};
    struct Shape { V foot[2], hand[2]; float pitch[2]; };
    static const Shape shapes[jumps] = {
        {{{-0.1f, 0.42f, 0.16f}, {0.1f, 0.34f, 0.08f}}, {{-0.4f, 1.28f, 0.28f}, {0.4f, 1.22f, 0.3f}}, {22, 30}},
        {{{-0.09f, 0.3f, -0.42f}, {0.09f, 0.42f, 0.42f}}, {{-0.3f, 1.3f, 0.42f}, {0.36f, 1.0f, -0.22f}}, {62, -4}},
        {{{-0.1f, 0.24f, -0.1f}, {0.1f, 0.2f, -0.14f}}, {{-0.28f, 1.68f, 0.3f}, {0.28f, 1.66f, 0.32f}}, {48, 50}},
        {{{-0.1f, 0.52f, 0.3f}, {0.1f, 0.18f, -0.16f}}, {{-0.42f, 1.02f, -0.12f}, {0.34f, 1.46f, 0.38f}}, {10, 52}}};
    const Shape& s = shapes[style % jumps];
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f;
        V foot = use::mix({mirror * 0.1f, 0.12f, -0.05f}, s.foot[i], open), down{mirror * 0.11f, 0.16f, 0.12f - mirror * 0.05f};
        f.foot[i] = {use::mix(foot, down, land), {mirror * 0.2f, 0.95f, 1.1f}, sole(mirror * 5, use::mix(use::mix(40, s.pitch[i], open), 8, land))};
        V hand = use::mix(s.hand[i], V{mirror * 0.46f, 1.12f, 0.14f}, land);
        f.hand[i] = {hand, {mirror * 0.75f, 0.95f, -0.35f}, handOn({mirror * 0.25f, 0.45f, 0.8f}, {-mirror * 0.6f, -0.8f, 0.1f})};
    }
    f.curl = style == 1 || style == 3 ? 55 : 24;
    return within(f);
}

Over overFor(float height, float speed, int roll) {
    if (height > 1.25f) return Over::Hands;
    if (height < 0.8f && speed > 3.4f) return roll % 3 == 0 ? Over::Speed : Over::Hurdle;
    if (speed > 2.4f) return roll % 2 ? Over::Speed : Over::Through;
    return roll % 3 == 2 ? Over::Through : Over::Hands;
}

static Figure sideways(float top, float away, float share) {
    float over = use::ramp(share, 0.25f, 0.6f), land = use::ramp(share, 0.78f, 1);
    Figure f;
    f.hips = {0.04f * over, 0.9f - 0.2f * over * (1 - land), 0};
    f.pelvis = use::euler({10, 12 * over, -26 * over * (1 - land)}), f.back = {14, -10 * over, 18 * over * (1 - land)}, f.look = {-10, 4, 8 * over * (1 - land)};
    float grip = std::clamp(top + 0.045f, 0.42f, 1.5f), let = use::ramp(0.95f - grip, 0, 0.35f);
    f.hand[0] = {use::mix(V{-0.24f, grip, std::clamp(away + 0.05f, -0.1f, 0.4f)}, V{-0.42f, 0.95f, -0.12f}, std::max(let * 0.8f, land)), {-0.7f, 1.1f, -0.35f}, handOn({-0.35f, -0.1f, 0.9f}, {0, -1, -0.1f})};
    f.hand[1] = {{0.42f, 1.28f - land * 0.25f, 0.24f}, {0.8f, 1.0f, -0.3f}, handOn({0.3f, 0.35f, 0.85f}, {-0.5f, -0.85f, 0})};
    f.foot[1] = {use::mix(use::mix(V{0.14f, 0.12f, -0.14f}, V{0.44f, 0.56f, 0.24f}, over), V{0.13f, 0.14f, 0.24f}, land), {0.4f, 1.1f, 1}, sole(18 * over, use::mix(32, 4, over))};
    f.foot[0] = {use::mix(use::mix(V{-0.1f, 0.1f, -0.2f}, V{0.26f, 0.42f, -0.08f}, over), V{-0.1f, 0.16f, -0.2f}, land), {0.1f, 0.9f, 1.1f}, sole(0, use::mix(44, 26, over))};
    f.curl = 14;
    return within(f);
}

static Figure through(float top, float away, float share) {
    float tuck = use::ramp(share, 0.25f, 0.55f), out = use::ramp(share, 0.72f, 0.98f), folded = tuck * (1 - out);
    Figure f;
    f.hips = {0, 0.9f, -0.06f};
    f.pelvis = use::euler({10 + 30 * folded, 0, 0}), f.back = {16 + 14 * folded, 0, 0}, f.look = {-18 - 14 * folded, 0, 0};
    float grip = std::clamp(top + 0.045f, 0.42f, 1.6f), let = std::max(use::ramp(0.86f - grip, 0, 0.3f), out);
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f;
        f.hand[i] = {use::mix(V{mirror * 0.3f, grip, std::clamp(away + 0.04f, 0.f, 0.42f)}, V{mirror * 0.4f, 0.98f, 0.1f}, let), {mirror * 0.75f, 1.15f, -0.25f}, handOn({mirror * -0.1f, -0.15f, 1}, {0, -1, -0.15f})};
        V start{mirror * 0.11f, 0.11f, -0.16f}, tight{mirror * 0.09f, 0.5f, 0.2f}, land{mirror * 0.11f, 0.15f, 0.26f - mirror * 0.05f};
        f.foot[i] = {use::mix(use::mix(start, tight, tuck), land, out), {mirror * 0.14f, 1.3f, 1}, sole(mirror * 4, use::mix(use::mix(40, 24, tuck), 0, out))};
    }
    f.curl = 12;
    return within(f);
}

static Figure hurdling(float share) {
    float open = use::ramp(share, 0.1f, 0.45f) * (1 - use::ramp(share, 0.75f, 1) * 0.6f);
    Figure f;
    f.hips = {0, 0.91f, 0};
    f.pelvis = use::euler({10 + 12 * open, 0, 0}), f.back = {8 + 14 * open, -10 * open, 0}, f.look = {-12, 6 * open, 0};
    f.foot[1] = {use::mix(V{0.1f, 0.16f, 0.1f}, V{0.1f, 0.58f, 0.62f}, open), {0.16f, 1.3f, 0.8f}, sole(0, use::mix(20, -18, open))};
    f.foot[0] = {use::mix(V{-0.1f, 0.12f, -0.3f}, V{-0.4f, 0.5f, -0.3f}, open), {-0.9f, 0.8f, 0.35f}, sole(-28 * open, 52)};
    f.hand[0] = {{-0.26f, 1.2f, 0.28f + 0.24f * open}, {-0.6f, 0.95f, -0.2f}, handOn({0.1f, 0.25f, 0.95f}, {0.8f, -0.5f, 0})};
    f.hand[1] = {{0.38f, 1.05f, 0.05f - 0.25f * open}, {0.65f, 1.1f, -0.6f}, handOn({0.1f, 0.1f, 0.95f}, {-1, 0, 0})};
    f.curl = 50;
    return within(f);
}

Figure overWith(Over over, float top, float away, float share) { return over == Over::Speed ? sideways(top, away, share) : over == Over::Through ? through(top, away, share) : hurdling(share); }
}
