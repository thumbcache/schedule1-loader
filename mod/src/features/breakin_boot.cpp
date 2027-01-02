#include "breakin_parts.hpp"

namespace breakin {
using moves::handOn;
using use::mix;
using use::ramp;
enum Opens { Up, Down, Left, Right, Twin };

static Q lidTurn(const Job& job, float open) {
    float a = job.reach.swivelAt * open * open * (3 - 2 * open);
    Q frame = use::around({0, 1, 0}, job.reach.swivelIn), turn;
    if (job.style == Up || job.style == Down) turn = use::around({1, 0, 0}, job.style == Up ? a : -a);
    else turn = use::around({0, 1, 0}, job.style == Right ? -a : a);
    return frame * turn * use::inverse(frame);
}

V lipAt(const Job& job, float open, float side) {
    V lip = job.reach.entry + use::turn(lidTurn(job, open), job.reach.grip - job.reach.entry);
    if (job.style == Twin) return side < 0 ? lip : V{2 * job.reach.grip.x + 0.1f - lip.x, lip.y, lip.z};
    return side < 0 ? V{lip.x - 0.38f, lip.y, lip.z} : lip;
}

static float farFromBody(V lip, float side, float first) {
    V shoulder{side * 0.19f, 1.4f, 0.1f};
    float most = std::max(first, 0.62f);
    return std::max({ramp(use::length(lip - shoulder), most + 0.06f, most + 0.3f), ramp(lip.y, 1.58f, 1.76f), 1 - ramp(lip.z, 0.1f, 0.25f)});
}

static float letGo(const Job& job, float open, float side) {
    float most = 0, first = use::length(lipAt(job, 0, side) - V{side * 0.19f, 1.4f, 0.1f});
    for (float u = 0; u < open; u += 0.02f) most = std::max(most, farFromBody(lipAt(job, u, side), side, first));
    return std::max(most, farFromBody(lipAt(job, open, side), side, first));
}

static Q gripFor(const Job& job, float open, float side) {
    if (job.style == Up) return use::mix(handOn({-0.1f * side, 0.1f, 1}, {-0.75f * side, 0.66f, -0.14f}), handOn({-0.1f * side, 0.75f, 0.66f}, {-0.9f * side, 0.2f, -0.36f}), ramp(open, 0.15f, 0.8f));
    if (job.style == Down) return use::mix(handOn({-0.15f * side, -0.25f, 0.95f}, {0, -0.95f, -0.25f}), handOn({-0.15f * side, -0.55f, 0.83f}, {0, -0.83f, -0.55f}), open);
    Q pull = handOn({-0.5f * side, 0.15f, 0.85f}, {-0.85f * side, 0, -0.5f});
    return use::around({0, 1, 0}, job.reach.swivelAt * open * (job.style == Right || (job.style == Twin && side > 0) ? -0.3f : 0.3f)) * pull;
}

static Figure leaned(V to, float much) {
    float low = 1 - ramp(to.y, 0.75f, 1.15f), far_ = ramp(to.z, 0.4f, 0.95f);
    Figure f;
    f.hips = {to.x * 0.12f, mix(1.0f, 0.97f - 0.17f * low, much), mix(0, -0.1f * low - 0.03f, much)};
    f.pelvis = use::euler({mix(5, 8 + 24 * low + 10 * far_, much), 0, 0}), f.back = {mix(6, 8 + 22 * low + 8 * far_, much), 0, 0};
    f.look = {mix(8, 12 - 26 * low, much), std::clamp(to.x * 30, -20.f, 20.f), 0};
    return f;
}

static Figure lifting(const Job& job, float t) {
    float open = use::clamp01(t / job.seconds), heave = use::pulse(open, 0, 0.18f, 0.5f);
    bool both = job.style == Twin || job.style == Down;
    float let[2] = {both ? letGo(job, open, -1) : 1, letGo(job, open, 1)}, busy = 1 - let[1];
    Figure f = leaned(mix(lipAt(job, 0), lipAt(job, open), 0.8f), mix(0.35f, 1, busy));
    f.hips.y -= 0.03f * heave, f.hips.z -= job.style == Down ? 0.1f * open : 0.03f * heave;
    f.hips.z -= 0.7f * busy * std::max(0.f, 0.46f - lipAt(job, open).z);
    stand(f, 0.13f, 0.09f, -1);
    for (int i = 0; i < 2; i++) {
        float side = i ? 1.f : -1.f;
        hang(f, i, 0.1f);
        if (!i && !both) continue;
        V on = lipAt(job, open, side);
        Q hold = gripFor(job, open, side);
        V wrist = on - use::turn(hold, {0, 0.1f, 0.028f});
        f.hand[i] = {mix(wrist, f.hand[i].end, let[i]), f.hips + V{side * 0.62f, 0.05f, -0.35f}, use::mix(hold, f.hand[i].facing, let[i])};
        f.grasp[i] = OnHandle, f.grasped[i] = 1 - ramp(let[i], 0, 0.3f);
    }
    f.curl = 26;
    return f;
}

static use::Place pocketed() { return {{0.26f, 0.97f, 0.05f}, handOn({-0.3f, -0.93f, 0.15f}, {-0.93f, 0.25f, -0.1f})}; }
static use::Place grabAt(const Job& job) {
    Q hand = handOn({-0.12f, -0.4f, 0.91f}, {-0.1f, -0.9f, -0.42f});
    return {job.reach.grip + V{0, job.reach.swivelAt / 2, 0} - use::turn(hand, {0, 0.1f, 0.022f + job.reach.swivelAt * 0.2f}), hand};
}

static use::Place fetchHand(const Job& job, float t) {
    use::Place rest = pocketed(), take = grabAt(job);
    V front = job.reach.entry + V{0.05f, 0.12f, -0.08f}, ready{0.27f, std::min(1.12f, take.at.y + 0.3f), 0.24f};
    Q see = handOn({-0.55f, 0.15f, 0.82f}, {-0.3f, -0.9f, 0.1f});
    float out = ramp(t, 0, fetchGrab - 0.1f), back = ramp(t, fetchGrab + 0.1f, fetchGrab + 0.5f), stow = ramp(t, fetchGrab + 0.48f, fetchGone);
    use::Place on{mix(mix(ready, front, out), mix(front, take.at, out), out), use::mix(see, take.facing, out)};
    use::Place away{mix(mix(take.at, front, back), mix(front, ready, back), back), use::mix(take.facing, see, back)};
    use::Place now = back > 0 ? away : on;
    return {mix(now.at, rest.at, stow), use::mix(now.facing, rest.facing, stow)};
}

Item fetchAt(const Job& job, float t) {
    use::Place take = grabAt(job);
    Q flat = use::around({0, 1, 0}, job.reach.swivelIn);
    if (t < fetchGrab) return {{job.reach.grip, flat}};
    use::Place hand = fetchHand(job, std::min(t, fetchGone));
    Q turned = hand.facing * use::inverse(take.facing);
    return {{hand.at + use::turn(turned, job.reach.grip - take.at), turned * flat}, true, t >= fetchGone};
}

static Figure fetching(const Job& job, float t) {
    float in = use::pulse(t, 0, fetchGrab, fetchGrab + 0.56f);
    use::Place hand = fetchHand(job, t);
    Figure f = leaned(job.reach.grip, in);
    f.pelvis = f.pelvis * use::euler({0, -14 * in, 0}), f.back.y = -10 * in;
    stand(f, 0.14f, 0.1f, -1);
    f.foot[0].end.z += 0.05f;
    V rim = job.reach.entry + V{-0.22f, 0.02f, 0};
    Q flat = handOn({0.25f, -0.2f, 0.95f}, {0, -0.97f, -0.22f});
    hang(f, 0, 0.1f);
    f.hand[0] = {mix(f.hand[0].end, rim - use::turn(flat, {0, 0.09f, 0.022f}), in), f.hips + V{-0.62f, 0.1f, -0.25f}, use::mix(f.hand[0].facing, flat, in)};
    f.hand[1] = {hand.at, f.hips + V{0.62f, 0.05f, -0.3f}, hand.facing};
    f.grasp[0] = OnRim, f.grasped[0] = in;
    f.grasp[1] = job.reach.swivelAt > 0.08f ? OnCase : OnCash, f.grasped[1] = ramp(t, fetchGrab - 0.12f, fetchGrab + 0.02f) * (1 - ramp(t, fetchGone - 0.1f, fetchGone + 0.1f));
    f.curl = 26;
    return f;
}

Figure booting(const Job& job, float t) {
    if (job.kind == Kind::Lift) return natural(reachedIn(lifting(job, t), 0.03f, 0.1f), 62);
    return natural(reachedIn(fetching(job, t), 0.05f, 0.2f), 62);
}
}
