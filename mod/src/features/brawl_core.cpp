#include "brawl_core.hpp"
#include <algorithm>
#include <cmath>

namespace brawl {
struct Key { float at; Pose pose; };

static Way unit(Way w) {
    float l = std::sqrt(w.x * w.x + w.y * w.y + w.z * w.z);
    return l < 1e-5f ? Way{0, 0, 1} : Way{w.x / l, w.y / l, w.z / l};
}
static Way blend(Way a, Way b, float t) { return unit({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t}); }
static float ease(float t) { return t = std::clamp(t, 0.f, 1.f), t * t * (3 - 2 * t); }

Pose mix(const Pose& a, const Pose& b, float t) {
    Pose p;
    for (int i = 0; i < 2; i++) p.upper[i] = blend(a.upper[i], b.upper[i], t), p.fore[i] = blend(a.fore[i], b.fore[i], t);
    auto between = [t](float x, float y) { return x + (y - x) * t; };
    p.lean = between(a.lean, b.lean), p.twist = between(a.twist, b.twist), p.tilt = between(a.tilt, b.tilt);
    p.drop = between(a.drop, b.drop), p.head = between(a.head, b.head);
    return p;
}

static const Pose guard{{{-0.25f, -0.75f, 0.6f}, {0.3f, -0.85f, 0.35f}}, {{0.25f, 0.75f, 0.6f}, {-0.28f, 0.85f, 0.45f}}, 8, 22, 0, 0.04f, 4};

static Pose arm(Pose p, int side, Way upper, Way fore) { return p.upper[side] = upper, p.fore[side] = fore, p; }
static Pose body(Pose p, float lean, float twist, float tilt, float drop, float head) { return p.lean = lean, p.twist = twist, p.tilt = tilt, p.drop = drop, p.head = head, p; }

static std::vector<Key> keysOf(Move move) {
    Pose high = arm(arm(guard, 0, {-0.15f, -0.3f, 0.9f}, {0.12f, 1, 0.02f}), 1, {0.15f, -0.3f, 0.9f}, {-0.12f, 1, 0.02f});
    switch (move) {
        case Move::Jab:
            return {{0, guard}, {0.06f, body(guard, 7, 16, 0, 0.05f, 4)}, {0.16f, body(arm(guard, 0, {0.1f, -0.03f, 1}, {0.06f, 0.04f, 1}), 13, 42, 0, 0.05f, 2)}, {0.22f, body(arm(guard, 0, {0.1f, -0.05f, 1}, {0.06f, 0.05f, 1}), 12, 40, 0, 0.05f, 2)}, {0.42f, guard}};
        case Move::Cross:
            return {{0, guard}, {0.1f, body(guard, 6, 34, 0, 0.07f, 4)}, {0.24f, body(arm(guard, 1, {-0.12f, -0.02f, 1}, {-0.1f, 0.03f, 1}), 17, -36, 0, 0.07f, 0)}, {0.31f, body(arm(guard, 1, {-0.12f, -0.04f, 1}, {-0.1f, 0.03f, 1}), 16, -33, 0, 0.07f, 0)}, {0.6f, guard}};
        case Move::Hook:
            return {{0, guard}, {0.13f, body(arm(guard, 0, {-0.9f, -0.15f, 0.1f}, {0.35f, 0.25f, 0.9f}), 8, -8, 6, 0.08f, 4)}, {0.28f, body(arm(guard, 0, {-0.45f, 0.02f, 0.9f}, {1, 0.05f, 0.25f}), 11, 52, -4, 0.05f, 2)}, {0.36f, body(arm(guard, 0, {-0.2f, 0, 1}, {1, 0.1f, -0.05f}), 10, 58, -4, 0.05f, 2)}, {0.66f, guard}};
        case Move::Uppercut:
            return {{0, guard}, {0.17f, body(arm(guard, 1, {0.35f, -0.95f, -0.1f}, {0, -0.15f, 1}), 17, 36, -8, 0.17f, 8)}, {0.32f, body(arm(guard, 1, {0, -0.25f, 1}, {-0.1f, 1, 0.3f}), 3, -30, 3, 0, -6)}, {0.42f, body(arm(guard, 1, {0, 0.05f, 1}, {-0.1f, 1, 0.15f}), 0, -32, 3, 0, -8)}, {0.76f, guard}};
        case Move::Block: return {{0, guard}, {0.09f, body(high, 15, 6, 0, 0.09f, 14)}, {0.5f, body(high, 14, 6, 0, 0.08f, 13)}, {0.68f, guard}};
        case Move::SlipLeft: return {{0, guard}, {0.14f, body(guard, 16, 30, -26, 0.16f, 6)}, {0.34f, body(guard, 16, 30, -24, 0.15f, 6)}, {0.55f, guard}};
        case Move::SlipRight: return {{0, guard}, {0.14f, body(guard, 16, -4, 26, 0.16f, 6)}, {0.34f, body(guard, 16, -4, 24, 0.15f, 6)}, {0.55f, guard}};
        case Move::LeanBack: return {{0, guard}, {0.13f, body(guard, -20, 26, 0, 0.05f, 8)}, {0.32f, body(guard, -19, 26, 0, 0.05f, 8)}, {0.52f, guard}};
        case Move::HurtHead: {
            Pose loose = arm(arm(guard, 0, {-0.45f, -0.85f, 0.25f}, {0.05f, 0.45f, 0.9f}), 1, {0.5f, -0.85f, 0.1f}, {-0.05f, 0.4f, 0.9f});
            return {{0, guard}, {0.07f, body(loose, -15, 38, 7, 0.03f, -24)}, {0.2f, body(loose, -11, 34, 5, 0.05f, -12)}, {0.46f, guard}};
        }
        case Move::HurtBody: {
            Pose tucked = arm(arm(guard, 0, {-0.1f, -0.95f, 0.3f}, {0.55f, 0.15f, 0.8f}), 1, {0.1f, -0.95f, 0.3f}, {-0.55f, 0.15f, 0.8f});
            return {{0, guard}, {0.09f, body(tucked, 30, 12, 0, 0.12f, 18)}, {0.25f, body(tucked, 26, 14, 0, 0.12f, 14)}, {0.55f, guard}};
        }
        case Move::Win: {
            Pose up = arm(arm(guard, 0, {-0.45f, 0.9f, 0.1f}, {0.1f, 1, 0.1f}), 1, {0.45f, 0.9f, 0.1f}, {-0.1f, 1, 0.1f});
            Pose lower = arm(arm(guard, 0, {-0.6f, 0.65f, 0.15f}, {0.15f, 1, 0.1f}), 1, {0.6f, 0.65f, 0.15f}, {-0.15f, 1, 0.1f});
            return {{0, guard}, {0.35f, body(up, -6, 0, 0, 0, -10)}, {0.7f, body(lower, -4, 5, 0, 0.03f, -8)}, {1.05f, body(up, -6, -5, 0, 0, -10)}, {1.4f, body(lower, -4, 0, 0, 0.03f, -8)}, {1.75f, body(up, -6, 0, 0, 0, -10)}, {2.4f, guard}};
        }
        default: return {{0, guard}, {1, guard}};
    }
}

static const std::vector<Key>& keys(Move move) {
    static const std::vector<std::vector<Key>>& all = *[] {
        auto* made = new std::vector<std::vector<Key>>;
        for (int i = 0; i < (int)Move::Count; i++) made->push_back(keysOf((Move)i));
        for (auto& list : *made)
            for (auto& key : list) key.pose = mix(key.pose, key.pose, 0);
        return made;
    }();
    return all[(size_t)move];
}

float lengthOf(Move move) { return keys(move).back().at; }
float impactOf(Move move) { return move == Move::Jab ? 0.16f : move == Move::Cross ? 0.24f : move == Move::Hook ? 0.28f : move == Move::Uppercut ? 0.32f : -1; }
bool attack(Move move) { return impactOf(move) > 0; }
bool defence(Move move) { return move >= Move::Block && move <= Move::LeanBack; }
float strengthOf(Move move) { return move == Move::Jab ? 0.7f : move == Move::Cross ? 1.1f : move == Move::Hook ? 1.2f : move == Move::Uppercut ? 1.4f : 0; }

Pose poseOf(Move move, float clock, float breath) {
    auto& all = keys(move);
    Pose p = all.back().pose;
    for (size_t i = 0; i + 1 < all.size(); i++) {
        if (clock >= all[i + 1].at) continue;
        p = mix(all[i].pose, all[i + 1].pose, ease((clock - all[i].at) / (all[i + 1].at - all[i].at)));
        break;
    }
    float bob = std::sin(breath * 5.2f);
    p.drop += 0.014f * (1 + bob), p.lean += bob, p.tilt += 1.6f * std::sin(breath * 2.6f);
    return p;
}

Verdict judge(Move defender, float clock, Move with) {
    if (defender == Move::Block && clock > 0.04f && clock < 0.6f) return Verdict::Blocked;
    bool away = clock > 0.07f && clock < 0.42f;
    if (!away) return Verdict::Clean;
    if (defender == Move::LeanBack) return Verdict::Missed;
    if (defender == Move::SlipLeft || defender == Move::SlipRight) return with == Move::Uppercut ? Verdict::Clean : Verdict::Missed;
    return Verdict::Clean;
}

static float roll(Brain& b) {
    b.luck = b.luck * 1664525u + 1013904223u;
    return float(b.luck >> 8 & 0xFFFF) / 65536;
}
static void begin(Brain& b, Move move) { b.move = move, b.clock = 0; }

static Move punch(Brain& b) {
    float r = roll(b);
    if (b.chain == 0) return r < 0.62f ? Move::Jab : r < 0.82f ? Move::Cross : r < 0.93f ? Move::Hook : Move::Uppercut;
    return r < 0.45f ? Move::Cross : r < 0.78f ? Move::Hook : Move::Uppercut;
}

static void answer(Brain& b) {
    if (roll(b) > 0.22f + 0.5f * b.skill) return;
    float r = roll(b);
    begin(b, r < 0.45f ? Move::Block : r < 0.65f ? Move::SlipLeft : r < 0.85f ? Move::SlipRight : Move::LeanBack);
    b.wait = std::min(b.wait, 0.25f);
}

Step think(Brain& b, const Seen& s, float dt) {
    Step out;
    float before = b.clock;
    b.breath += dt, b.clock += dt * b.pace, b.wait -= dt, b.turnIn -= dt;
    if (b.turnIn <= 0) b.side = roll(b) < 0.5f ? -1 : 1, b.turnIn = 1.5f + 2.5f * roll(b);
    float hit = impactOf(b.move);
    if (hit > 0 && before < hit && b.clock >= hit) out.hit = s.distance <= reach, out.with = b.move;
    if (b.move != Move::Guard && b.clock >= lengthOf(b.move)) begin(b, Move::Guard);
    bool free = b.move == Move::Guard;
    if (!s.threat) b.judged = false;
    else if (!b.judged && free) b.judged = true, answer(b), free = b.move == Move::Guard;
    if (free && b.wait <= 0 && s.distance < reach - 0.15f) {
        begin(b, punch(b));
        b.chain = b.chain < 2 && roll(b) < 0.3f + 0.4f * b.skill ? b.chain + 1 : 0;
        b.wait = b.chain ? lengthOf(b.move) / b.pace + 0.02f : 0.7f + 1.3f * roll(b) * (1.3f - b.skill);
    }
    bool pressing = b.wait < 0.5f || attack(b.move);
    float want = pressing ? 1.2f : 1.85f;
    out.ahead = std::clamp((s.distance - want) * 2.6f, -1.3f, s.distance > 3 ? 2.6f : 1.6f);
    if (std::fabs(s.distance - want) < 0.08f) out.ahead = 0;
    out.aside = b.move == Move::Guard ? 0.55f * (float)b.side : 0;
    if (b.move == Move::HurtHead || b.move == Move::HurtBody) out.ahead = -0.7f, out.aside = 0;
    if (b.move == Move::Win) out.ahead = out.aside = 0;
    return out;
}

void hurt(Brain& b, Move with) {
    if (b.move == Move::Win) return;
    begin(b, with == Move::Uppercut || with == Move::Jab || b.hurtSide ? Move::HurtHead : Move::HurtBody);
    b.hurtSide = !b.hurtSide, b.chain = 0, b.wait = std::max(b.wait, 0.45f);
}
void celebrate(Brain& b) { begin(b, Move::Win); }
}
