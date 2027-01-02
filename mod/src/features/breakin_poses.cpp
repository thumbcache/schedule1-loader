#include "breakin_parts.hpp"
#include "moves_math.hpp"

namespace breakin {
using moves::handOn;
using use::during;
using use::mix;
using use::ramp;

Q flatFoot(float yaw, float pitch) {
    Q turn = use::euler({pitch, yaw, 0});
    return moves::footOn(use::turn(turn, {0, -0.49f, 0.87f}), use::turn(turn, {0, 0.87f, 0.49f}));
}

static void shoulderTo(Figure& f, int side, V goal) {
    f.hips = {};
    moves::Body b = moves::build(f);
    f.hips = goal - moves::boneAt(b, side > 0 ? moves::RightArm : moves::LeftArm);
}

void stand(Figure& f, float wide, float apart, float lead) {
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f, ahead = lead * mirror * apart;
        f.foot[i] = {{f.hips.x * 0.6f + mirror * wide, moves::sizes.sole, f.hips.z * 0.4f + ahead}, {f.hips.x + mirror * 0.3f, 0.7f, f.hips.z + 1.2f}, flatFoot(mirror * 10)};
    }
}

void hang(Figure& f, int i, float forward) {
    float mirror = i ? 1.f : -1.f;
    f.hand[i] = {f.hips + V{mirror * 0.3f, 0.02f, forward}, f.hips + V{mirror * 0.6f, 0.2f, -0.6f}, handOn({0, -1, 0.15f}, {-mirror, 0, 0})};
}

float gapOf(Kind kind, int style) {
    switch (kind) {
    case Kind::Lock: return 0.58f;
    case Kind::Ram: return 0.55f;
    case Kind::Kick: return 0.82f;
    case Kind::Smash: return style < 2 ? 0.44f : 0.82f;
    case Kind::Pull: return 0.5f;
    case Kind::Pry: return 0.6f;
    case Kind::Grind: return 0.66f;
    case Kind::Snip: return 0.74f;
    case Kind::Crack: return 0.58f;
    case Kind::Open: return 0.62f;
    case Kind::Scoop: case Kind::Till: return 0.56f;
    case Kind::Unlatch: case Kind::Tug: return 0.52f;
    case Kind::Drag: return 0.4f;
    case Kind::Climb: return 0.42f;
    case Kind::Sow: case Kind::Harvest: return 0.46f;
    case Kind::Water: return 0.45f;
    case Kind::Bench: return 0.34f;
    default: return 0.48f;
    }
}

Tools toolsOf(Kind kind) {
    if (kind == Kind::Lock) return {true, {Tension, Pick}};
    if (kind == Kind::Pry) return {true, {-1, Bar}};
    if (kind == Kind::Grind) return {true, {-1, Grinder}};
    if (kind == Kind::Snip) return {true, {CutLeft, CutRight}};
    if (kind == Kind::Water) return {true, {-1, Can}};
    return {};
}

struct Hold { V grip, tip; Q tool, hand; float thick; };
static const Hold& holdFor(int kind) {
    static const V crow{-0.74f, 0.2f, 0.64f};
    static const V ahead = use::unit(crow);
    static const Hold bar{{0, 0, -0.16f}, {0, 0, 0.36f}, use::yz(V{0, 1, 0} - ahead * ahead.y, ahead), use::yz(V{0.66f, 0.33f, 0.67f} * 0.87f + ahead * 0.5f, {0.08f, -0.92f, 0.38f}), 0.011f};
    static const Hold grinder{{0, 0, -0.085f}, {0, -0.0515f, 0.2005f}, use::yz({-1, 0, 0}, {0, 0, 1}), handOn({-0.12f, -0.8f, 0.56f}, {-1, 0, 0}), 0.028f};
    static const Hold right{{0.0742f, 0, -0.42f}, {0, 0, 0.055f}, {}, handOn({-0.06f, -0.72f, 0.62f}, {-1, 0, 0}), 0.015f};
    static const Hold left{{-0.0742f, 0, -0.42f}, {0, 0, 0.055f}, {}, handOn({0.06f, -0.72f, 0.62f}, {1, 0, 0}), 0.015f};
    static const Hold can{{0, 0.312f, 0}, {0, 0.262f, 0.372f}, {}, handOn({0.05f, -0.86f, 0.5f}, {-1, 0, 0.05f}), 0.011f};
    return kind == Can ? can : kind == Bar ? bar : kind == Grinder ? grinder : kind == CutRight ? right : left;
}
V palmFor(float thick) { return {0, 0.076f, 0.02f + thick}; }

static V pinchAt(int kind) { return {kind == Pick ? -0.02f : 0.02f, 0.108f, 0.055f}; }

use::Place toolIn(int kind) {
    if (kind >= Bar) {
        const Hold& h = holdFor(kind);
        Q in = use::inverse(h.hand) * h.tool;
        return {palmFor(h.thick) - use::turn(in, h.grip), in};
    }
    Q along = use::yz({0, 0, -1}, {0, 1, 0});
    return {pinchAt(kind), along};
}

V tipOf(int kind) {
    V tip = kind >= Bar ? holdFor(kind).tip : kind == Pick ? V{0, 0.0046f, 0.105f} : V{0.0094f, 0, 0.101f};
    use::Place in = toolIn(kind);
    return in.at + use::turn(in.facing, tip);
}
static V tipAt(int kind, V goal, Q hand) { return goal - use::turn(hand, tipOf(kind)); }

moves::Limb wield(int kind, V tip, Q turned, V bend) {
    const Hold& h = holdFor(kind);
    Q hand = turned * h.hand;
    return {tipAt(kind, tip, hand), bend, hand};
}

static Figure neutral() {
    Figure f;
    f.hips = {0, 1.03f, 0};
    stand(f, 0.1f, 0.05f, 1);
    hang(f, 0), hang(f, 1);
    return f;
}

Figure standing() { return neutral(); }
V standingEye() { return eyeOf(neutral()); }

float arrival(const Job& job, float from) {
    float deep = ramp(1.0f + job.floor, 0, 0.6f), down = ramp(from, 0.6f, 0.95f);
    switch (job.kind) {
    case Kind::Reach: case Kind::Grab: return mix(0.34f, 0.5f, ramp(0.95f - job.reach.shoulder.y + job.reach.floor, 0, 0.5f) * down);
    case Kind::Smash: return 0.3f;
    case Kind::Open: return mix(0.3f, 0.5f, down);
    case Kind::Ram: case Kind::Kick: case Kind::Pull: return 0.45f;
    case Kind::Till: case Kind::Unlatch: case Kind::Tug: case Kind::Drag: case Kind::Climb: case Kind::Lift: case Kind::Fetch: case Kind::Coins: return 0.4f;
    case Kind::Rummage: return 0.45f + 0.25f * deep * down;
    default: return mix(0.45f, 0.7f, down);
    }
}

static float rollOf(V shoulder, V elbow, V wrist, Q hand, float mirror) {
    V fore = use::unit(wrist - elbow), line = use::unit(wrist - shoulder), bend = use::unit(elbow - shoulder - line * use::dot(elbow - shoulder, line), {0, -1, 0});
    V x = use::unit(-bend - fore * use::dot(-bend, fore), {0, 1, 0}) * mirror;
    return use::twistOf(use::inverse(use::fromAxes(x, fore, use::cross(x, fore))) * hand);
}

static Q between(V a, V b) {
    V axis = use::cross(a, b);
    return use::around(use::unit(axis, {1, 0, 0}), std::atan2(use::length(axis), use::dot(a, b)) / use::turnsToRadians);
}

static V sideOf(const moves::Body& b, int i, V line) {
    V way = moves::boneAt(b, i ? moves::RightFore : moves::LeftFore) - moves::boneAt(b, i ? moves::RightArm : moves::LeftArm);
    return use::unit(way - line * use::dot(way, line), {0, 0, -1});
}

float rollAt(const moves::Body& b, int i, Q hand) {
    int at = i ? moves::RightHand : moves::LeftHand;
    return rollOf(moves::boneAt(b, (moves::Bone)(at - 2)), moves::boneAt(b, (moves::Bone)(at - 1)), moves::boneAt(b, (moves::Bone)at), hand, i ? -1.f : 1.f);
}

