#include "events_core.hpp"

namespace events {
bool due(Clock& c, bool calm, float dt, unsigned roll) {
    if (!calm || (c.wait -= dt) > 0) return false;
    return c.wait = 420 + (float)(roll % 420), true;
}
Kind pick(Clock& c, int hour, unsigned roll) {
    bool night = hour >= 20 || hour < 5;
    int weights[(int)Kind::Count] = {night ? 4 : 2, night ? 2 : 4, night ? 1 : 3, night ? 3 : 0}, sum = 0;
    if (c.last >= 0) weights[c.last] = 0;
    for (int w : weights) sum += w;
    int at = (int)(roll % (unsigned)sum), i = 0;
    while (at >= weights[i]) at -= weights[i++];
    return c.last = i, (Kind)i;
}
int reward(Kind k, unsigned roll) {
    int step = (int)(roll % 6);
    switch (k) {
        case Kind::Snatch: return 150 + step * 50;
        case Kind::Breakdown: return 120 + step * 30;
        case Kind::Deal: return 800 + step * 300;
        default: return 0;
    }
}
}
