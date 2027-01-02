#include "breakin_parts.hpp"

namespace breakin {
using moves::handOn;
using use::during;
using use::mix;
using use::ramp;

static float soil(const Job& job) { return std::clamp(-job.floor, 0.2f, 1.1f); }
static V spotOf(const Job& job) { return {0.02f, soil(job), gapOf(job.kind) + std::clamp(job.reach.deep, 0.2f, 0.7f)}; }

static void rimHand(Figure& f, const Job& job, float high, float x) {
    Q flat = handOn({0.22f, -0.25f, 0.94f}, {0.08f, -0.96f, -0.24f});
    f.hand[0] = {V{x, high + 0.026f, gapOf(job.kind) + 0.02f} - use::turn(flat, {0, 0.075f, 0.014f}), {-0.72f, high + 0.15f, -0.25f}, flat};
}

static void down(Figure& f, const Job& job, float t) {
    if (job.style == 1) squat(f, 0.53f, -0.22f);
    else {
        kneel(f, 0.51f, -0.12f);
        f.foot[0] = {{-0.15f, 0.13f, -0.51f}, {-0.28f, -0.5f, 0.6f}, flatFoot(-8, 62)};
    }
    f.hips = f.hips + V{jitter(t * 0.3f, 2) * 0.006f, jitter(t * 0.28f, 5) * 0.004f + 0.003f * std::sin(t * 2.3f), 0};
}

static Figure sowing(const Job& job, float t) {
    V spot = spotOf(job);
    float out = ramp(t, 0.12f, 0.5f), press = use::pulse(t, 0.5f, 0.68f, 0.9f), cover = during(t, 0.86f, 1.02f, 1.86f, 2.0f), back = ramp(t, 2.0f, 2.45f), pats = 0;
    for (float at : {1.5f, 1.76f}) pats = std::max(pats, use::pulse(t, at - 0.11f, at, at + 0.13f));
    float sweep = std::sin(ramp(t, 0.92f, 1.38f) * 6.2832f), away = out * (1 - back);
    Figure f;
    down(f, job, t);
    f.pelvis = use::euler({10 + 8 * away, 6 * away, 0}), f.back = {18 + 16 * away, -6 * away, 0}, f.look = {20 - 14 * away + jitter(t * 0.4f, 3), 2, 0};
    Q pinch = handOn({-0.1f, -0.72f, 0.68f}, {-0.2f, -0.66f, -0.72f}), flat = handOn({-0.28f, -0.24f, 0.93f}, {0.02f, -0.97f, -0.24f}), pocket = handOn({-0.35f, -0.85f, 0.3f}, {-1, 0.1f, -0.2f});
    V seed = spot + V{0, 0.05f - 0.065f * press, 0} - use::turn(pinch, {-0.02f, 0.108f, 0.055f});
    V palm = spot + V{0.055f * sweep, 0.03f - 0.012f * pats + 0.045f * use::pulse(t, 1.34f, 1.42f, 1.52f) + 0.04f * use::pulse(t, 1.54f, 1.63f, 1.74f), -0.02f + 0.03f * std::cos(ramp(t, 0.92f, 1.38f) * 6.2832f)} - use::turn(flat, {0, 0.085f, 0.014f});
    V rest = pocketAt(f, 1), reach = mix(seed, palm, cover);
    f.hand[1] = {mix(rest, reach, away) + V{0.05f, 0.1f, 0} * std::sin(away * 3.14159f), {0.66f, 0.55f, -0.3f}, use::mix(pocket, use::mix(pinch, flat, cover), away)};
    rimHand(f, job, soil(job) + 0.03f, -0.24f);
    f.curl = 24, f.grasp[1] = PinchRight, f.grasped[1] = (1 - ramp(t, 0.66f, 0.84f)) * (1 - back);
    return f;
}

float pouring(float t) { return during(t, waterFrom, waterFrom + 0.35f, waterTo - 0.3f, waterTo); }
V roseAt(const Figure& f) {
    moves::Body b = moves::build(f);
    return moves::boneAt(b, moves::RightHand) + use::turn(b.turn[moves::RightHand], tipOf(Can));
}

static Figure watering(const Job& job, float t) {
    V spot = spotOf(job);
    float pour = pouring(t), come = ramp(t, 0, 0.5f), side = -std::cos(ramp(t, waterFrom + 0.1f, waterTo) * 6.2832f) * during(t, waterFrom - 0.2f, waterFrom + 0.4f, waterTo - 0.3f, waterTo + 0.2f);
    Figure f;
    f.hips = {0.02f + 0.05f * side, 0.97f - 0.03f * pour + 0.003f * std::sin(t * 2.4f), -0.08f};
    stand(f, 0.14f, 0.07f, 1);
    f.pelvis = use::euler({8 + 6 * pour, 10 * side, 0}), f.back = {9 + 7 * pour, 9 * side, -3 * pour}, f.look = {20, 5 * side, 0};
    Q turned = use::around({0, 1, 0}, 12 * side) * use::euler({2 + 40 * pour + 1.5f * std::sin(t * 9) * pour, 0, 0});
    V rose = mix(V{0.24f, 0.86f, 0.52f}, V{spot.x + 0.1f + 0.24f * side, spot.y + 0.36f, spot.z - 0.12f}, come * mix(0.6f, 1, pour));
    f.hand[1] = wield(Can, rose, turned, {0.72f, 1.2f, -0.35f});
    V high = rose - use::turn(turned, {0, 0.262f, 0.372f});
    Q under = turned * handOn({0.75f, 0.1f, 0.6f}, {0.5f, 0.72f, 0.45f});
    V below = high + use::turn(turned, {-0.075f, 0.03f, -0.07f}) - use::turn(under, {0, 0.085f, 0.014f});
    f.hand[0] = {below, {-0.6f, 0.7f, -0.3f}, under};
    f.curl = 30, f.grasp[1] = OnCan;
    return f;
}

static Figure harvesting(const Job& job, float t) {
    V spot = spotOf(job);
    float each = 1.05f;
    int n = t < 0.15f + each ? 0 : 1;
    float u = t - 0.15f - n * each, out = ramp(u, 0, 0.4f), twist = use::pulse(u, 0.4f, 0.54f, 0.66f), pull = ramp(u, 0.56f, 0.74f), home = ramp(u, 0.66f, 1.05f), tall = ramp(spot.y, 0.45f, 0.75f), busy = out * (1 - home);
    float leave = ramp(t, harvestDone + 0.15f, harvestTime - 0.1f);
    Figure f;
    if (tall > 0.5f) {
        f.hips = {0, 0.9f + 0.004f * std::sin(t * 2.3f), -0.14f};
        stand(f, 0.17f, 0.1f, 1);
    } else down(f, job, t);
    f.pelvis = use::euler({mix(11, 20, tall) + 6 * busy, 5 * busy, 0}), f.back = {mix(20, 18, tall) + 9 * busy - 4 * pull * (1 - home), -5 * busy, 0}, f.look = {mix(14, 12, tall), 3 * std::sin(t * 1.9f), 0};
    V stem = spot + V{n ? -0.07f : 0.05f, n ? 0.03f : 0, n ? 0.02f : -0.02f};
    Q hold = use::around({0, 0, 1}, 26 * twist) * handOn({-0.3f, -0.2f, 0.93f}, {-0.86f, -0.1f, -0.4f}), put = handOn({-0.35f, -0.85f, 0.3f}, {-1, 0.1f, -0.2f});
    V at = stem - use::turn(hold, {0, 0.098f, 0.03f}) + V{0.03f, 0.13f, -0.09f} * pull;
    V pocket = pocketAt(f, 1) + V{0.02f, 0.02f, 0.02f};
    f.hand[1] = {mix(pocket, at, busy) + V{0.12f, -0.05f, 0.14f} * std::sin(busy * 3.14159f), f.hips + V{0.8f, 0.3f, -0.45f}, use::mix(put, hold, busy)};
    Q gather = handOn({0.42f, -0.1f, 0.9f}, {0.8f, -0.25f, -0.35f});
    V aside = spot + V{-0.1f + 0.012f * std::sin(t * 2.1f), -0.05f, -0.03f} - use::turn(gather, {0, 0.09f, 0.03f}), ready = f.hips + V{-0.25f, 0.1f, 0.24f};
    f.hand[0] = {mix(ready, aside, ramp(t, 0.05f, 0.45f) * (1 - leave)), {-0.68f, spot.y + 0.02f, -0.3f}, gather};
    f.curl = 30, f.grasp[1] = OnStem, f.grasped[1] = ramp(u, 0.3f, 0.42f) * (1 - ramp(home, 0.85f, 1));
    f.grasp[0] = OnStem, f.grasped[0] = 0.55f * ramp(t, 0.35f, 0.55f) * (1 - leave);
    return f;
}

static Figure benching(const Job& job, float t) {
    float table = soil(job), gap = gapOf(Kind::Bench), come = ramp(t, 0, 0.4f), work = during(t, 0.35f, 0.55f, 1.75f, 1.9f), lift = ramp(t, 1.85f, 2.35f), leave = ramp(t, benchDone + 0.15f, benchTime);
    float round_ = t * 6.4f;
    Figure f;
    f.hips = {0.01f * std::sin(t * 1.3f), 1.0f + 0.003f * std::sin(t * 2.4f), -0.06f + 0.01f * std::sin(round_) * work};
    stand(f, 0.12f, 0.07f, 1);
    f.pelvis = use::euler({8 + 4 * work, 0, 0}), f.back = {13 + 5 * work - 6 * lift * (1 - leave), 4 * lift * (1 - leave), 0}, f.look = {20 - 16 * lift * (1 - leave), 3 * lift, 0};
    Q left = handOn({0.5f, -0.12f, 0.86f}, {0.06f, -0.98f, -0.18f}), rub = handOn({-0.5f, -0.16f, 0.85f}, {-0.08f, -0.97f, -0.22f}), carry = handOn({-0.35f, 0.1f, 0.93f}, {-0.25f, -0.95f, 0.1f});
    V heap{0, table + 0.03f, gap + 0.14f};
    V knead = heap + V{0.045f + 0.035f * std::cos(round_) * work, 0.012f + 0.006f * std::sin(round_ * 2) * work, 0.035f * std::sin(round_) * work} - use::turn(rub, {0, 0.085f, 0.016f});
    V steady = heap + V{-0.07f - 0.01f * std::cos(round_) * work, 0.008f, -0.01f * std::sin(round_) * work} - use::turn(left, {0, 0.085f, 0.016f});
    V over = V{0.1f, table + 0.46f, gap + 0.36f} - use::turn(carry, {0, 0.11f, 0.03f});
    V readyR = f.hips + V{0.26f, 0.12f, 0.24f}, readyL = f.hips + V{-0.26f, 0.12f, 0.24f};
    f.hand[1] = {mix(mix(mix(readyR, knead, come), over, lift), readyR, leave) + V{0, 0.07f, -0.05f} * std::sin(lift * 3.14159f), {0.62f, table - 0.1f, -0.3f}, use::mix(rub, carry, lift * (1 - leave))};
    f.hand[0] = {mix(mix(readyL, steady, come), readyL, leave), {-0.62f, table - 0.1f, -0.3f}, left};
    f.curl = 16, f.grasp[1] = OnCash, f.grasped[1] = during(t, 1.72f, 1.88f, 2.36f, benchDone) * 0.9f;
    return f;
}

Figure farming(const Job& job, float t) {
    switch (job.kind) {
    case Kind::Sow: return natural(reachedIn(sowing(job, t), 0.05f, 0.05f), 62);
    case Kind::Water: return reachedIn(watering(job, t), 0.04f, 0.2f);
    case Kind::Harvest: return natural(reachedIn(harvesting(job, t), 0.05f, 0.05f), 62);
    default: return natural(reachedIn(benching(job, t), 0.04f, 0.15f), 62);
    }
}
}