static void swungElbows(Figure& f, const Figure& from, const Figure& to, float here) {
    moves::Body start = moves::build(from), end = moves::build(to), now = moves::build(f);
    for (int i = 0; i < 2; i++) {
        moves::Bone top = i ? moves::RightArm : moves::LeftArm;
        V shoulder = moves::boneAt(now, top), line = use::unit(f.hand[i].end - shoulder, {0, -1, 0});
        V early = use::unit(from.hand[i].end - moves::boneAt(start, top), {0, -1, 0}), late = use::unit(to.hand[i].end - moves::boneAt(end, top), {0, -1, 0});
        V first = sideOf(start, i, early), carried = use::turn(between(early, late), first), final = sideOf(end, i, late), wide{i ? 0.8f : -0.8f, 0, 0.6f};
        float turn = std::atan2(use::dot(use::cross(carried, final), late), use::dot(carried, final)) / use::turnsToRadians;
        if (std::abs(turn) > 120 && use::dot(use::turn(use::around(late, turn / 2), carried), wide) < 0) turn -= std::copysign(360.f, turn);
        f.hand[i].bend = shoulder + line * 0.15f + use::turn(use::around(line, turn * here) * between(early, line), first) * 0.5f;
    }
    f = moves::loosened(moves::within(f), 70);
    now = moves::build(f);
    for (int i = 0; i < 2; i++) {
        float wanted = mix(rollAt(start, i, from.hand[i].facing), rollAt(end, i, to.hand[i].facing), here);
        f.hand[i].facing = f.hand[i].facing * use::around({0, 1, 0}, wanted - rollAt(now, i, f.hand[i].facing));
    }
}

Figure arriving(const Figure& from, const Job& job, const Figure& to, float time) {
    float here = ramp(time, 0, arrival(job, from.hips.y));
    if (here >= 1 || job.kind == Kind::None) return to;
    Figure f = moves::mixed(from, to, here);
    float lift = std::sin(here * 3.14159f);
    for (int i = 0; i < 2; i++) {
        V way = to.foot[i].end - from.foot[i].end;
        float step = job.kind == Kind::Unlatch || job.kind == Kind::Tug || job.kind == Kind::Drag || job.kind == Kind::Climb || placedIn(job.kind) ? 0.06f * std::sin(use::clamp01(here * 2 - i) * 3.14159f) : 0;
        f.foot[i].end.y += std::max(step, std::min(0.08f, use::length({way.x, 0, way.z}) * 0.3f) * lift);
        f.grasp[i] = to.grasp[i], f.grasped[i] = to.grasped[i];
    }
    if (armIn(job.kind)) return swungElbows(f, from, to, here), f;
    if (!toolsOf(job.kind).shown || job.kind == Kind::Water) return moves::loosened(moves::within(f), 70);
    moves::Body start = moves::build(to), now = moves::build(f);
    use::Place chest{moves::boneAt(start, moves::Spine2), start.turn[moves::Spine2]}, moved{moves::boneAt(now, moves::Spine2), now.turn[moves::Spine2]};
    Q turned = moved.facing * use::inverse(chest.facing), eased = use::mix(turned, Q{}, here);
    V pivot = (to.hand[0].end + to.hand[1].end) * 0.5f, carried = moved.at + use::turn(turned, pivot - chest.at) + V{0, job.kind == Kind::Lock ? -0.12f : -0.26f, job.kind == Kind::Pry ? 0.09f : job.kind == Kind::Grind ? 0.02f : -0.06f} * (1 - here), at = mix(carried, pivot, here);
    for (int turn = 0; turn < 8; turn++) {
        for (int i = 0; i < 2; i++) f.hand[i] = {at + use::turn(eased, to.hand[i].end - pivot), at + use::turn(eased, to.hand[i].bend - pivot), eased * to.hand[i].facing};
        now = moves::build(f);
        V short_;
        for (int i = 0; i < 2; i++) short_ = short_ + moves::boneAt(now, i ? moves::RightHand : moves::LeftHand) - f.hand[i].end;
        at = at + short_ * 0.7f;
    }
    return f;
}

static Q palmed(V along) { return handOn(along, {0, -1.6f * ramp(std::abs(along.z), 0.2f, 0.95f), -1}); }

static Figure rolled(Figure f, int i, const Reach& r, float planned) {
    moves::Body b = moves::build(f);
    float mirror = i ? -1.f : 1.f, twist = rollAt(b, i, f.hand[i].facing);
    Pose end = armAt(r, {1, 0, 0, 0});
    float last = rollOf(end.shoulder, end.elbow, end.wrist, palmed(end.along), mirror);
    twist += 360 * std::round((last - twist) / 360);
    f.hand[i].facing = f.hand[i].facing * use::around({0, 1, 0}, twist * (planned - 1));
    return f;
}

static Figure reaching(const Job& job, const Beat& beat) {
    const Reach& r = job.reach;
    V base = standOf(r);
    Pose p = armAt(r, beat);
    int i = r.side > 0;
    Figure f;
    float aside = ramp(r.shoulder.z, -0.19f, -0.07f);
    V leaning = r.lean * (0.5f * ramp(beat.s, 0.6f, 0.97f));
    f.pelvis = use::euler(V{mix(9, 3, aside), r.side * mix(-14, -52, aside), 0} + leaning), f.back = V{mix(10, 4, aside), r.side * mix(-8, -16, aside), r.side * -3.f} + leaning;
    shoulderTo(f, r.side, p.shoulder - base);
    f.hand[i] = {p.wrist - base, p.elbow - base, palmed(p.along)};
    if (r.braced) f.hand[1 - i] = {r.brace - base, r.brace - base + V{-r.side * 0.25f, -0.4f, -0.15f}, handOn({r.side * 0.25f, 0.95f, 0.05f}, {0, 0, 1})};
    else {
        V down = moves::boneAt(moves::build(f), i ? moves::LeftArm : moves::RightArm) + V{r.side * -0.1f, -0.46f, 0.02f};
        f.hand[1 - i] = {down, down + V{r.side * -0.4f, 0.25f, -0.5f}, handOn({0, -1, 0.15f}, {(float)r.side, 0, 0})};
    }
    stand(f, 0.13f, 0.11f, -(float)r.side);
    float toes = std::max(0.f, f.hips.y - 0.87f);
    for (int k = 0; k < 2; k++) f.foot[k].end.z += f.hips.z * 0.4f, f.foot[k].end.y += toes, f.foot[k].facing = flatFoot(k ? 10 : -10, toes * 220);
    for (auto& foot : f.foot) foot.bend = f.hips + V{r.side * -mix(0.6f, 1.2f, aside), -0.2f, mix(0.7f, 0.1f, aside)};
    f.look = {std::clamp((p.shoulder.y + 0.2f - r.grip.y) * 40, -10.f, 30.f), std::clamp((r.grip.x - p.shoulder.x) * 40, -30.f, 30.f) + r.side * 44 * aside, r.side * (6 + 10 * use::pulse(beat.s, 0, 0.3f, 0.75f))};
    f.curl = mix(26, 48, beat.s) + beat.turned * 14;
    return rolled(moves::loosened(f, foldOf(r, p)), i, r, 1 - ramp(use::length(p.wrist - r.grip + p.along * Arm{}.hand), 0.03f, 0.2f));
}

static bool outside(const Hole& hole, const moves::Body& b, V base, int other) {
    auto deep = [&](int i) { return moves::boneAt(b, (moves::Bone)i).z + base.z - hole.front; };
    for (int i : {moves::Hips, moves::Spine, moves::Spine1, moves::Spine2, moves::Neck, moves::Head}) if (deep(i) > -0.11f) return false;
    for (int i : {moves::LeftShin, moves::RightShin, moves::LeftFoot, moves::RightFoot}) if (deep(i) > -0.06f) return false;
    return b.missing < 0.0005f && deep(other - 1) < -0.04f && deep(other) < -0.025f;
}

constexpr int chestSpots = 9;
static V chestAt(const moves::Body& b, int i) { return moves::boneAt(b, moves::Spine2) + use::turn(b.turn[moves::Spine2], {(i % 3 - 1) * 0.07f, 0.04f - (i / 3) * 0.12f, 0.122f}); }

static float chestAngle(const V* chest, V eye, V ahead) {
    float most = -1;
    for (int i = 0; i < chestSpots; i++) most = std::max(most, use::dot(use::unit(chest[i] - eye), ahead));
    return std::acos(std::clamp(most, -1.f, 1.f)) / use::turnsToRadians;
}

float chestAway(const moves::Body& body, V eye, V ahead) {
    V chest[chestSpots];
    for (int i = 0; i < chestSpots; i++) chest[i] = chestAt(body, i);
    return chestAngle(chest, eye, ahead);
}

