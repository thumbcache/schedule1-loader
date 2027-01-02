#include "security_core.hpp"

namespace security {
bool Temper::hear(float away, bool seen) {
    if (away > (seen ? hears : notices)) return false;
    bool fresh = left <= 0;
    left = anger;
    return fresh;
}
bool Temper::step(float away, bool beaten, float dt) {
    if (left <= 0) return false;
    left = beaten || away > gives ? 0 : left - dt;
    return left <= 0;
}
int guardsAt(int clock, int most) { return clock >= 2000 || clock < 600 ? most : most > 1 ? most - 1 : most; }
}
