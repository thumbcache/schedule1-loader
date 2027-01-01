#pragma once
#include "use_math.hpp"
#include <vector>

namespace moves {
using use::V;

struct Opening {
    V centre, normal;
    float half = 0, low = 0, high = 0;
    bool broken = false, clear = false;
};
struct Approach {
    V entry, way;
    float reach = 0;
};
Opening openingOf(const std::vector<V>& rim, V normal, bool broken, bool clear);
bool passable(const Opening& o);
bool approach(const Opening& o, V feet, V facing, Approach& out);
bool glassBetween(const std::vector<Opening>& all, const Opening& through, const Approach& a, float beyond);
bool goodFloor(float low, float ground);

struct Pass {
    static constexpr float highest = 1.35f;
    bool on = false;
    V start, end, way;
    float reach = 0, length = 0, low = 0, high = 0, eye = 1.7f, time = 0, total = 1, falls = 0.6f;

    void begin(const Opening& o, const Approach& a, V feet, V landing, float eyeHeight);
    V step(float dt);
    V feet() const;
    float share() const { return use::clamp01(time / total); }
    float gone() const { return gone(share()); }
    float dip() const;
    float top() const;
    V refuge() const { return gone() < reach ? start : end; }

private:
    float gone(float u) const { return length * use::ramp(u, 0.2f, 0.96f); }
};
}