static float unclear(const Sight& s) {
    return std::max(0.f, 19 - s.middle) * 5 + std::max(0.f, 0.24f - s.close) * 200 + std::max(0.f, s.bend - 95) * 0.5f + std::max(0.f, s.low + 5) * 0.5f;
}

static float turned(Q a, Q b) { return 2 * std::acos(std::min(1.f, std::abs(use::dot(a, b)))) / use::turnsToRadians; }

static float roughness(const Hole& hole, const Job& job) {
    V base = standOf(job.reach);
    int first = job.reach.side > 0 ? moves::RightArm : moves::LeftArm, other = job.reach.side > 0 ? moves::LeftHand : moves::RightHand;
    float near_ = 9, middle = 90, spin = 0;
    bool out = false;
    moves::Body last;
    for (int i = 0; i <= 110; i++) {
        float u = i * 0.005f;
        Figure f = figureOf(job, u, u * 2.8f, beatAt(u));
        moves::Body b = moves::build(f);
        V eye = eyeOf(f) + base, at[3];
        for (int k = 0; k < 3; k++) at[k] = moves::boneAt(b, (moves::Bone)(first + k)) + base;
        Sight s = sightOf(eye, use::unit(job.reach.focus - eye), at[0], at[1], at[2], at[2]);
        near_ = std::min(near_, s.close), middle = std::min(middle, s.middle), out |= !outside(hole, b, base, other);
        for (int k = 0; i && k < 2; k++) spin = std::max(spin, turned(b.turn[first + k], last.turn[first + k]));
        last = b;
    }
    return std::max(0.f, 0.135f - near_) * 3000 + std::max(0.f, 15.5f - middle) * 10 + std::max(0.f, spin - 28) * 6 + (out ? 200 : 0);
}

float settle(const Hole& hole, Reach& r) {
    Job job;
    job.kind = Kind::Reach, job.reach = r, job.floor = r.floor;
    V base = standOf(r);
    int first = r.side > 0 ? moves::RightArm : moves::LeftArm, other = r.side > 0 ? moves::LeftHand : moves::RightHand;
    struct Choice { float cost; V lean, focus; };
    std::vector<Choice> ways;
    struct Seen { V eye, joint[3], thing, tip, chest[chestSpots]; };
    for (float pitch : {0.f, -12.f, 12.f, 24.f, 36.f, 50.f})
        for (float yaw : {0.f, -20.f, 20.f, 40.f, -40.f, 60.f, -60.f})
            for (float roll : {0.f, -12.f, 12.f, -24.f, 24.f, -36.f, 36.f}) {
                job.reach.lean = {pitch, yaw, roll};
                Seen seen[4];
                bool fits = true;
                float worth = (std::abs(pitch) + std::abs(yaw) + std::abs(roll)) * 0.03f;
                for (int k = 0; k < 4 && fits; k++) {
                    Figure f = reaching(job, {1 - 0.25f * k, 0, 0, 0});
                    moves::Body b = moves::build(f);
                    fits = f.hips.y < 1.03f && outside(hole, b, base, other);
                    seen[k].eye = eyeOf(f) + base;
                    for (int i = 0; i < 3; i++) seen[k].joint[i] = moves::boneAt(b, (moves::Bone)(first + i)) + base;
                    seen[k].thing = seen[k].joint[2] + use::turn(b.turn[first + 2], {0, 0.07f, 0}), seen[k].tip = seen[k].joint[2] + use::turn(b.turn[first + 2], {0, 0.13f, 0});
                    for (int i = 0; i < chestSpots; i++) seen[k].chest[i] = chestAt(b, i) + base;
                    worth += std::max(0.f, f.hips.y - 0.93f) * 120;
                    if (!k) worth += 70 * (1 - seenThrough(hole, seen[0].eye, seen[0].joint[2], seen[0].tip));
                }
                if (!fits) continue;
                Choice way{1e9f, job.reach.lean, {}};
                V ahead = use::unit(seen[0].thing - seen[0].eye), right = use::unit(use::cross({0, 1, 0}, ahead), {1, 0, 0}), up = use::cross(ahead, right);
                float far_ = use::length(seen[0].thing - seen[0].eye);
                for (float rise : {0.f, 0.12f, 0.24f, 0.36f})
                    for (float aside : {0.f, -0.25f, 0.25f}) {
                        V focus = seen[0].thing + (up * rise + right * aside) * far_;
                        float cost = worth + rise * 20 + std::abs(aside) * 12 + std::max(0.f, far_ - 0.4f) * 50;
                        for (int k = 0; k < 4; k++) {
                            V gaze = use::unit(focus - seen[k].eye);
                            float chest = std::max(0.f, 27 - chestAngle(seen[k].chest, seen[k].eye, gaze)) * 3;
                            cost += (unclear(sightOf(seen[k].eye, gaze, seen[k].joint[0], seen[k].joint[1], seen[k].joint[2], seen[k].thing)) + chest) * (k ? 0.4f : 1.f);
                        }
                        if (cost < way.cost) way.cost = cost, way.focus = focus;
                    }
                ways.push_back(way);
            }
    std::sort(ways.begin(), ways.end(), [](auto& a, auto& b) { return a.cost < b.cost; });
    if (ways.empty()) return r.focus = r.grip, 1e6f;
    float least = 1e9f;
    for (size_t i = 0; i < ways.size() && i < 90 && ways[i].cost < least; i += 1 + i / 5) {
        job.reach.lean = ways[i].lean, job.reach.focus = ways[i].focus;
        if (float cost = ways[i].cost + roughness(hole, job); cost < least) least = cost, r.lean = ways[i].lean, r.focus = ways[i].focus;
    }
    return least;
}

float jitter(float t, float seed) { return std::sin(t * 7.3f + seed) * 0.5f + std::sin(t * 12.7f + seed * 2.3f) * 0.3f + std::sin(t * 21.1f + seed * 1.7f) * 0.2f; }

static Figure picking(const Job& job, float share, float time) {
    float high = std::clamp(-job.floor, 0.7f, 1.35f), work = during(share, 0.05f, 0.14f, 0.86f, 0.92f), last = ramp(share, 0.9f, 0.98f);
    float busy = work * (0.35f + 0.65f * ramp(std::sin(time * 2.1f), -0.3f, 0.5f));
    V lock{0, high, gapOf(Kind::Lock)};
    Figure f;
    f.pelvis = use::euler({2, 6, 0}), f.back = {9, -4 + jitter(time * 0.3f, 4) * 2, 0}, f.look = {14, 0, 4 + jitter(time * 0.4f, 1) * 3};
    f.hips = {-0.04f, std::clamp(high - 0.42f, 0.42f, 0.86f) + jitter(time * 0.25f, 2) * 0.006f, -0.1f};
    f.foot[0] = {{-0.15f, moves::sizes.sole, 0.2f}, {-0.3f, 0.75f, 1.2f}, flatFoot(-8)};
    float back = ramp(0.86f - f.hips.y, 0, 0.3f);
    f.foot[1] = {{0.13f, moves::sizes.sole + 0.05f * back, mix(-0.12f, -0.34f, back)}, {0.25f, 0.25f, 1.1f}, flatFoot(10, 42 * back)};
    V pick = lock + V{jitter(time, 0) * 0.0015f, 0.003f + jitter(time, 3) * 0.002f, 0.006f + std::sin(time * 4.7f) * 0.008f} * busy;
    V hold = lock + V{0, -0.007f, 0.004f};
    float roll = jitter(time * 0.8f, 5) * 8 * busy + last * 55, bend = jitter(time * 0.4f, 8) * 4 * work + last * 38;
    Q right = use::around({0, 0, 1}, -roll) * handOn({-0.2f, -0.08f - jitter(time * 0.9f, 7) * 0.05f * busy, 1}, {-0.75f, -0.6f, 0}), left = use::around({0, 0, 1}, bend) * handOn({0.25f, 0.42f, 0.88f}, {0.7f, -0.5f, 0.1f});
    f.hand[1] = {tipAt(Pick, pick, right), {0.5f, high - 0.42f, 0.0f}, right};
    f.hand[0] = {tipAt(Tension, hold, left), {-0.5f, high - 0.42f, 0.0f}, left};
    f.curl = 42, f.grasp[0] = PinchLeft, f.grasp[1] = PinchRight;
    return f;
}

