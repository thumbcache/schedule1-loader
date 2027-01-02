#pragma once
#include "cardoor_core.hpp"

namespace wreck {
using use::V;
struct Blow { V at, way; float radius = 0.3f, depth = 0.05f; };
struct State {
    float engine = 0;
    bool flat[4] = {}, ajar[2] = {};
    bool any() const { return engine > 0 || flat[0] || flat[1] || flat[2] || flat[3] || ajar[0] || ajar[1]; }
};
struct Hit { V at, way; float change = 0; V half; };
struct Told { int burst = -1, door = -1; bool steam = false, smoke = false; };
struct Pull { float yaw = 0, slow = 0; };

inline constexpr float steamFrom = 0.35f, smokeFrom = 0.65f;
Blow blowOf(const Hit& h);
Told take(State& s, const Hit& h, float dice);
int bend(cardoor::Shape& s, const std::vector<Blow>& blows);
Pull pullOf(const State& s, float speed);
int wheelNear(V at, const V* wheels, int count, float reach);
}
