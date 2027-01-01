#pragma once
#include <algorithm>
#include <cmath>
#include <utility>

namespace nights {
struct Press {
    bool down = false, spent = false;
    bool step(bool game, bool aimed, bool button) {
        bool before = std::exchange(down, button), fresh = button && !before;
        if (!game && !button) return spent = false;
        if (spent || !(game || (aimed && fresh))) return false;
        return spent = true;
    }
};

struct Often {
    double next = 0;
    bool now(double seconds) {
        if (seconds < next) return false;
        next = seconds + 60;
        return true;
    }
};

inline bool rayBox(const float from[3], const float way[3], const float middle[3], const float size[3], float grow, float& away) {
    float first = 0, last = 1e9f;
    for (int i = 0; i < 3; i++) {
        float low = middle[i] - size[i] / 2 - grow - from[i], high = middle[i] + size[i] / 2 + grow - from[i];
        if (std::fabs(way[i]) < 1e-6f) {
            if (low > 0 || high < 0) return false;
            continue;
        }
        float a = low / way[i], b = high / way[i];
        first = std::max(first, std::min(a, b)), last = std::min(last, std::max(a, b));
    }
    away = first;
    return first <= last;
}
}