Figure rolledTo(Figure f, const float (&roll)[2], const float (&bend)[2]) {
    moves::Body b = moves::build(f);
    for (int i = 0; i < 2; i++) {
        int at = i ? moves::RightHand : moves::LeftHand;
        V fore = use::unit(moves::boneAt(b, (moves::Bone)at) - moves::boneAt(b, (moves::Bone)(at - 1)));
        f.hand[i].facing = use::yz(fore, {0, 0, 1});
        f.hand[i].facing = f.hand[i].facing * use::around({0, 1, 0}, roll[i] - rollAt(b, i, f.hand[i].facing)) * use::around({1, 0, 0}, bend[i]);
    }
    return f;
}

Figure natural(Figure f, float most, V elbows) {
    moves::Body b = moves::build(f);
    Q chest = b.turn[moves::Spine2];
    for (int i = 0; i < 2; i++) {
        V shoulder = moves::boneAt(b, i ? moves::RightArm : moves::LeftArm), way = f.hand[i].end - shoulder;
        float far_ = use::length(way), close = 0.3f - far_, push = (close + std::sqrt(close * close + 0.0009f)) / 2;
        f.hand[i].end = f.hand[i].end + use::unit(way + use::turn(chest, {0, -0.1f, 0.2f})) * push;
        f.hand[i].bend = shoulder + use::turn(chest, {i ? elbows.x : -elbows.x, elbows.y, elbows.z});
    }
    int kept[2] = {f.grasp[0], f.grasp[1]};
    f.grasp[0] = f.grasp[1] = 0, f = moves::loosened(moves::within(f), most);
    b = moves::build(f);
    for (int i = 0; i < 2; i++) {
        float roll = rollAt(b, i, f.hand[i].facing);
        f.hand[i].facing = f.hand[i].facing * use::around({0, 1, 0}, std::clamp(roll, -80.f, 80.f) - roll);
    }
    f.grasp[0] = kept[0], f.grasp[1] = kept[1];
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
    if (job.own) best.back = job.press;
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
    f.hips = {-0.03f - up * 0.05f, 0.965f - up * 0.035f + std::sin(time * 3) * 0.004f, -0.04f - s.back * 0.05f + s.hit * 0.1f};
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
    float rock = std::sin(time * 4.4f) * work * (0.5f + 0.5f * ramp(jitter(time * 0.3f, 2), -0.4f, 0.4f)) + last * 1.5f;
    if (job.own) work = ramp(share, 0, 0.06f), last = ramp(share, 0.7f, 0.97f), rock = mix((0.4f - job.press) * 1.5f * work, -1.9f, last);
    float push = job.own ? rock * 0.8f : std::max(0.f, rock);
    V tip{0, high, gapOf(Kind::Pry) + 0.008f * work};
    Figure f;
    f.pelvis = use::euler({7 + push * 4, 16 - push * 7, 0}), f.back = {9 + push * 7, 6 - push * 9, 2 - push * 3}, f.look = {13, -12, 5};
    f.hips = {0.06f - push * 0.02f, 0.94f - push * 0.03f, -0.06f + push * 0.035f};
    stand(f, 0.17f, 0.17f, -1);
    Q turned = use::around({0.1f, 1, 0}, -rock * 7);
    f.hand[1] = wield(Bar, tip, turned, {0.75f, high - 0.35f, -0.3f});
    V lower = f.hand[1].end + use::turn(turned * holdFor(Bar).tool, {0, 0, 0.21f});
    f.hand[0] = {lower, {-0.45f, high - 0.45f, -0.25f}, f.hand[1].facing};
    f.curl = 62, f.grasp[0] = CrowLeft, f.grasp[1] = CrowRight;
    return f;
}

struct Find { int n = 0, many = 1; float out = 0, feel = 0, grip = 0, back = 0, idle = 0; };
static Find findAt(const Job& job, float share) {
    Find f;
    f.many = std::clamp((int)std::lround(job.seconds / 1.4f), 1, 8);
    float at = share * f.many;
    f.n = std::clamp((int)at, 0, f.many - 1);
    float u = at - f.n, last = f.n == f.many - 1 ? 1.f : 0.f;
    f.out = ramp(u, 0.02f, mix(0.36f, 0.5f, last)), f.feel = during(u, 0.3f, 0.42f, 0.5f, mix(0.58f, 0.8f, last));
    f.grip = ramp(u, mix(0.46f, 0.66f, last), mix(0.6f, 0.86f, last)), f.back = (1 - last) * ramp(u, 0.6f, 1);
    f.idle = ramp(u, 0, 0.35f) * (1 - (1 - last) * ramp(u, 0.65f, 1));
    return f;
}

V pocketAt(const Figure& f, int i) { return f.hips + V{i ? 0.2f : -0.2f, 0.1f, 0.14f}; }

static Figure stooping(float high, float time) {
    float tall = ramp(high, 0.35f, 1.0f), low = 1 - tall;
    Figure f;
    f.pelvis = use::euler({mix(26, 9, tall), 0, 0}), f.back = {mix(24, 11, tall) + jitter(time * 0.3f, 2) * 1.5f, 0, 0}, f.look = {mix(10, 16, tall) + jitter(time * 0.4f, 6) * 2, jitter(time * 0.35f, 1) * 5, 0};
    f.hips = {0.01f * std::sin(time * 1.1f), mix(0.5f, 0.985f, tall) + std::sin(time * 2.4f) * 0.004f, mix(-0.2f, -0.1f, tall)};
    f.foot[0] = {{mix(-0.19f, -0.12f, tall), moves::sizes.sole, mix(0.08f, 0.06f, tall)}, {-0.55f, 0.7f, 1.2f}, flatFoot(-14)};
    f.foot[1] = {{mix(0.17f, 0.12f, tall), moves::sizes.sole + 0.07f * low, mix(-0.2f, -0.08f, tall)}, {0.5f, 0.5f, 1.2f}, flatFoot(12, 46 * low)};
    return f;
}

static Figure rummaging(const Job& job, float share, float time) {
    float high = std::clamp(-job.floor, 0.3f, 1.5f), tall = ramp(high, 0.35f, 1.0f);
    Find d = findAt(job, share);
    Figure f = stooping(high, time);
    V thing{0, high + 0.05f, gapOf(Kind::Rummage)};
    int first = job.style == 2 && d.n % 2 ? 0 : 1;
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f, busy = i == first ? 1.f : 0.f;
        Q take = handOn({mirror * -0.22f, mix(-0.55f, -0.12f, tall), 0.9f}, {mirror * -0.35f, -0.85f, mix(-0.5f, -0.25f, tall)}), put = handOn({mirror * -0.35f, -0.85f, 0.3f}, {-mirror, 0.1f, -0.2f});
        V feel = V{jitter(time * 0.5f, 3) * 0.05f, std::abs(jitter(time * 0.7f, 5)) * 0.03f, jitter(time * 0.6f, 8) * 0.03f} * d.feel;
        V goal = thing + V{mirror * 0.025f, 0, -0.005f} + feel - use::turn(take, {0, 0.1f, 0.035f}), pocket = pocketAt(f, i);
        float there = d.out * (1 - d.back) * busy, arc = std::sin(there * 3.14159f);
        if (i == first) f.hand[i] = {mix(pocket, goal, there) + V{mirror * 0.05f, 0.05f, 0.02f} * arc, {mirror * 0.65f, high - 0.15f, -0.35f}, use::mix(put, take, there)};
        else if (job.style == 2) f.hand[i] = {pocket + V{mirror * 0.05f, 0.05f * d.feel, 0.06f} * d.idle, {mirror * 0.65f, f.hips.y, -0.5f}, put};
        else if (job.style == 1) {
            Q lean = handOn({0.2f, -0.15f, 0.95f}, {0.05f, -0.98f, -0.15f});
            f.hand[i] = {V{-0.24f, high + 0.02f, gapOf(Kind::Rummage) - 0.05f} - use::turn(lean, {0, 0.08f, 0.022f}), {-0.65f, high - 0.1f, -0.3f}, lean};
        } else {
            Q aside = handOn({0.3f, -0.2f, 0.92f}, {0.35f, -0.92f, -0.15f});
            f.hand[i] = {V{-0.17f, high + 0.015f, gapOf(Kind::Rummage) - 0.03f} + V{jitter(time * 0.4f, 11), 0, jitter(time * 0.45f, 12)} * 0.02f - use::turn(aside, {0, 0.09f, 0.024f}), {-0.65f, high - 0.15f, -0.35f}, aside};
        }
        f.grasp[i] = i == first ? OnCash : 0, f.grasped[i] = i == first ? d.grip * (1 - ramp(d.back, 0.85f, 1)) : 1;
    }
    f.pelvis = use::euler({0, (first ? -7.f : 7.f) * d.out * (1 - d.back), 0}) * f.pelvis;
    f.curl = 26;
    return f;
}

