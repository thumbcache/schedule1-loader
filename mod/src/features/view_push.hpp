#pragma once
#include <cmath>

namespace view {
struct Two { float x = 0, y = 0; bool any() const { return x != 0 || y != 0; } };

struct Push {
    Two given;
    bool owns(Two field) const { return given.any() && std::abs(field.x - given.x) < 1e-5f && std::abs(field.y - given.y) < 1e-5f; }
    bool foreign(Two field) const { return field.any() && !owns(field); }
    Two take(Two field) {
        bool own = owns(field);
        given = {};
        return own ? Two{} : field;
    }
    Two give(Two amount) { return given = amount; }
};
inline bool stray(Two field, bool gameFocuses, const Push& push) { return field.any() && !gameFocuses && !push.owns(field); }
}
