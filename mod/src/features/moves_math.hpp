#pragma once
#include "moves_body.hpp"

namespace moves {
inline float toward(float from, float to, float rate, float dt) { return to + (from - to) * std::exp(-rate * dt); }
inline V flat(V v) { return {v.x, 0, v.z}; }
inline float angleBetween(V a, V b) { return std::acos(std::clamp(use::dot(use::unit(a), use::unit(b)), -1.f, 1.f)) / use::turnsToRadians; }

struct Slide {
    static constexpr float least = 3.4f, stop = 1.6f, gain = 1.08f, most = 9.5f, longest = 1.5f, rest = 0.25f;
    bool on = false;
    V way;
    float speed = 0, time = 0, wait = 0;

    bool start(V velocity) {
        float now = use::length(flat(velocity));
        if (on || wait > 0 || now < least) return false;
        on = true, way = use::unit(flat(velocity)), speed = std::min(now * gain, most), time = 0;
        return true;
    }
    void end() {
        if (on) wait = rest;
        on = false;
    }
    void step(V wish, V ground, float dt) {
        wait = std::max(0.f, wait - dt);
        if (!on) return;
        float slope = std::clamp(use::dot(use::unit(ground), way), -0.5f, 0.5f);
        speed = std::min(speed + std::max(0.f, slope) * 7 * dt, most);
        V side = use::cross({0, 1, 0}, way);
        way = use::unit(way + side * (std::clamp(use::dot(wish, side), -1.f, 1.f) * 0.7f * dt));
        time += dt;
        if (speed < stop || time > longest) end();
    }
};

struct Ledge {
    float height = 0, reach = 0, past = 0;
    bool over = false;
};
struct Vault {
    static constexpr float lowest = 0.42f, highest = 2.3f, clearance = 0.06f;
    bool on = false;
    float height = 0, along = 0, time = 0, stuck = 0, risen = 0, gone = 0;

    static bool fits(const Ledge& l) { return l.height >= lowest && l.height <= highest && l.reach < 1.05f; }
    void start(const Ledge& l) { *this = {true, l.height + clearance, l.reach + (l.over ? l.past + 0.45f : 0.42f)}; }
    float upSpeed() const { return use::mix(3.4f, 2.3f, use::ramp(height, 0.6f, 2.3f)); }
    V step(V moved, float dt) {
        risen += moved.y, gone += moved.z, time += dt;
        bool up = risen < height - 0.01f;
        stuck = std::abs(moved.y) + std::abs(moved.z) < 0.2f * dt ? stuck + dt : 0;
        if (gone >= along - 0.01f || stuck > 0.25f || time > 2.4f) on = false;
        if (!on) return {};
        float gather = use::mix(0.3f, 1, use::ramp(time, 0, 0.12f)), settle = 0.45f + (height - risen) * 11;
        float rise = up ? std::min({upSpeed() * gather, settle, (height - risen) / std::max(dt, 0.001f)}) : 0;
        float beside = use::ramp(risen, height * 0.75f, height);
        float forward = std::min(2.6f * beside, (along - gone) / std::max(dt, 0.001f));
        return {0, rise, forward};
    }
    float share() const { return use::clamp01((risen / std::max(0.1f, height) + gone / std::max(0.1f, along)) / 2); }
};

struct Tackle {
    static constexpr float range = 1.95f, windup = 0.45f, lost = 2.5f, dodge = 45, run = 3.6f;
    enum State { Calm, Lunge, Missed, Caught };
    State state = Calm;
    float time = 0, wait = 0, beside = 0;
    V heading;

    State step(float distance, V velocity, bool allowed, float chance, float roll, float dt) {
        wait = std::max(0.f, wait - dt), time += dt;
        V way = flat(velocity);
        bool running = use::length(way) > run;
        if (state == Lunge) return allowed ? lunge(distance, way) : (state = Calm);
        state = Calm;
        beside = allowed && running && distance < range ? beside + dt : 0;
        if (beside < 0.2f || wait > 0) return state;
        beside = 0;
        if (roll >= chance) return wait = 1.5f, state;
        heading = way, time = 0;
        return state = Lunge;
    }
    State lunge(float distance, V way) {
        bool turned = use::length(way) > 1.5f && angleBetween(way, heading) > dodge;
        if (turned || distance > lost) return wait = 5, state = Missed;
        if (time < windup) return state;
        return wait = 20, state = Caught;
    }
};

struct Fall {
    static constexpr float down = 0.5f, extra = 4, rising = 0.75f;
    bool on = false;
    float time = 0, up = 0, least = 1.9f;
    void start(float seconds) { *this = {true, 0, 0, seconds}; }
    void rise() { if (on && up <= 0) up = 0.0001f; }
    bool step(bool held, float dt) {
        if (!on) return false;
        time += dt;
        if (up > 0 || (time > least && !held) || time > least + extra) up += dt;
        if (up >= rising) on = false;
        return on;
    }
    float lying() const { return use::ramp(time, 0.05f, down) * (1 - use::ramp(up, 0, rising)); }
};

struct Ladder {
    float rung = 0.3f, height = 0, distance = 0.42f, side = 0.2f, settle = 0, top = 9;
};
Figure sliding(float time, float lean);
Figure climbing(const Ladder& l);
enum class Over { Hands, Speed, Through, Hurdle, Count };
Figure slipping(float sill, float beyond, float share, bool left, float ground = 0);
Figure vaulting(float height, float reach, float risen, float share, Over over = Over::Hands);
Over overFor(float height, float speed, int roll);
enum class Pace { Stand, Walk, Jog, Run };
constexpr int styles = 4, jumps = 4;
struct Gait {
    Pace pace = Pace::Stand;
    int style = 0;
    float phase = 0, speed = 0;
    V way{0, 0, 1};
};
float strideOf(Pace pace, float speed);
Pace paceFor(float speed, Pace before);
Figure striding(const Gait& g);
Figure jumping(int style, float time, float rise, float speed);
Figure mirrored(const Figure& f);
Figure fallen(float down, float time);
Figure lunging(float time, V victim);
Figure mixed(const Figure& a, const Figure& b, float t);
inline float settling(const Figure& last, bool slow) { return slow ? use::mix(0.24f, 0.5f, use::ramp(0.96f - last.hips.y, 0, 0.45f)) : 0.16f; }
}