static Figure kneeling(const Job& job, float share, float time) {
    Figure f = picking(job, share, time);
    float high = std::clamp(-job.floor, 0.7f, 1.35f), down = ramp(1.2f - high, 0, 0.15f);
    if (down <= 0) return f;
    f.hips.y = mix(f.hips.y, 0.5f + std::max(0.f, high - 1) * 0.5f, down), f.hips.z = mix(f.hips.z, -0.085f, down);
    f.pelvis = use::euler({mix(2, 0, down), 4, 0}), f.back = f.back * mix(1, 0.35f, down), f.look = {mix(12, 2, down), 0, f.look.z};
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
    f.hips = {0.02f * std::sin(time * 1.3f), 0.95f - up * 0.03f + std::sin(time * 3) * 0.004f, -0.06f - s.back * 0.04f + s.hit * 0.08f};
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
    f.hips.y += 0.02f * set, f.hips.z -= 0.064f * set + 0.03f * std::sin(set * 3.14159f), f.pelvis = use::euler({mix(14, 21, set) - s.hit * 13, 5, 0});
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
    f.hand[0] = {f.hand[1].end + use::turn(f.hand[1].facing, {0, -0.02f, 0}) + V{-0.06f, -0.03f, -0.07f}, {-0.5f, f.hand[1].end.y - 0.3f, 0.25f}, handOn({0.55f, -0.1f, 0.8f}, {0.5f, -0.8f, 0})};
    f.pelvis = use::euler({12, 22, 0}), f.back = {f.back.x + 8, 20, 0}, f.look.y = -34, f.hips.z -= 0.1f;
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

static Figure elbowing(const Job& job, float share, float time) {
    Swing s = swingAt(job, share, 0.45f, 0.14f, 0.34f);
    float high = std::clamp(-job.floor, 1.f, 1.45f), guard = ramp(share, 0.02f, 0.3f);
    Figure f;
    f.pelvis = use::euler({6, -46 - s.hit * 16 + s.back * 20, 0}), f.back = {6 + s.hit * 6, -14 - s.hit * 16 + s.back * 20, 0}, f.look = {4 + guard * 10, 30 - guard * 50, 0};
    f.hips = {-0.04f, 0.965f - s.back * 0.02f, -0.06f - s.back * 0.05f + s.hit * 0.07f};
    stand(f, 0.15f, 0.13f, 1);
    moves::Body b = moves::build(f);
    V shoulder = moves::boneAt(b, moves::RightArm), elbow = mix(shoulder + V{0.06f, -0.17f, 0.12f}, V{0.06f, high, gapOf(Kind::Smash) - 0.04f}, s.hit);
    f.hand[1] = {mix(shoulder + V{-0.14f, -0.12f, 0.24f}, shoulder + V{-0.24f, -0.02f, 0.08f}, s.hit), elbow + (elbow - shoulder) * 2, handOn({-0.95f, 0.15f, 0.1f}, {0, -1, 0})};
    V face = moves::boneAt(b, moves::Head);
    f.hand[0] = {mix(f.hips + V{-0.3f, 0.05f, 0.1f}, face + V{-0.16f, -0.3f, 0.2f}, guard), f.hips + V{-0.6f, 0.2f, 0.2f}, handOn({0.75f, 0.45f, 0.3f}, {0.2f, 0.2f, -1})};
    f.curl = 72 + std::sin(time * 3) * 2;
    return f;
}

void kneel(Figure& f, float low, float back) {
    f.hips = {-0.03f, low, back};
    f.foot[0] = {{-0.17f, moves::sizes.sole, back + 0.36f}, {-0.34f, 0.72f, 1.2f}, flatFoot(-10)};
    f.foot[1] = {{0.14f, 0.13f, back - 0.36f}, {0.24f, -0.5f, 0.6f}, flatFoot(6, 62)};
}

void squat(Figure& f, float low, float back) {
    f.hips = {0, low, back};
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f;
        f.foot[i] = {{mirror * 0.23f, moves::sizes.sole, back + (i ? 0.08f : 0.25f)}, {mirror * 0.62f, 0.7f, 1.1f}, flatFoot(mirror * 24)};
    }
}

static void astride(Figure& f, float much) {
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f;
        f.foot[i].end.x += mirror * 0.11f * much, f.foot[i].bend.x += mirror * 0.75f * much;
        f.foot[i].facing = use::around({0, 1, 0}, mirror * 16 * much) * f.foot[i].facing;
    }
}

static float lowFor(const Job& job) { return std::clamp(-job.floor, 0.3f, 1.15f); }

float cutting(const Job& job, float share) {
    if (job.own) return ramp(job.press, 0.3f, 1);
    float t = share * job.seconds;
    return ramp(t, 0.5f, 0.72f) * (1 - ramp(t, job.seconds - 0.42f, job.seconds - 0.24f));
}

V cutAt(const Job& job, float share, float time) {
    if (job.own) return {job.handX, lowFor(job) + job.handY, gapOf(Kind::Grind) - 0.03f * (1 - job.press) + 0.012f * job.press - 0.05f * job.kick};
    float on = cutting(job, share), stroke = std::sin(time * 1.9f - 1.2f), much = std::min(1.f, job.seconds / 6);
    return {0.006f * jitter(time * 0.5f, 3) * on, lowFor(job) + stroke * (0.05f + 0.05f * much) * on, gapOf(Kind::Grind) - 0.075f * (1 - on) + 0.012f * on};
}

Figure reachedIn(Figure f, float deepest, float sink) {
    const float most = (moves::sizes.upper + moves::sizes.fore) * 0.975f;
    for (int i = 0; i < 12; i++) {
        moves::Body b = moves::build(f);
        V need;
        for (int side = 0; side < 2; side++) {
            V line = f.hand[side].end - moves::boneAt(b, side ? moves::RightArm : moves::LeftArm);
            float over = use::length(line) - most, much = (over + std::sqrt(over * over + 0.0001f)) / 2;
            need = need + use::unit(line) * much;
        }
        f.hips = f.hips + V{need.x * 0.35f, need.y * sink, std::min(need.z * 0.4f, deepest)};
        f.hips.y = std::max(f.hips.y, 0.3f);
        f.back.x += 9 * (1 - std::exp(-use::length(need) * 5));
    }
    return f;
}

static Figure grinding(const Job& job, float share, float time) {
    float on = cutting(job, share), high = lowFor(job), t = job.own ? time : share * job.seconds, away = job.own ? 0 : ramp(t, job.seconds - 0.24f, job.seconds), tall = ramp(high, 0.55f, 1.1f);
    V tip = cutAt(job, share, time), buzz = V{std::sin(time * 61) * 0.0009f * on, std::sin(time * 53 + 1) * 0.0011f * on, 0} * (job.own ? job.spin : 1.f);
    tip = tip + buzz + V{0.02f, 0.01f, -0.03f} * away;
    Figure f;
    int way = job.style;
    if (way == 1) squat(f, mix(0.45f, 0.72f, tall), mix(-0.14f, -0.17f, tall));
    else kneel(f, mix(0.5f, 0.56f, tall), mix(-0.06f, -0.1f, tall));
    astride(f, 0.7f * (1 - tall));
    if (job.own) f.hips.x += job.handX * 0.6f - job.tilt * 0.0012f;
    f.hips = f.hips + V{jitter(time * 0.3f, 6) * 0.008f, jitter(time * 0.27f, 2) * 0.006f + (tip.y - high) * 0.12f, 0.012f * on};
    f.pelvis = use::euler({way == 1 ? 20.f : 8.f, way == 2 ? 12.f : 4.f, 0});
    f.back = {mix(way == 1 ? 26.f : 24.f, 6, tall) + 3 * on + jitter(time * 0.33f, 5) * 1.5f, way == 2 ? 6.f : 0.f, way == 2 ? -5.f : 2.f};
    f.look = {mix(18, 6, tall), (way == 2 ? -26.f : way == 1 ? 9.f : -11.f) * on, (way == 2 ? 9.f : -6.f) * on};
    float dip = mix(way == 1 ? 6.f : 11.f, -24, tall) - (tip.y - high) * 90;
    Q turned = use::around({0, 0, 1}, job.own ? -job.tilt : 0) * use::euler({dip, way == 2 ? -6.f : way == 1 ? 3.f : 0.f, way == 1 && !job.own ? 5.f : 0.f});
    f.hand[1] = wield(Grinder, tip, turned, {0.85f, mix(high + 0.2f, high - 0.45f, tall), -0.5f});
    Q tool = turned * holdFor(Grinder).tool, left = turned * handOn({0.5f, -0.06f, 0.86f}, {0.86f, 0.1f, -0.5f});
    V origin = tip - use::turn(tool, holdFor(Grinder).tip), bar = origin + use::turn(tool, {0.098f, 0.002f, 0.128f});
    f.hand[0] = {bar - use::turn(left, palmFor(0.015f)), {-0.66f, high - 0.1f, -0.1f}, left};
    f.curl = 70, f.grasp[0] = GrinderLeft, f.grasp[1] = GrinderRight;
    return f;
}

