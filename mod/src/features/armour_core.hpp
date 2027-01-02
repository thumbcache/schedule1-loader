#pragma once
#include <algorithm>
#include <cmath>
#include <map>
#include <string>

namespace armour {
constexpr float share = 0.45f, strength = 150;

struct Hit { float damage = 0; bool wornOut = false; };
class Vests {
public:
    Hit take(const std::string& who, float damage, bool worn, int day) {
        if (!worn || !(damage > 0) || !std::isfinite(damage)) return {damage, false};
        Vest& v = all[who];
        if (v.day != day) v = {day, strength};
        if (v.left <= 0) return {damage, false};
        float held = std::min(damage * share, v.left);
        v.left -= held;
        if (v.left < 0.01f) v.left = 0;
        return {damage - held, v.left <= 0};
    }
    float left(const std::string& who, int day) const {
        auto it = all.find(who);
        return it == all.end() || it->second.day != day ? strength : it->second.left;
    }
    void clear() { all.clear(); }

private:
    struct Vest { int day = 0; float left = strength; };
    std::map<std::string, Vest> all;
};
}
