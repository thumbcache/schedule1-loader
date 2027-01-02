#include "breakin_parts.hpp"

namespace breakin {
using moves::handOn;
using use::mix;
using use::Place;
using use::ramp;
static constexpr float jarHigh = 0.16f, jarWide = 0.058f, lidHigh = 0.1454f, palmUp = 0.084f, palmOut = 0.03f;

float coinTime(int style) { return style == Jar ? jarTime : style == Box ? boxTime : drawerTime; }
int scoopAt(float t) { return std::clamp(int(std::floor((t - scoopFrom) / scoopLong)), 0, scoops - 1); }
static float within(float t) { return (t - scoopFrom) / scoopLong - (float)scoopAt(t); }
static V wristAt(V palm, Q hand, float up = palmUp, float out = palmOut) { return palm - use::turn(hand, {0, up, out}); }
static V inThing(const Job& job, V at) { return job.reach.grip + use::turn(use::around({0, 1, 0}, job.reach.swivelIn), at); }
static bool lowDown(const Job& job) { return job.reach.grip.y < lowBelow; }

static Place pouchAt(const Job& job, float t) {
    V g = job.reach.grip;
    bool jar = job.style == Jar;
    bool down = lowDown(job);
    float mouth = down ? std::clamp(g.y + 0.14f, 0.5f, 0.7f) : g.y + 0.192f, end = coinTime(job.style);
    float in = ramp(t, jar ? 2.2f : 0.3f, jar ? 2.75f : scoopFrom) * (1 - ramp(t, end - 0.34f, end));
    V held{g.x - (jar ? 0.2f : 0.235f), mouth - 0.19f, down ? std::clamp(g.z - 0.15f, 0.24f, 0.34f) : g.z - 0.03f}, belt{-0.25f, std::min(mouth, 0.96f) - 0.19f, 0.1f};
    return {mix(belt, held, in) + V{0, jar || !down ? 0 : -0.006f * use::pulse(within(t), 0.62f, 0.72f, 0.9f), 0}, {}};
}
static V mouthOf(const Place& pouch) { return pouch.at + V{0, 0.19f, 0}; }

static Place jarAt(const Job& job, float t) {
    V down = job.reach.grip, mouth = mouthOf(pouchAt(job, (pourFrom + pourTo) / 2));
    float up = ramp(t, 2.45f, pourFrom) * (1 - ramp(t, pourTo, 4.85f)), tip = ramp(t, 2.75f, pourFrom + 0.35f) * (1 - ramp(t, pourTo - 0.05f, 4.6f));
    float shake = use::pulse(t, pourFrom + 0.45f, pourFrom + 0.8f, pourTo) * std::sin((t - pourFrom) * 32);
    Q turn = use::around({0, 0, 1}, 112 * tip + 4 * shake);
    V over = mouth + V{0.012f, 0.05f + 0.008f * shake, 0} - use::turn(turn, {-0.03f * tip, jarHigh, 0});
    return {mix(down, over, up) + V{0, 0.05f * std::sin(up * 3.14159f), 0}, turn};
}

static float unscrewed(float t) { return ramp(t, 0.5f, 0.78f) * 0.5f + ramp(t, 1.02f, 1.3f) * 0.5f; }
static Place lidAt(const Job& job, float t) {
    V on = job.reach.grip + V{0, lidHigh + 0.006f * unscrewed(t), 0}, aside = job.reach.grip + V{0.17f, 0.001f, -0.01f};
    float off = ramp(t, 1.34f, 1.82f);
    return {mix(on, aside, off) + V{0, 0.07f * std::sin(off * 3.14159f), 0}, use::around({0, 1, 0}, -130 * unscrewed(t))};
}

static V cupAt(const Job& job, int n) {
    if (job.style == CoinDrawer) return inThing(job, {-0.05f + 0.05f * (float)n, -0.045f, 0.06f - pullLong});
    return inThing(job, {-0.079f + 0.079f * (float)n, 0.05f, 0.05f});
}

static Place scoopHand(const Job& job, float t) {
    float u = within(t), down = ramp(u, 0, 0.34f), back = ramp(u, 0.44f, 0.72f), tip = use::pulse(u, 0.66f, 0.8f, 1);
    Q dig = handOn({-0.15f, -0.62f, 0.77f}, {-0.1f, -0.77f, -0.62f}), full = handOn({-0.72f, -0.12f, 0.68f}, {0, 0.98f, 0.15f}), pour = handOn({-0.8f, -0.45f, 0.4f}, {-0.45f, 0.35f, -0.5f});
    V cup = cupAt(job, scoopAt(t)), above = mouthOf(pouchAt(job, 2)) + V{0.06f, 0.09f, 0}, mid = mix(cup, above, 0.5f) + V{0.03f, 0.1f, -0.02f};
    auto curve = [&](V a, V b, float k) { return mix(mix(a, mid, k), mix(mid, b, k), k); };
    V palm = back > 0 ? curve(cup, above, back) : curve(above, cup, down);
    Q hand = back > 0 ? use::mix(use::mix(dig, full, ramp(u, 0.4f, 0.56f)), pour, tip) : use::mix(full, dig, down);
    return {wristAt(palm, hand, 0.095f, 0.035f), hand};
}

Coins coinsAt(const Job& job, float t) {
    Coins c;
    Q facing = use::around({0, 1, 0}, job.reach.swivelIn);
    c.pouch = pouchAt(job, t), c.pouched = t > (job.style == Jar ? 2.2f : 0.3f) && t < coinTime(job.style) - 0.06f;
    if (job.style == Jar) {
        Place jar = jarAt(job, t), lid = lidAt(job, t);
        c.body = {jar.at, jar.facing * facing}, c.lid = {lid.at, lid.facing * facing};
        c.left = 1 - ramp(t, pourFrom + 0.1f, pourTo - 0.1f), c.pour = use::pulse(t, pourFrom + 0.06f, pourFrom + 0.4f, pourTo);
        return c;
    }
    c.body = {job.reach.grip, facing}, c.turn = ramp(t, 0.22f, 0.8f), c.out = ramp(t, pullFrom, pullTo);
    float u = within(t);
    c.left = 1 - ((float)scoopAt(t) + (t > scoopFrom ? ramp(u, 0.36f, 0.46f) : 0)) / (float)scoops;
    Place hand = scoopHand(job, t);
    c.full = t > scoopFrom && u > 0.4f && u < 0.8f;
    c.handful = {hand.at + use::turn(hand.facing, {0, 0.095f, 0.03f}), hand.facing * use::around({1, 0, 0}, 90)};
    c.pour = c.full ? ramp(u, 0.68f, 0.76f) : 0;
    return c;
}

static void bodyFor(Figure& f, const Job& job, float in) {
    V g = job.reach.grip;
    if (lowDown(job)) {
        kneel(f, 0.52f, -0.1f);
        f.foot[0] = f.foot[1], f.foot[0].end.x = -0.16f, f.foot[0].bend.x = -0.26f, f.foot[0].facing = flatFoot(-6, 62);
        f.pelvis = use::euler({8 + 8 * in, 4, 0}), f.back = {10 + 10 * in, 2, 0}, f.look = {14, 4, 0};
        return;
    }
    float low = 1 - ramp(g.y, 0.8f, 1.1f), high = ramp(g.y, 1.2f, 1.5f);
    f.hips = {0.01f, 1.0f - 0.08f * low, -0.06f - 0.06f * low};
    f.pelvis = use::euler({8 + 12 * low - 4 * high, 3, 0}), f.back = {10 + 14 * low - 6 * high, 2, 0}, f.look = {16 - 8 * low - 14 * high, 2, 0};
    stand(f, 0.12f, 0.06f, 1);
}

static moves::Limb limb(V palm, Q hand, float side, V hips) { return {wristAt(palm, hand), hips + V{side * 0.62f, 0.06f, -0.3f}, hand}; }
static moves::Limb pouchHand(const Job& job, float t, V hips) { return limb(mouthOf(pouchAt(job, t)) + V{-0.07f, -0.02f, 0}, handOn({0.42f, -0.25f, 0.87f}, {0.85f, -0.2f, -0.45f}), -1, hips); }
static Q onSide(float side) { return handOn({-0.2f * side, 0.05f, 0.97f}, {-0.97f * side, 0, -0.2f}); }
static Q easyHand(float side) { return handOn({-0.2f * side, -0.2f, 0.95f}, {-0.8f * side, -0.5f, 0}); }

static float wristTwist(float t) { return 34 * (ramp(t, 0.24f, 0.5f) - 2 * ramp(t, 0.5f, 0.78f) + 2 * ramp(t, 0.82f, 1.02f) - 2 * ramp(t, 1.02f, 1.3f) + ramp(t, 1.4f, 1.8f)); }

static void jarRight(Figure& f, const Job& job, float t, float high) {
    Place lid = lidAt(job, t), jar = jarAt(job, t);
    Q capped = use::around({0, 1, 0}, wristTwist(t)) * handOn({-0.1f, -0.35f, 0.93f}, {0, -0.93f, -0.35f}), side = jar.facing * onSide(1);
    moves::Limb cap = limb(lid.at + V{0, 0.016f + 0.02f * use::pulse(t, 0.76f, 0.92f, 1.04f), 0}, capped, 1, f.hips);
    moves::Limb hold = limb(jar.at + use::turn(jar.facing, {jarWide, 0.085f, 0}), side, 1, f.hips);
    V ready{0.27f, high, 0.2f}, apart = job.reach.grip + V{0.17f, 0.14f, -0.1f}, bend = hold.bend + V{0, 0.12f * use::pulse(t, 2.6f, 3.4f, 4.4f), 0};
    float on = ramp(t, 0, 0.26f), over = ramp(t, 1.84f, 2.3f), off = ramp(t, 4.88f, 5.25f);
    V swap = mix(mix(cap.end, apart, over), mix(apart, hold.end, over), over);
    if (t < 1.84f) f.hand[1] = {mix(ready, cap.end, on), bend, use::mix(easyHand(1), cap.facing, on)};
    else f.hand[1] = {mix(swap, ready, off), bend, use::mix(use::mix(cap.facing, side, over), easyHand(1), off)};
    f.grasp[1] = OnJar, f.grasped[1] = t < 2.0f ? 0.7f * ramp(t, 0.2f, 0.4f) * (1 - ramp(t, 1.8f, 1.95f)) : ramp(over, 0.8f, 1) * (1 - ramp(off, 0, 0.3f));
}

static Figure jarring(const Job& job, float t) {
    Figure f;
    bodyFor(f, job, 0.6f);
    float high = std::max(0.6f, job.reach.grip.y + 0.02f), first = ramp(t, 0, 0.3f), swapped = ramp(t, 1.9f, 2.45f);
    jarRight(f, job, t, high);
    moves::Limb steady = limb(job.reach.grip + V{-jarWide, 0.07f, 0}, onSide(-1), -1, f.hips), pouch = pouchHand(job, t, f.hips);
    f.hand[0] = {mix(mix(V{-0.27f, high, 0.2f}, steady.end, first), pouch.end, swapped), steady.bend, use::mix(use::mix(easyHand(-1), steady.facing, first), pouch.facing, swapped)};
    f.grasp[0] = swapped < 0.5f ? OnJar : OnCloth, f.grasped[0] = swapped < 0.5f ? first * (1 - ramp(swapped, 0, 0.3f)) : ramp(swapped, 0.7f, 1);
    f.curl = 26;
    return f;
}

static V openerAt(const Job& job, float t) {
    if (job.style == CoinDrawer) return inThing(job, {0, -0.05f, -0.03f - pullLong * ramp(t, pullFrom, pullTo)});
    Q lid = use::around({0, 1, 0}, job.reach.swivelIn) * use::around({1, 0, 0}, 100 * ramp(t, 0.22f, 0.8f));
    return inThing(job, {0, 0.077f, 0.0916f}) + use::turn(lid, {0.03f, 0.01f, -0.186f});
}

static Figure dipping(const Job& job, float t) {
    Figure f;
    bodyFor(f, job, ramp(t, 0.5f, 1));
    float end = coinTime(job.style), on = ramp(t, 0, 0.22f), let = ramp(t, 0.66f, scoopFrom), off = ramp(t, end - 0.3f, end), high = lowDown(job) ? 0.56f : std::max(0.9f, job.reach.grip.y + 0.04f);
    Q pull = handOn({-0.3f, -0.1f, 0.94f}, {-0.1f, -0.98f, -0.1f});
    if (job.style == Box) pull = use::mix(handOn({-0.15f, 0.05f, 0.98f}, {-0.7f, 0.7f, -0.14f}), handOn({-0.15f, 0.7f, 0.7f}, {-0.85f, 0.3f, -0.45f}), ramp(t, 0.22f, 0.8f));
    V ready{0.27f, high, 0.2f}, opener = wristAt(openerAt(job, t), pull, 0.1f);
    Place dig = scoopHand(job, std::max(t, scoopFrom));
    f.hand[1] = {mix(mix(mix(ready, opener, on), dig.at, let), ready, off), f.hips + V{0.62f, 0.08f, -0.3f}, use::mix(use::mix(use::mix(easyHand(1), pull, on), dig.facing, let), easyHand(1), off)};
    moves::Limb pouch = pouchHand(job, t, f.hips);
    float held = ramp(t, 0.1f, 0.7f);
    f.hand[0] = {mix(V{-0.27f, high, 0.2f}, pouch.end, held), pouch.bend, use::mix(easyHand(-1), pouch.facing, held)};
    f.grasp[0] = OnCloth, f.grasped[0] = ramp(held, 0.6f, 1);
    f.grasp[1] = t < 0.8f ? OnHandle : OnCoins, f.grasped[1] = t < 0.8f ? on * (1 - let) : t > scoopFrom ? 0.75f * use::pulse(within(t), 0.3f, 0.5f, 0.8f) * (1 - off) : 0;
    f.curl = 30;
    return f;
}

Figure coining(const Job& job, float t) { return natural(reachedIn(job.style == Jar ? jarring(job, t) : dipping(job, t), 0.04f, 0.14f), 62, {0.75f, -0.4f, -0.3f}); }
}