static Figure snipping(const Job& job, float share, float time) {
    float high = lowFor(job), t = share * job.seconds, away = ramp(t, job.seconds - 0.3f, job.seconds), done = ramp(t, job.seconds - 0.62f, job.seconds - 0.5f), tall = ramp(high, 0.55f, 1.1f);
    float strain = ramp(t, 0.6f, 1.1f) * (1 - done), pull = strain * (0.55f + 0.45f * std::sin(time * 2.3f)) + jitter(time * 2, 4) * 0.05f * strain;
    float apart = mix(mix(14, 8.5f, strain) - pull * 3.2f, 0.5f, done);
    if (job.own) strain = job.press * (1 - done), pull = strain + jitter(time * 2, 4) * 0.04f * strain, apart = mix(mix(mix(23, 19, share), mix(9, 4, share), job.press), 0.5f, done);
    V pivot = V{0, high, gapOf(Kind::Snip) - 0.05f} + V{0.01f, 0.01f, -0.035f} * away + V{jitter(time, 1) * 0.003f, jitter(time, 2) * 0.003f, 0} * strain;
    Figure f;
    bool low = job.style == 1 && high < 0.62f;
    if (low) kneel(f, mix(0.52f, 0.56f, tall), -0.1f);
    else squat(f, mix(0.55f, 0.95f, tall), -0.12f);
    astride(f, 1 - tall);
    f.hips.z -= 0.015f * pull + 0.1f * tall + 0.13f * ramp(high, 0.35f, 0.55f) * (1 - 0.9f * tall);
    f.pelvis = use::euler({low ? 8.f : mix(18, 12, tall), 0, 0}), f.back = {mix(18, 8, tall) + pull * 3, 0, jitter(time * 0.4f, 2) * 2}, f.look = {mix(18, 8, tall), 0, pull * 4};
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f;
        Q turned = use::euler({mix(16, 2, tall), 0, 0}) * use::around({0, 1, 0}, -mirror * apart);
        int kind = i ? CutRight : CutLeft;
        f.hand[i] = wield(kind, pivot + use::turn(turned, holdFor(kind).tip), turned, {mirror * 0.95f, mix(high + 0.2f, high - 0.45f, tall), -0.4f});
    }
    f.curl = 66, f.grasp[0] = CutterLeft, f.grasp[1] = CutterRight;
    return f;
}

static Figure cracking(const Job& job, float time) {
    float high = lowFor(job), down = ramp(0.75f - high, 0, 0.35f);
    bool ear = job.style != 2;
    Figure f;
    kneel(f, mix(0.56f, 0.48f, down), -0.05f);
    f.hips.x = job.style == 1 ? -0.11f : -0.05f;
    f.pelvis = use::euler({mix(8, 20, down), ear ? 10.f : 2.f, 0}), f.back = {mix(14, 30, down) + jitter(time * 0.22f, 1), ear ? 12.f : 0.f, ear ? 7.f : 0.f};
    f.look = ear ? V{4, 52, 16 + jitter(time * 0.25f, 3) * 3} : V{16 + jitter(time * 0.3f, 2) * 3, 0, 6 + jitter(time * 0.2f, 1) * 4};
    float spin = std::sin(time * 1.15f) * 30 + jitter(time * 0.7f, 6) * 9;
    Q right = use::around({0, 0, 1}, spin) * handOn({-0.22f, 0.12f, 0.96f}, {-0.3f, -0.95f, 0.05f});
    V dial{0, high, gapOf(Kind::Crack) - 0.03f};
    f.hand[1] = {dial - use::turn(right, {0, 0.135f, 0.03f}), {0.6f, high - 0.15f, -0.25f}, right};
    Q left = handOn({0.35f, 0.93f, 0.08f}, {0, 0, 1}), rested = handOn({0.15f, -0.25f, 1}, {0, -1, -0.25f});
    V knee = moves::boneAt(moves::build(f), moves::LeftShin);
    f.hand[0] = {mix(V{-0.2f, high + 0.05f, gapOf(Kind::Crack) - 0.03f}, knee + V{0.01f, 0.1f, -0.1f}, down), {-0.7f, high - 0.1f, -0.25f}, use::mix(left, rested, down)};
    f.curl = 38, f.grasp[1] = OnDial;
    return f;
}

Swung swungAt(float t) { return {ramp(t, 0.3f, 0.62f), ramp(t, 0.66f, openTime - 0.1f)}; }

static Figure swinging(const Job& job, float share, float time) {
    float high = lowFor(job), t = share * job.seconds, reach = ramp(t, 0, 0.28f), down = ramp(0.75f - high, 0, 0.35f), wide = std::max(0.2f, job.reach.deep);
    Swung s = swungAt(t);
    float let = ramp(s.door, 0.3f, 0.52f), angle = doorWide * s.door * use::turnsToRadians;
    Figure f;
    kneel(f, mix(0.58f, 0.5f, down), -0.08f);
    f.hips = f.hips + V{-0.05f, 0, -0.04f} * s.door;
    f.pelvis = use::euler({mix(6, 14, down), 8 * s.door, 0}), f.back = {mix(12, 24, down) - 8 * s.door, mix(0, 10, s.door), 0};
    float idle = ramp(s.door, 0.6f, 1);
    f.look = {14 + jitter(time * 0.5f, 2) * 3 * idle, -6 * s.door - 5 * idle * std::sin(time * 2.1f), 0}, f.hips.y += std::sin(time * 2.6f) * 0.005f;
    float gap = gapOf(Kind::Open);
    V hinge{wide, high, gap}, grip = hinge + V{-wide * std::cos(angle) - 0.05f * std::sin(angle), 0, -wide * std::sin(angle) - 0.05f * std::cos(angle)}, rest{0.27f + 0.012f * std::sin(time * 1.9f), high + 0.02f + 0.01f * std::sin(time * 2.3f), 0.22f};
    Q right = use::around({0, 0, 1}, -58 * s.handle * (1 - let)) * use::around({0, 1, 0}, std::min(40.f, doorWide * s.door)) * handOn({-0.2f, 0.25f, 0.95f}, {-0.35f, -0.93f, 0.1f});
    f.hand[1] = {mix(mix(rest, grip - use::turn(right, {0, 0.1f, 0.03f}), reach), rest, let), {0.65f, high - 0.1f, -0.3f}, right};
    f.hand[0] = {moves::boneAt(moves::build(f), moves::LeftShin) + V{0.01f, 0.1f, -0.1f}, {-0.7f, f.hips.y + 0.3f, -0.25f}, handOn({0.15f, -0.25f, 1}, {0, -1, -0.25f})};
    f.curl = 46, f.grasp[1] = OnHandle, f.grasped[1] = reach * (1 - let);
    return f;
}

const Shelf shelf[shelfCount] = {{Cash, {0.13f, 0.507f, 0.035f}, 4}, {Case, {-0.02f, 0.507f, 0.03f}, -3}, {Watch, {-0.15f, 0.507f, 0.045f}, 8}, {Cash, {0.13f, 0.358f, 0.1f}, -5}, {Gold, {-0.01f, 0.358f, 0.09f}, 2}, {Cash, {-0.14f, 0.358f, 0.1f}, 3}};
static const float highOf[PrizeCount] = {0.052f, 0.036f, 0.046f, 0.05f};
V bagAt(const Job&) { return {-0.45f, 0, 0.24f}; }

