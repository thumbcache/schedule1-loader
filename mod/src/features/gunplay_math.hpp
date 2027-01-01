#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace feel {
constexpr float degrees = 57.29578f;

struct V {
    float x = 0, y = 0, z = 0;
    V operator+(V o) const { return {x + o.x, y + o.y, z + o.z}; }
    V operator-(V o) const { return {x - o.x, y - o.y, z - o.z}; }
    V operator*(float s) const { return {x * s, y * s, z * s}; }
};
struct Q { float x = 0, y = 0, z = 0, w = 1; };
struct Aim { float x = 0, y = 0; };

inline float size(V a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
inline float smooth(float t) {
    t = std::clamp(t, 0.f, 1.f);
    return t * t * (3 - 2 * t);
}
inline float toward(float from, float to, float rate, float dt) { return to + (from - to) * std::exp(-rate * dt); }
inline V toward(V from, V to, float rate, float dt) { return to + (from - to) * std::exp(-rate * dt); }
inline V mix(V a, V b, float t) { return a + (b - a) * t; }

inline Q operator*(Q a, Q b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Q inverse(Q q) { return {-q.x, -q.y, -q.z, q.w}; }
inline Q unit(Q q) {
    float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return l > 1e-6f ? Q{q.x / l, q.y / l, q.z / l, q.w / l} : Q{};
}
inline V turn(Q q, V v) {
    Q r = q * Q{v.x, v.y, v.z, 0} * inverse(q);
    return {r.x, r.y, r.z};
}
inline Q euler(V d) {
    float x = d.x / degrees / 2, y = d.y / degrees / 2, z = d.z / degrees / 2;
    return Q{0, std::sin(y), 0, std::cos(y)} * Q{std::sin(x), 0, 0, std::cos(x)} * Q{0, 0, std::sin(z), std::cos(z)};
}
inline Q mix(Q a, Q b, float t) {
    float dot = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w, s = dot < 0 ? -1.f : 1.f;
    dot = std::min(std::abs(dot), 1.f);
    float angle = std::acos(dot), p = 1 - t, q = t;
    if (angle > 1e-3f) p = std::sin(p * angle) / std::sin(angle), q = std::sin(t * angle) / std::sin(angle);
    q *= s;
    return unit({a.x * p + b.x * q, a.y * p + b.y * q, a.z * p + b.z * q, a.w * p + b.w * q});
}
inline float angleBetween(Q a, Q b) {
    float dot = std::abs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
    return 2 * std::acos(std::min(dot, 1.f)) * degrees;
}

inline void springStep(float& x, float& v, float target, float w, float damping, float dt) {
    float wd = w * std::sqrt(1 - damping * damping), e = std::exp(-damping * w * dt);
    float c = std::cos(wd * dt), s = std::sin(wd * dt), a = x - target, b = (v + damping * w * a) / wd;
    x = target + e * (a * c + b * s);
    v = e * (wd * (b * c - a * s) - damping * w * (a * c + b * s));
}

struct Spring {
    float w = 12, damping = 0.7f;
    V x, v;
    void step(V target, float dt) {
        springStep(x.x, v.x, target.x, w, damping, dt);
        springStep(x.y, v.y, target.y, w, damping, dt);
        springStep(x.z, v.z, target.z, w, damping, dt);
    }
    void push(V peak) {
        float root = std::sqrt(1 - damping * damping);
        v = v + peak * (w * std::exp(damping / root * std::acos(damping)));
    }
    void rest() { x = v = {}; }
};

struct Recoil {
    static constexpr float climbRate = 24, returnRate = 9;
    Aim pending, owed;
    float since = 10, hold = 0.12f;

    void shot(Aim kick, float recovery, float holdFor) {
        pending.x += kick.x, pending.y += kick.y;
        owed.x += kick.x * recovery, owed.y += kick.y * recovery;
        since = 0, hold = holdFor;
    }
    static void correct(float& owed, float player) {
        if (owed * player < 0) owed = std::abs(player) >= std::abs(owed) ? 0 : owed + player;
    }
    Aim step(float dt, Aim player) {
        correct(owed.x, player.x), correct(owed.y, player.y);
        float up = 1 - std::exp(-climbRate * dt);
        Aim out{pending.x * up, pending.y * up};
        pending.x -= out.x, pending.y -= out.y;
        float active = std::clamp(since + dt - hold, 0.f, dt), back = 1 - std::exp(-returnRate * active);
        since += dt;
        out.x -= owed.x * back, out.y -= owed.y * back;
        owed.x -= owed.x * back, owed.y -= owed.y * back;
        return out;
    }
    void blocked(float up) { owed.y = std::max(0.f, owed.y - up); }
    void clear() { pending = owed = {}, since = 10; }
    bool busy() const { return std::abs(pending.x) + std::abs(pending.y) + std::abs(owed.x) + std::abs(owed.y) > 1e-4f; }
};

inline uint32_t seedOf(const std::string& id) {
    uint32_t h = 2166136261u;
    for (unsigned char c : id) h = (h ^ c) * 16777619u;
    return h;
}

struct Feel { float view = 0.5f, recovery = 0.88f, gun = 0.6f, shake = 0.4f, punch = 0.35f, burst = 0.38f; };
inline constexpr Feel tuned;

inline float settled(int shot, bool automatic) { return automatic ? tuned.burst + (1 - tuned.burst) * std::exp(-float(shot) * 0.28f) : 1.f; }

inline float recoveryOf(float own) { return std::max(own, tuned.recovery); }

inline Aim patternAt(uint32_t seed, int shot, float climb, float side) {
    float phase = float(seed % 628) / 100, n = float(shot);
    float drift = std::sin(n * 0.55f + phase) * 0.65f + std::sin(n * 1.9f + phase * 2.3f) * 0.35f;
    float up = 0.72f + 0.28f / (1 + n * 0.35f) + 0.1f * std::sin(n * 2.4f + phase);
    return {side * drift * std::min(1.f, 0.4f + n * 0.25f), climb * up};
}

struct Pose {
    V move, turn;
    Pose operator+(Pose o) const { return {move + o.move, turn + o.turn}; }
    Pose operator*(float s) const { return {move * s, turn * s}; }
};

struct Key { float at; Pose pose; };

template <int N> Pose play(const Key (&keys)[N], float t) {
    if (t <= keys[0].at || t >= keys[N - 1].at) return {};
    int i = 0;
    while (i < N - 2 && t > keys[i + 1].at) i++;
    float k = smooth((t - keys[i].at) / (keys[i + 1].at - keys[i].at));
    return keys[i].pose * (1 - k) + keys[i + 1].pose * k;
}

constexpr Key inspectKeys[] = {
    {0, {}},
    {0.45f, {{-0.008f, 0.006f, 0.002f}, {-8, -22, 14}}},
    {1.15f, {{-0.009f, 0.007f, 0.002f}, {-10, -28, 20}}},
    {1.80f, {{-0.004f, 0.008f, 0.004f}, {-8, 14, -18}}},
    {2.50f, {{-0.004f, 0.008f, 0.004f}, {-6, 18, -22}}},
    {3.05f, {}},
};
constexpr float inspectTime = 3.05f;

inline Pose bobAt(float phase, float amount) {
    float side = std::sin(phase), step = std::cos(phase * 2);
    return {{side * 0.0009f * amount, (step - 1) * 0.0005f * amount, 0}, {step * 0.25f * amount, side * 0.35f * amount, -side * 0.5f * amount}};
}

inline Pose breathAt(float seconds, float amount) {
    float slow = std::sin(seconds * 1.35f), other = std::sin(seconds * 0.83f + 1.1f);
    return {{other * 0.0001f * amount, slow * 0.0002f * amount, 0}, {slow * -0.18f * amount, other * 0.14f * amount, 0}};
}

struct Frame3 { V position; Q rotation; float scale = 1; };

struct Rig {
    V restMove;
    Q restTurn;
    V hand;
    float scale = 0.25f;
};

inline Frame3 place(const Rig& rig, V baseMove, Q baseTurn, Pose extra) {
    V arm = turn(baseTurn, rig.hand * rig.scale), hand = baseMove + arm, pivot = hand + V{0, -0.008f, -0.045f};
    Q add = euler(extra.turn), rotation = unit(add * baseTurn);
    V moved = pivot + turn(add, hand - pivot) + extra.move;
    return {moved - turn(rotation, rig.hand * rig.scale), rotation, rig.scale};
}
}
