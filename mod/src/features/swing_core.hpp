#pragma once
#include <algorithm>

namespace insides {
struct Burst {
    float at = 0, speed = 0, wait = 0;
    bool on = false;
    void start(float from, float push, float later) { at = from, speed = push, wait = later, on = true; }
    float step(float dt) {
        if (!on) return 0;
        if (wait > 0) return wait -= dt, 0;
        float hit = 0;
        for (float left = std::min(dt, 0.1f); left > 0; left -= 0.005f) {
            float t = std::min(left, 0.005f);
            speed += 9 * t, at += speed * t;
            if (at < 1) continue;
            at = 1;
            hit = std::max(hit, speed);
            speed *= -0.42f;
            if (speed > -0.35f) return on = false, hit;
        }
        return hit;
    }
};
}