struct Dip { int n; float out, grip, back, drop; };
static Dip dipAt(float t) {
    t -= scoopLead;
    int n = std::clamp(int(std::floor(t / scoopEach)), 0, shelfCount - 1);
    float u = (t - n * scoopEach) / scoopEach;
    return {n, ramp(u, 0, 0.34f), ramp(u, 0.3f, 0.42f), ramp(u, 0.42f, 0.84f), ramp(u, 0.84f, 0.94f)};
}
static use::Place restOf(const Job& job, int n) {
    const Shelf& s = shelf[n];
    return {{-s.at.x, -job.floor - shelfHigh + s.at.y, gapOf(Kind::Scoop) + shelfFront - s.at.z}, use::around({0, 1, 0}, s.turn)};
}
static use::Place takeOf(const Job& job, int n) {
    use::Place at = restOf(job, n);
    Q hand = at.facing * handOn({-0.1f - at.at.x * 0.5f, -0.3f, 0.95f}, {-0.25f, -0.93f, -0.2f});
    V middle = at.at + V{0, highOf[shelf[n].kind] * 0.55f, 0};
    return {middle - use::turn(hand, {0, 0.088f, 0.02f + highOf[shelf[n].kind] * 0.42f}), hand};
}
static use::Place dropOf(const Job& job, int n) {
    V bag = bagAt(job);
    return {bag + V{0.08f + 0.02f * (n % 3), 0.43f, -0.05f + 0.03f * (n % 2)}, handOn({-0.65f, -0.5f, 0.45f}, {-0.35f, -0.75f, -0.5f})};
}
static use::Place handFor(const Job& job, float t) {
    Dip d = dipAt(t);
    use::Place take = takeOf(job, d.n), drop = dropOf(job, d.n), from = d.n ? dropOf(job, d.n - 1) : use::Place{{0.24f, -job.floor + 0.02f, 0.18f}, handOn({-0.1f, 0, 1}, {-0.4f, -0.9f, 0})};
    V front{take.at.x * 0.8f, take.at.y + 0.05f, gapOf(Kind::Scoop) - 0.16f};
    auto sweep = [&](const use::Place& a, const use::Place& b, float u) {
        V p = use::mix(use::mix(a.at, front, u), use::mix(front, b.at, u), u);
        return use::Place{p, use::mix(a.facing, b.facing, use::smooth(u))};
    };
    use::Place p = d.back > 0 ? sweep(take, drop, d.back) : sweep(from, take, d.out);
    float end = ramp(t, scoopTime - 0.3f, scoopTime);
    p.at = p.at + V{0.12f, 0.1f, 0.02f} * end;
    return p;
}
Item itemAt(const Job& job, float share, int n) {
    float t = share * job.seconds, from = scoopLead + scoopEach * (n + 0.42f), to = scoopLead + scoopEach * (n + 0.9f);
    if (t < from) return {restOf(job, n)};
    use::Place take = takeOf(job, n), rest = restOf(job, n), hand = handFor(job, std::min(t, to));
    Q back = use::inverse(take.facing);
    return {{hand.at + use::turn(hand.facing * back, rest.at - take.at), hand.facing * back * rest.facing}, true, t >= to};
}

static void heels(Figure& f, float low, float back) {
    f.hips = {0, low, back};
    for (int i = 0; i < 2; i++) {
        float mirror = i ? 1.f : -1.f;
        f.foot[i] = {{mirror * 0.13f, 0.12f, back - 0.15f}, {mirror * 0.45f, 0.2f, 1.2f}, flatFoot(mirror * 6, 60)};
    }
}

static Figure scooping(const Job& job, float share, float time) {
    float t = share * job.seconds, high = -job.floor;
    Dip d = dipAt(t);
    use::Place hand = handFor(job, t);
    float in = use::ramp(hand.at.z, 0.18f, gapOf(Kind::Scoop) + 0.1f), side = use::smooth(use::clamp01(-hand.at.x / 0.35f));
    Figure f;
    heels(f, 0.4f, -0.03f);
    f.hips = f.hips + V{-0.03f * side, jitter(time * 0.3f, 2) * 0.004f, 0.06f * in};
    f.pelvis = use::euler({8 + 8 * in, -22 * side + 4 * in, 0}), f.back = {10 + 9 * in + 7 * side, -12 * side - 8 * in, -5 * side};
    f.look = {8 - 12 * in, mix(4, -26, side) + jitter(time * 0.3f, 3) * (job.style ? 9.f : 3.f), 0};
    f.hand[1] = {hand.at, {0.66f, high - 0.1f, -0.25f}, hand.facing};
    V rim = bagAt(job) + V{0.02f, 0.325f, -0.16f};
    Q left = handOn({0.1f, -0.25f, 0.95f}, {0.15f, -0.95f, -0.2f});
    f.hand[0] = {rim - use::turn(left, {0, 0.08f, 0.028f}) + V{0, 0.012f * use::pulse(d.drop, 0, 0.4f, 1), 0}, {-0.75f, 0.75f, -0.35f}, left};
    static const int held[PrizeCount] = {OnCash, OnGold, OnCase, OnWatch};
    f.curl = 24, f.grasp[0] = OnBag, f.grasp[1] = held[shelf[d.n].kind], f.grasped[1] = d.grip * (1 - d.drop);
    for (int turn = 0; turn < 3; turn++) {
        Figure free_ = f;
        free_.grasp[0] = 0, f.hand[0].facing = moves::loosened(free_, 80).hand[0].facing;
        f.hand[0].end = rim - use::turn(f.hand[0].facing, {0, 0.08f, 0.028f}) + V{0, 0.012f * use::pulse(d.drop, 0, 0.4f, 1), 0};
    }
    return f;
}

const Slot slots[tillCount] = {{false, {0.1305f, 0.0165f, -0.238f}}, {false, {0.0435f, 0.0165f, -0.238f}}, {false, {-0.0435f, 0.0165f, -0.238f}}, {false, {-0.1305f, 0.0165f, -0.238f}}, {true, {0.118f, 0.0165f, -0.072f}}, {true, {0, 0.0165f, -0.072f}}, {true, {-0.118f, 0.0165f, -0.072f}}};
static float thickOf(int n) { return slots[n].coins ? 0.026f : 0.022f; }
float drawerAt(float t) {
    float u = ramp(t, 0.44f, 0.6f), after = t - 0.6f;
    return u - (after > 0 ? 0.05f * std::exp(-after * 12) * std::sin(after * 30) : 0);
}
static V tillSpot(const Job& job, V at) { return {-at.x, -job.floor - tillHigh + at.y, gapOf(Kind::Till) + tillFront - at.z}; }
static Dip tillDip(float t) {
    t -= tillLead;
    int n = std::clamp(int(std::floor(t / tillEach)), 0, tillCount - 1);
    float u = (t - n * tillEach) / tillEach;
    return {n, ramp(u, 0, 0.36f), ramp(u, 0.3f, 0.44f), ramp(u, 0.44f, 0.84f), ramp(u, 0.84f, 0.96f)};
}
static use::Place tillRest(const Job& job, int n, float t) { return {tillSpot(job, slots[n].at + V{0, 0, drawerFront + drawerLong * drawerAt(t)}), {}}; }
static use::Place tillTake(const Job& job, int n) {
    use::Place at = tillRest(job, n, 99);
    Q hand = handOn({-0.1f - at.at.x * 0.6f, slots[n].coins ? -0.5f : -0.36f, 0.92f}, {-0.2f, -0.92f, -0.3f});
    V middle = at.at + V{0, thickOf(n) * 0.55f, 0};
    return {middle - use::turn(hand, {0, 0.1f, 0.018f + thickOf(n) * 0.42f}), hand};
}
static use::Place tillPocket() { return {{0.25f, 0.96f, 0.07f}, handOn({-0.3f, -0.93f, 0.15f}, {-0.93f, 0.25f, -0.1f})}; }
static use::Place tillHand(const Job& job, float t) {
    Dip d = tillDip(t);
    use::Place take = tillTake(job, d.n), pocket = tillPocket();
    V front{take.at.x * 0.7f + 0.1f, take.at.y + 0.13f, 0.27f};
    auto sweep = [&](const use::Place& a, const use::Place& b, float u) {
        V p = use::mix(use::mix(a.at, front, u), use::mix(front, b.at, u), u);
        return use::Place{p, use::mix(a.facing, b.facing, use::smooth(u))};
    };
    return d.back > 0 ? sweep(take, pocket, d.back) : sweep(pocket, take, d.out);
}
Item tillItemAt(const Job& job, float share, int n) {
    float t = share * job.seconds, from = tillLead + tillEach * (n + 0.44f), to = tillLead + tillEach * (n + 0.9f);
    if (t < from) return {tillRest(job, n, t)};
    use::Place take = tillTake(job, n), rest = tillRest(job, n, 99), hand = tillHand(job, std::min(t, to));
    Q back = use::inverse(take.facing);
    return {{hand.at + use::turn(hand.facing * back, rest.at - take.at), hand.facing * back * rest.facing}, true, t >= to};
}

