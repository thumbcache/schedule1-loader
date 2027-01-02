#pragma once
#include "use_math.hpp"
#include <vector>

namespace bench {
struct Bolt { float x = 0, y = 0, half = 0.0105f; };
struct Sheet { float left = -0.03f, right = 0.4f, low = 0.1f, high = 0.64f; std::vector<Bolt> bolts; };
struct Input { float x = 0, y = 0, tilt = 0; bool trigger = false, lean = false; };

struct Bench {
    static constexpr float cell = 0.004f, disc = 0.056f, feed = 0.25f, close = 0.03f;
    Sheet sheet;
    int wide = 0, tall = 0;
    std::vector<float> depth, heat;
    float x = 0, y = 0, tilt = 0, press = 0, spin = 0, load = 0, kick = 0;
    bool jammed = false, biting = false;
    int cutThrough = 0, shape = 0;

    void begin(const Sheet& s, float atX, float atY);
    void step(const Input& in, float dt);
    bool severed(int bolt) const;
    float progress(int bolt) const;
    int nearest() const;
    bool open() const;
    float at(float px, float py) const;
};
}
