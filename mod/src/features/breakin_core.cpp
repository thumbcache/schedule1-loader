#include "breakin_core.hpp"
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace breakin {
using use::mix;
using use::ramp;

static float edgeAway(const cut::Shape& s, cut::P p) { return cut::length(cut::nearestEdge(s, p) - p); }

float roomAt(const Hole& hole, cut::P p) {
    float room = edgeAway(hole.rim, p) * (cut::inside(hole.rim, p) ? 1 : -1);
    for (auto& tooth : hole.left) {
        if (tooth.size() < 3) continue;
        float away = edgeAway(tooth, p);
        room = std::min(room, cut::inside(tooth, p) ? -away : away);
    }
    return room;
}

bool freeOf(const Hole& hole, V p, float thick) {
    float out = std::max({hole.front - p.z, p.z - hole.back, 0.f});
    if (out >= thick) return true;
    return roomAt(hole, {p.x, p.y}) >= std::sqrt(thick * thick - out * out);
}

Clearing::Clearing(const Hole& hole) : low{1e9f, 1e9f}, high{-1e9f, -1e9f}, room(cells * cells, -1) {
    if (hole.rim.size() < 3) {
        low = high = {};
        return;
    }
    for (cut::P p : hole.rim) low = {std::min(low.x, p.x), std::min(low.y, p.y)}, high = {std::max(high.x, p.x), std::max(high.y, p.y)};
    for (int y = 0; y < cells; y++)
        for (int x = 0; x < cells; x++) {
            cut::P p{mix(low.x, high.x, x / (cells - 1.f)), mix(low.y, high.y, y / (cells - 1.f))};
            float r = room[y * cells + x] = roomAt(hole, p);
            if (r > most) most = r, best = p;
        }
}

float Clearing::at(cut::P p) const {
    if (p.x <= low.x || p.x >= high.x || p.y <= low.y || p.y >= high.y) return -1;
    float x = (p.x - low.x) / (high.x - low.x) * (cells - 1), y = (p.y - low.y) / (high.y - low.y) * (cells - 1);
    int i = std::min((int)x, cells - 2), k = std::min((int)y, cells - 2);
    const float* r = &room[k * cells + i];
    return std::min({r[0], r[1], r[cells], r[cells + 1]});
}

static bool freeIn(const Clearing& c, const Hole& hole, V p, float thick) {
    float out = std::max({hole.front - p.z, p.z - hole.back, 0.f});
    return out >= thick || c.at({p.x, p.y}) >= std::sqrt(thick * thick - out * out);
}

static V bendOf(V shoulder, V wrist, float swivel) {
    V along = use::unit(wrist - shoulder, {0, 0, 1}), down = use::unit(V{0, -1, 0} - along * -along.y, {0, 0, -1}), aside = use::cross(along, down);
    return down * std::cos(swivel) + aside * std::sin(swivel);
}

static V elbowOf(V shoulder, V wrist, V hint, const Arm& arm) {
    V line = wrist - shoulder, along = use::unit(line, {0, 0, 1});
    float d = std::clamp(use::length(line), std::abs(arm.upper - arm.fore) + 0.01f, (arm.upper + arm.fore) * 0.998f);
    float a = (arm.upper * arm.upper - arm.fore * arm.fore + d * d) / (2 * d);
    return shoulder + along * a + use::unit(hint - along * use::dot(hint, along), {0, -1, 0}) * std::sqrt(std::max(0.f, arm.upper * arm.upper - a * a));
}

static float turnBetween(V a, V b) { return std::acos(std::clamp(use::dot(use::unit(a), use::unit(b)), -1.f, 1.f)) / use::turnsToRadians; }

template <class Free> static bool along(V a, V b, float thick, Free&& free) {
    int steps = std::max(1, (int)std::ceil(use::length(b - a) / 0.022f));
    for (int i = 0; i <= steps; i++)
        if (!free(mix(a, b, (float)i / steps), thick)) return false;
    return true;
}
template <class Free> static bool whole(const Pose& p, const Arm& arm, float spare, Free&& free) {
    V tip = p.wrist + p.along * (arm.hand + 0.03f);
    return along(p.wrist, tip, arm.wrist + spare, free) && along(p.elbow, p.wrist, arm.wrist + spare, free) && along(p.shoulder, p.elbow, arm.thick + spare, free);
}
bool clear(const Hole& hole, const Pose& pose, const Arm& arm) {
    return whole(pose, arm, 0, [&](V p, float thick) { return freeOf(hole, p, thick); });
}

static float paced(const Reach& r, float s) {
    if (r.pace.size() < 2) return s;
    size_t i = std::clamp<size_t>(std::lower_bound(r.pace.begin(), r.pace.end(), s) - r.pace.begin(), 1, r.pace.size() - 1);
    float before = r.pace[i - 1], after = r.pace[i];
    return (i - 1 + (after > before ? (s - before) / (after - before) : 0)) / (r.pace.size() - 1.f);
}

Pose armAt(const Reach& r, const Beat& beat, const Arm& arm) {
    float s = paced(r, use::clamp01(beat.s)), out = ramp(s, 0, 0.35f), deep = ramp(s, 0.25f, 0.62f), over = ramp(s, 0.5f, 1);
    V rest = r.shoulder + V{r.side * 0.06f, -0.2f, -0.12f}, into = use::unit(-r.from, {0, 0, 1});
    V before = r.entry - into * (arm.hand + 0.07f), past = r.entry + V{0, 0, r.deep};
    V last = use::turn(use::around({0, 0, 1}, r.turn * beat.turned), r.along);
    Pose p;
    p.shoulder = r.shoulder;
    p.along = use::unit(mix(into, last, ramp(s, 0.45f, 0.95f)), into);
    p.wrist = mix(mix(mix(rest, before, out), past, deep), r.grip + V{beat.x, beat.y, 0} - last * arm.hand, over);
    V first = bendOf(r.shoulder, before, r.swivelIn), final = bendOf(r.shoulder, r.grip - r.along * arm.hand, r.swivelAt);
    p.elbow = elbowOf(p.shoulder, p.wrist, mix(first, final, ramp(s, 0.35f, 0.95f)), arm);
    return p;
}

float pacing(Reach& r, const Arm& arm) {
    std::vector<float> sum(241);
    float way = 0;
    r.pace.clear();
    Pose last = armAt(r, {}, arm);
    for (size_t i = 1; i < sum.size(); i++) {
        Pose p = armAt(r, {i / (sum.size() - 1.f)}, arm);
        float moved = std::max(use::length(p.elbow - last.elbow), use::length(p.wrist - last.wrist));
        way += moved, sum[i] = sum[i - 1] + std::max({moved, use::length(p.along - last.along) * 0.15f, 0.0002f});
        last = p;
    }
    float all = sum.back();
    for (float& v : sum) v /= all;
    r.pace = std::move(sum);
    return way;
}

float foldOf(const Reach& r, const Pose& p) { return mix(100.f, 48.f, ramp(r.entry.z - p.wrist.z, 0.05f, 0.24f)); }

static Pose asDrawn(const Reach& r, Pose p) {
    V fore = use::unit(p.wrist - p.elbow), axis = use::cross(p.along, fore);
    float over = turnBetween(fore, p.along) - foldOf(r, p);
    if (over > 0) p.along = use::turn(use::around(use::unit(axis, {1, 0, 0}), over), p.along);
    return p;
}

struct End { Reach reach; float cost; };

static bool bends(const Pose& p, const Arm& arm) {
    float span = use::length(p.wrist - p.shoulder);
    return span < (arm.upper + arm.fore) * 0.985f && span > 0.17f && turnBetween(p.wrist - p.elbow, p.along) < 74;
}

Sight sightOf(V eye, V ahead, V shoulder, V elbow, V wrist, V thing) {
    V right = use::unit(use::cross({0, 1, 0}, ahead), {1, 0, 0}), up = use::cross(ahead, right);
    auto seen = [&](V p) { V d = p - eye; float z = use::dot(d, ahead); return V{std::atan2(use::dot(d, right), z), std::atan2(use::dot(d, up), z), z * use::turnsToRadians} * (1 / use::turnsToRadians); };
    Sight s;
    s.at = seen(thing), s.low = seen(elbow).y, s.bend = turnBetween(elbow - shoulder, wrist - elbow);
    for (int i = 0; i <= 16; i++) {
        V d = mix(shoulder, elbow, i / 16.f) - eye;
        float away = use::length(d);
        s.close = std::min(s.close, away), s.middle = std::min(s.middle, turnBetween(d, ahead) - std::atan2(0.05f, away) / use::turnsToRadians);
    }
    return s;
}

float seenThrough(const Hole& hole, V eye, V wrist, V tip) {
    int seen = 0;
    for (int i = 0; i < 5; i++) {
        V p = mix(wrist, tip, i / 4.f);
        bool free = true;
        for (float z : {hole.front, hole.back}) {
            V at = mix(eye, p, std::clamp((z - eye.z) / std::max(0.01f, p.z - eye.z), 0.f, 1.f));
            free &= p.z < z || cut::inside(hole.rim, {at.x, at.y});
        }
        seen += free;
    }
    return seen / 5.f;
}

static constexpr float tightest = 0.14f;
static bool sweeps(const Reach& r, const Hole& hole, const Clearing& c, const Arm& arm) {
    auto free = [&](V p, float thick) { return freeIn(c, hole, p, thick); };
    static constexpr int order[] = {12, 18, 8, 15, 21, 5, 10, 14, 16, 20, 23, 3, 6, 9, 11, 13, 17, 19, 22, 1, 2, 4, 7, 24};
    for (int i : order) {
        Pose p = armAt(r, {i / 24.f}, arm);
        if (use::length(p.wrist - p.shoulder) > (arm.upper + arm.fore) * 0.99f || use::length(p.wrist - p.shoulder) < tightest || !whole(p, arm, 0.001f, free)) return false;
    }
    Pose last = armAt(r, {}, arm);
    float gone = 0;
    for (int i = 1; i <= 48; i++) {
        Pose p = armAt(r, {i / 48.f}, arm);
        float moved = std::max(use::length(p.elbow - last.elbow), use::length(p.wrist - last.wrist));
        if (use::length(p.wrist - p.shoulder) < tightest || moved > 0.055f || (gone += moved) > 1.15f || (i % 2 && !whole(p, arm, 0.003f, free))) return false;
        last = p;
    }
    V elbow = armAt(r, {}, arm).elbow;
    for (int i = 1; i <= 240; i++) {
        V now = armAt(r, {i / 240.f}, arm).elbow;
        if (use::length(now - elbow) > 0.018f) return false;
        elbow = now;
    }
    for (int i = 1; i < 120; i++)
        if (!whole(asDrawn(r, armAt(r, {i / 120.f}, arm)), arm, 0.002f, free)) return false;
    for (float turned : {-1.f, 0.5f, 1.f})
        if (Pose p = armAt(r, {1, 0, 0, turned}, arm); use::length(p.wrist - p.shoulder) > (arm.upper + arm.fore) * 0.992f || !whole(p, arm, 0.002f, free)) return false;
    for (auto [x, y] : {std::pair{0.012f, 0.008f}, {-0.012f, 0.008f}, {0.012f, -0.008f}, {-0.012f, -0.008f}})
        if (Pose p = armAt(r, {1, x, y, 0}, arm); use::length(p.wrist - p.shoulder) > (arm.upper + arm.fore) * 0.992f || !whole(p, arm, 0.002f, free)) return false;
    return true;
}

Reach plan(const Hole& hole, const Goal& goal, const Arm& arm) {
    Reach none;
    none.grip = goal.grip, none.floor = goal.floor, none.knob = goal.knob;
    Clearing room(hole);
    if (room.most < arm.thick + 0.006f) return none;
    none.why = Why::Distant;
    auto free = [&](V p, float thick) { return freeIn(room, hole, p, thick); };
    std::vector<End> ends;
    for (int side : {1, 0})
        for (float deep : {-0.06f, -0.1f, -0.15f, -0.21f})
            for (int i = -7; i <= 7; i++)
                for (int k = 0; k < 8; k++) {
                    Reach r = none;
                    r.side = side ? 1 : -1;
                    r.shoulder = {std::clamp(goal.grip.x, room.low.x, room.high.x) + i * 0.09f, goal.floor + 0.98f + k * 0.07f, hole.front + deep};
                    V towards = goal.grip - V{r.shoulder.x, r.shoulder.y, goal.grip.z};
                    if (use::length(goal.grip - r.shoulder) > arm.upper + arm.fore + arm.hand) continue;
                    float base = std::atan2(towards.y, towards.x);
                    for (float off : {0.f, 0.45f, -0.45f, 0.9f, -0.9f, 1.35f, -1.35f})
                        for (float tilt : {-0.12f, -0.35f, 0.25f, 0.6f})
                        {
                            r.along = use::unit(V{std::cos(base + off), std::sin(base + off), goal.knob ? tilt : tilt + 0.5f});
                            V wrist = goal.grip - r.along * arm.hand;
                            if (use::length(wrist - r.shoulder) > (arm.upper + arm.fore) * 0.985f || !along(wrist, goal.grip + r.along * 0.03f, arm.wrist + 0.004f, free)) continue;
                            for (int turn = 0; turn < 14; turn++) {
                                r.swivelAt = turn * 0.4488f - 3.1416f;
                                Pose p = armAt(r, {1}, arm);
                                if (!bends(p, arm) || !whole(p, arm, 0.004f, free)) continue;
                                float lifted = p.elbow.y - p.shoulder.y, cross = std::max(0.f, -(p.wrist.x - p.shoulder.x) * r.side - 0.15f);
                                float cost = std::abs(off) * 0.25f + std::max(0.f, lifted + 0.05f) * 1.6f + cross * 0.8f + turnBetween(p.wrist - p.elbow, p.along) * 0.004f + std::abs(r.shoulder.y - goal.floor - 1.3f) * 0.5f + std::abs(deep + 0.13f) * 0.5f;
                                ends.push_back({r, cost});
                            }
                        }
                }
    std::sort(ends.begin(), ends.end(), [](auto& a, auto& b) { return a.cost < b.cost; });
    std::vector<cut::P> doors{room.best};
    for (int y = 3; y < Clearing::cells; y += 7)
        for (int x = 3; x < Clearing::cells; x += 7)
            if (room.room[y * Clearing::cells + x] > arm.thick + 0.008f) doors.push_back({mix(room.low.x, room.high.x, x / (Clearing::cells - 1.f)), mix(room.low.y, room.high.y, y / (Clearing::cells - 1.f))});
    int tried = 0, fine = 0;
    float least = 1e9f;
    Reach best = none;
    for (size_t i = 0; i < ends.size() && tried < 700 && fine < 60 && least > 1; i += 1 + ends.size() / 700, tried++) {
        Reach r = ends[i].reach;
        bool found = false;
        Pose p = armAt(r, {1}, arm);
        auto through = [&](V a, V b, cut::P& at) {
            float plane = (hole.front + hole.back) / 2;
            if ((a.z - plane) * (b.z - plane) > 0) return false;
            V x = mix(a, b, (plane - a.z) / (b.z - a.z));
            return at = {x.x, x.y}, true;
        };
        cut::P cross = room.best;
        if (!through(p.shoulder, p.elbow, cross) && !through(p.elbow, p.wrist, cross)) through(p.wrist, p.wrist + p.along * arm.hand, cross);
        std::sort(doors.begin(), doors.end(), [&](cut::P a, cut::P b) { return cut::length(a - cross) < cut::length(b - cross); });
        for (size_t d = 0; d < std::min<size_t>(doors.size(), 4) && !found; d++) {
            r.entry = {doors[d].x, doors[d].y, (hole.front + hole.back) / 2};
            for (V from : {r.shoulder - r.entry, V{r.side * 0.8f, 0, -0.6f}, V{r.side * -0.8f, 0, -0.6f}, V{0, -0.8f, -0.6f}, V{0, 0.7f, -0.7f}, V{r.side * 0.6f, -0.6f, -0.5f}, V{r.side * -0.6f, -0.6f, -0.5f}})
                for (float past : {0.1f, 0.16f, 0.22f})
                    for (int turn : {0, 2, -2, 4, -4, 7}) {
                        r.deep = hole.back - r.entry.z + past, r.swivelIn = r.swivelAt + turn * 0.4488f, r.turn = 24.f * r.side, r.from = use::unit(from);
                        if (found || !sweeps(r, hole, room, arm)) continue;
                        r.why = Why::Fine;
                        r.brace = {r.shoulder.x - r.side * (r.shoulder.z - hole.front > -0.12f ? 0.24f : 0.4f), r.shoulder.y - 0.12f, hole.front - 0.035f};
                        r.braced = roomAt(hole, {r.brace.x, r.brace.y}) < -0.12f && roomAt(hole, {r.brace.x, r.brace.y + 0.12f}) < -0.06f;
                        pacing(r, arm);
                        found = true, fine++;
                        if (float cost = settle(hole, r); cost < least) least = cost, best = r;
                    }
        }
    }
    return best;
}

float gripDepth(const Hole& hole, float leaf) { return std::max(leaf, hole.back) + 0.05f; }

V standOf(const Reach& r) { return {r.shoulder.x - r.side * 0.14f, r.floor, std::min(r.shoulder.z - 0.17f, -0.4f)}; }

bool armIn(Kind kind) { return kind == Kind::Reach || kind == Kind::Grab; }
bool placedIn(Kind kind) { return kind >= Kind::Lift && kind < Kind::Count; }
bool deepIn(Kind kind) { return kind == Kind::Open || (kind >= Kind::Unlatch && !placedIn(kind)); }

Beat beatAt(float u) {
    Beat b;
    b.s = u < 0.76f ? ramp(u, 0.12f, 0.46f) : 1 - ramp(u, 0.76f, 0.97f);
    float feel = (u - 0.45f) / 0.18f, much = ramp(feel, 0, 0.2f) * (1 - ramp(feel, 0.8f, 1));
    b.x = std::sin(feel * 9) * 0.012f * much, b.y = std::sin(feel * 14 + 1) * 0.008f * much;
    b.turned = ramp(u, 0.62f, 0.7f) - ramp(u, 0.71f, 0.76f);
    return b;
}

int stylesOf(Kind kind) {
    switch (kind) {
    case Kind::Lock: case Kind::Pry: case Kind::Pull: case Kind::Rummage: case Kind::Grind: case Kind::Crack: return 3;
    case Kind::Scoop: return 2;
    case Kind::Lift: return 5;
    case Kind::Coins: return CoinStyles;
    case Kind::Snip: case Kind::Sow: case Kind::Harvest: return 2;
    case Kind::Ram: case Kind::Kick: case Kind::Smash: return 4;
    default: return 1;
    }
}

int nextStyle(Kind kind, int before, uint32_t roll) {
    int many = stylesOf(kind);
    return many < 2 ? 0 : before < 0 ? int(roll % many) : (before + 1 + int(roll % (many - 1))) % many;
}

std::vector<Blow> blows(const Job& job) {
    float gap = job.kind == Kind::Kick ? 1.2f : job.kind == Kind::Ram ? 1.45f : job.kind == Kind::Pull ? 0.95f : job.kind == Kind::Smash ? 0.9f : 0;
    std::vector<Blow> out;
    if (gap <= 0) return out;
    int many = std::max(job.kind == Kind::Smash ? 1 : 2, (int)std::lround(job.seconds / gap));
    for (int i = 1; i <= many; i++) out.push_back({i == many ? 0.985f : (float)i / many, i == many});
    return out;
}

float shakeOf(const Job& job, float share) {
    float sum = 0;
    for (auto& b : blows(job)) {
        float t = (share - b.at) * job.seconds;
        if (t >= 0 && t < 0.5f) sum += std::exp(-t * 11) * std::cos(t * 62) * (b.last ? 1.5f : 1);
    }
    return sum;
}

float lateShare(const Job& job, float seconds) {
    float over = seconds - job.seconds;
    if (over <= 0) return use::clamp01(seconds / job.seconds);
    if (job.kind == Kind::Pry || job.kind == Kind::Snip || job.kind == Kind::Reach) return std::max(0.54f, 1 - over / job.seconds);
    if (job.kind != Kind::Ram && job.kind != Kind::Kick) return 1;
    auto hits = blows(job);
    float before = hits[hits.size() - 2].at, last = hits.back().at;
    return before + 1 - last + std::fmod(over / job.seconds, last - before);
}

float gazeOf(Kind kind) {
    switch (kind) {
    case Kind::Lock: case Kind::Pry: case Kind::Grind: case Kind::Crack: case Kind::Open: return 0.85f;
    case Kind::Reach: case Kind::Grab: case Kind::Snip: return 1;
    case Kind::Scoop: return 0.75f;
    case Kind::Till: return 0.8f;
    case Kind::Unlatch: case Kind::Tug: case Kind::Sow: case Kind::Harvest: case Kind::Bench: case Kind::Lift: case Kind::Fetch: case Kind::Coins: return 0.8f;
    case Kind::Drag: case Kind::Water: return 0.75f;
    case Kind::Climb: return 0.9f;
    case Kind::Rummage: case Kind::Pull: return 0.6f;
    default: return 0;
    }
}
static V lookOf(const Job& job) {
    float far_ = gapOf(job.kind, job.style);
    switch (job.kind) {
    case Kind::Unlatch: case Kind::Tug: return handleAt(job, 0);
    case Kind::Lift: return lipAt(job, 0);
    case Kind::Fetch: case Kind::Coins: return job.reach.grip;
    case Kind::Reach: case Kind::Grab: return job.reach.focus - standOf(job.reach);
    case Kind::Drag: return {-0.05f, std::min(1.4f, 0.24f - job.floor), far_ + job.reach.deep * 0.55f};
    case Kind::Climb: return seatAt(job) + V{-0.85f, 0.45f, 0};
    case Kind::Sow: case Kind::Water: case Kind::Harvest: return {0, -job.floor, far_ + job.reach.deep};
    case Kind::Bench: return {0, 0.05f - job.floor, far_ + 0.16f};
    case Kind::Snip: return {0, -job.floor + 0.04f, far_ - 0.26f};
    case Kind::Pry: return {job.style == 1 ? 0.22f : 0.14f, -0.06f - job.floor, far_ - 0.15f};
    default: return {0, -job.floor, far_};
    }
}
V focusOf(const Job& job) { return job.at + use::turn(use::around({0, 1, 0}, job.yaw), lookOf(job)); }

use::Place rootOf(const Job& job) { return {job.at, use::around({0, 1, 0}, job.yaw)}; }
V eyeOf(const Figure& f) {
    moves::Body b = moves::build(f);
    return moves::boneAt(b, moves::Head) + use::turn(b.turn[moves::Head], {0, 0.09f, 0.1f});
}

void Run::begin(const Job& next) {
    Figure start = !rested || idle > 0.7f ? standing() : last;
    *this = {}, job = next, from = last = start, on = next.kind != Kind::None;
}

void Run::stop() {
    Figure kept = on ? figure() : last;
    *this = {}, last = kept, idle = 0;
}

void Run::step(float held, bool holding, bool danger, float dt) {
    done = false;
    if (!on) return;
    if (danger) return stop();
    time += dt;
    if (!holding) retreat = true;
    if (!retreat) {
        share = std::clamp(held, 0.f, 1.f), beat = beatAt(share);
        if (job.own && armIn(job.kind)) beat.x = job.handX * ramp(beat.s, 0.9f, 1), beat.y = job.handY * ramp(beat.s, 0.9f, 1), beat.turned = use::clamp01(job.press + 0.12f * job.kick);
        if (share >= 1) stop(), done = true;
        return;
    }
    if (!armIn(job.kind) || beat.s <= 0) return stop();
    float calm = std::exp(-dt * 30);
    beat.x *= calm, beat.y *= calm, beat.turned = std::max(0.f, beat.turned - dt / 0.12f);
    if (beat.turned < 0.3f) beat.s = std::max(0.f, beat.s - dt / back);
}

use::Place Run::root(V feet) const {
    use::Place end = rootOf(job);
    return {mix(feet, end.at, stepping(time)), end.facing};
}

cut::Shape openPart(const Glass& g, const cut::Shape& rim) {
    cut::Shape right = rim;
    if (cut::area(right) < 0) std::reverse(right.begin(), right.end());
    return cut::clip(right, {{g.low.x, g.low.y}, {g.high.x, g.low.y}, {g.high.x, g.high.y}, {g.low.x, g.high.y}});
}

const Front* frontOf(int shop, int home) {
    for (auto& f : fronts)
        if (f.shop == shop && f.home == home) return &f;
    return nullptr;
}

Doorway facing(V lock, V out) {
    out = use::unit(V{out.x, 0, out.z}, {0, 0, -1});
    return {lock, use::cross({0, 1, 0}, -out), out};
}
float Doorway::yaw() const { return std::atan2(-out.x, -out.z) / use::turnsToRadians; }

std::string pack(const Job& job) {
    std::ostringstream out;
    auto put = [&](float v) { out << ' ' << (int)std::lround(v * 1000); };
    auto spot = [&](V v) { put(v.x), put(v.y), put(v.z); };
    const Reach& r = job.reach;
    out << "work " << (int)job.kind;
    spot(job.at), put(job.yaw), put(job.seconds), put(job.floor);
    if (!armIn(job.kind)) {
        out << ' ' << job.style;
        if (deepIn(job.kind)) put(r.deep);
        if (placedIn(job.kind)) spot(r.entry), spot(r.grip), put(r.swivelIn), put(r.swivelAt);
        return out.str();
    }
    out << ' ' << r.side + r.braced * 4 + r.knob * 8;
    spot(r.shoulder), spot(r.entry), spot(r.from), spot(r.grip), spot(r.along), spot(r.brace);
    put(r.swivelIn), put(r.swivelAt), put(r.floor), put(r.deep), put(r.turn), spot(r.lean);
    return out.str();
}

bool unpack(const std::string& text, Job& job) {
    if (text.size() > 400 || text.rfind("work ", 0) != 0) return false;
    std::istringstream in(text.substr(5));
    std::vector<int> n;
    for (int v; n.size() < 40 && in >> v;) n.push_back(v);
    size_t at = 0;
    auto take = [&] { return at < n.size() ? n[at++] / 1000.f : 0.f; };
    auto spot = [&] { float x = take(), y = take(), z = take(); return V{x, y, z}; };
    if (n.size() < 7 || n[at] <= 0 || n[at] >= (int)Kind::Count) return false;
    Job j;
    j.kind = (Kind)n[at++];
    j.at = spot(), j.yaw = take(), j.seconds = std::clamp(take(), 0.5f, 20.f), j.floor = take();
    if (armIn(j.kind)) {
        if (n.size() != 34) return false;
        int bits = n[at++] + 1;
        Reach& r = j.reach;
        r.side = (bits & 3) ? 1 : -1, r.braced = bits & 4, r.knob = bits & 8, r.why = Why::Fine;
        r.shoulder = spot(), r.entry = spot(), r.from = spot(), r.grip = spot(), r.along = spot(), r.brace = spot();
        r.swivelIn = take(), r.swivelAt = take(), r.floor = take(), r.deep = take(), r.turn = take(), r.lean = spot(), r.focus = r.grip;
        r.lean = {std::clamp(r.lean.x, -60.f, 60.f), std::clamp(r.lean.y, -60.f, 60.f), std::clamp(r.lean.z, -60.f, 60.f)};
        pacing(r);
        for (V v : {r.shoulder, r.entry, r.grip, r.brace})
            if (use::length(v) > 4) return false;
    } else if (at < n.size()) {
        if (n[at] < 0 || n[at] >= stylesOf(j.kind)) return false;
        j.style = n[at++];
        if (deepIn(j.kind)) j.reach.deep = std::clamp(take(), 0.2f, j.kind == Kind::Open ? 0.7f : 1.8f);
        if (placedIn(j.kind)) {
            if (n.size() - at != 8) return false;
            j.reach.entry = spot(), j.reach.grip = spot(), j.reach.swivelIn = take(), j.reach.swivelAt = take();
            if (use::length(j.reach.entry) > 4 || use::length(j.reach.grip) > 4) return false;
        }
    }
    job = j;
    return true;
}

Way choose(bool canReach, bool canClimb, V eye, V look, V lock, V window, Way before) {
    if (!canReach || !canClimb) return canReach ? Way::Reach : canClimb ? Way::Climb : Way::None;
    float a = turnBetween(lock - eye, look), b = turnBetween(window - eye, look), stay = before == Way::Reach ? -5.f : before == Way::Climb ? 5.f : 0;
    return a + stay <= b ? Way::Reach : Way::Climb;
}
}