static Figure tilling(const Job& job, float share, float time) {
    float t = share * job.seconds, high = -job.floor, low = ramp(1.0f - high, -0.1f, 0.25f), set = ramp(t, 0, 0.2f), press = use::pulse(t, 0.14f, 0.4f, 0.52f), rest = ramp(t, 0.5f, 0.8f);
    Dip d = tillDip(t);
    use::Place hand = tillHand(job, t);
    float in = ramp(hand.at.z, 0.1f, 0.4f) * ramp(t, tillLead - 0.1f, tillLead + 0.25f), side = use::clamp01(hand.at.x / 0.3f) * (1 - in);
    Figure f;
    f.hips = {0.01f + 0.025f * side + 0.008f * std::sin(time * 1.2f), 1.0f - 0.02f * low + std::sin(time * 2.4f) * 0.003f, -0.1f - 0.03f * low + 0.02f * in};
    stand(f, 0.11f, 0.06f, 1);
    f.foot[0].end.z += 0.07f, f.foot[1].end.z += 0.02f;
    f.pelvis = use::euler({9 + 6 * low + 6 * in, 5 * side, 0}), f.back = {10 + 8 * low + 7 * in, 7 * side - 9 * in, -2 * side};
    f.look = {16 - 4 * in, mix(0, 8, side) + jitter(time * 0.3f, 3) * 5, 0};
    f.hand[1] = {hand.at, {0.66f, high + 0.02f, -0.3f}, hand.facing};
    Q poke = handOn({0.1f, -0.5f, 0.86f}, {-0.05f, -0.86f, -0.5f}), flat = handOn({0.4f, -0.12f, 0.9f}, {0.08f, -0.98f, -0.14f});
    V key = tillSpot(job, {0.112f, 0.186f, 0.1f}) - use::turn(poke, {0, 0.17f, 0.004f}), rim = tillSpot(job, {0.19f, 0.117f, 0.13f}) - use::turn(flat, {0, 0.085f, 0.022f});
    V wait = mix(V{-0.25f, 1.0f, 0.18f}, key + V{0, 0.05f, -0.05f}, set);
    f.hand[0] = {mix(mix(wait, key, press), rim, rest), {-0.62f, high, -0.3f}, mix(poke, flat, rest)};
    f.curl = 26, f.grasp[0] = OnRim, f.grasped[0] = rest;
    f.grasp[1] = slots[d.n].coins ? OnCoins : OnNotes, f.grasped[1] = d.grip * (1 - d.drop);
    return f;
}

hands::Fingers fingersFor(const hands::Skin& skin, int grasp) {
    auto inTool = [](int kind, V a, V b, float r) {
        use::Place in = toolIn(kind);
        V p = in.at + use::turn(in.facing, a), q = in.at + use::turn(in.facing, b);
        return hands::Rod{use::mix(p, q, 0.5f), q - p, r, use::length(q - p) / 2};
    };
    float side = skin.head[1].x > 0 ? 1.f : -1.f;
    switch (grasp) {
    case PinchRight: return hands::pinch(skin, pinchAt(Pick));
    case PinchLeft: return hands::pinch(skin, pinchAt(Tension));
    case CrowRight: case CrowLeft: return hands::around(skin, inTool(Bar, {0, 0, -0.26f}, {0, 0, -0.06f}, 0.011f));
    case GrinderRight: return hands::around(skin, inTool(Grinder, {0, 0, -0.17f}, {0, 0, 0.01f}, 0.028f));
    case GrinderLeft: {
        Q left = use::inverse(handOn({0.5f, -0.06f, 0.86f}, {0.86f, 0.1f, -0.5f})) * holdFor(Grinder).tool;
        return hands::around(skin, {palmFor(0.015f), use::turn(left, {1, 0, 0}), 0.015f, 0.06f});
    }
    case CutterRight: return hands::around(skin, inTool(CutRight, {0.0575f, 0, -0.285f}, {0.079f, 0, -0.445f}, 0.015f));
    case CutterLeft: return hands::around(skin, inTool(CutLeft, {-0.0575f, 0, -0.285f}, {-0.079f, 0, -0.445f}, 0.015f));
    case OnDial: return hands::around(skin, {{0, 0.135f, 0.03f}, {0, 0.1f, 1}, 0.03f, 0.03f});
    case OnHandle: return hands::around(skin, {{0, 0.1f, 0.03f}, {1, 0.15f * side, 0}, 0.009f, 0.08f});
    case OnCash: case OnGold: case OnCase: case OnWatch: {
        float high = highOf[grasp - OnCash];
        return hands::around(skin, {{0, 0.092f, 0.021f + high * 0.42f}, {1, 0, 0}, high * 0.4f, 0.07f});
    }
    case OnNotes: return hands::around(skin, {{0, 0.1f, 0.027f}, {1, 0, 0}, 0.009f, 0.04f});
    case OnCoins: return hands::around(skin, {{0, 0.1f, 0.029f}, {1, 0, 0}, 0.014f, 0.045f});
    case OnRim: return hands::loose(14);
    case OnCloth: return hands::around(skin, {{0, 0.088f, 0.034f}, {1, 0.1f * side, 0}, 0.017f, 0.07f});
    case OnWheel: return hands::around(skin, {{0, 0.086f, 0.03f}, {1, 0, 0}, 0.014f, 0.08f});
    case OnCan: return hands::around(skin, inTool(Can, {0, 0.312f, -0.06f}, {0, 0.312f, 0.06f}, 0.011f));
    case OnStem: return hands::around(skin, {{0, 0.098f, 0.03f}, {1, 0.2f * side, 0}, 0.011f, 0.05f});
    case OnJar: return hands::around(skin, {{0, 0.082f, 0.07f}, {1, 0, 0}, 0.055f, 0.08f});
    case OnBag: return hands::around(skin, {{0, 0.08f, 0.028f}, {1, 0, 0}, 0.009f, 0.1f});
    default: return hands::loose(30);
    }
}

static Figure stamping(const Job& job, float share, float time) {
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
    case Kind::Smash: return way == 1 ? moves::mirrored(elbowing(job, share, time)) : way == 2 ? stamping(job, share, time) : moves::mirrored(stamping(job, share, time));
    default: return reachedIn(rummaging(job, share, time), 0.05f, 0.2f);
    }
}

static Figure posed(const Job& job, float share, float time, const Beat& beat) {
    if (job.kind == Kind::Grind) return reachedIn(grinding(job, share, time));
    if (job.kind == Kind::Snip) return reachedIn(snipping(job, share, time));
    if (job.kind == Kind::Crack) return reachedIn(cracking(job, time));
    if (job.kind == Kind::Open) return reachedIn(swinging(job, share, time));
    if (job.kind == Kind::Scoop) return reachedIn(scooping(job, share, time));
    if (job.kind == Kind::Till) return reachedIn(tilling(job, share, time), 0.05f, 0.12f);
    if (job.kind >= Kind::Sow && job.kind < Kind::Tug) return farming(job, share * job.seconds);
    if (job.kind == Kind::Coins) return coining(job, share * job.seconds);
    if (placedIn(job.kind)) return booting(job, share * job.seconds);
    if (job.kind >= Kind::Unlatch) return theft(job, share * job.seconds);
    if (job.style > 0 && !armIn(job.kind)) return styled(job, share, time);
    switch (job.kind) {
    case Kind::Reach: case Kind::Grab: return reaching(job, beat);
    case Kind::Lock: return picking(job, share, time);
    case Kind::Ram: return ramming(job, share, time);
    case Kind::Kick: return kicking(job, share, time);
    case Kind::Pull: return pulling(job, share, time);
    case Kind::Pry: return prying(job, share, time);
    case Kind::Rummage: return reachedIn(rummaging(job, share, time), 0.05f, 0.2f);
    case Kind::Smash: return elbowing(job, share, time);
    default: return neutral();
    }
}

Figure figureOf(const Job& job, float share, float time, const Beat& beat) {
    Figure f = posed(job, share, time, beat);
    if (job.kind == Kind::Lock || job.kind == Kind::Pull || job.kind == Kind::Pry) f = reachedIn(f, 0.02f);
    return armIn(job.kind) || job.kind == Kind::Crack ? f : moves::loosened(f, 68);
}
}
