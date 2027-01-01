#include "vault_core.hpp"

namespace moves {
static constexpr float narrow = 0.55f, shortest = 0.8f, straight = 0.8f, body = 0.3f;

Opening openingOf(const std::vector<V>& rim, V normal, bool broken, bool clear) {
    Opening o;
    o.normal = use::unit(normal), o.broken = broken, o.clear = clear;
    if (rim.size() < 3) return o;
    V side = use::unit(use::cross({0, 1, 0}, o.normal), {1, 0, 0});
    float left = 1e9f, right = -1e9f;
    o.low = 1e9f, o.high = -1e9f;
    for (V p : rim) {
        float across = use::dot(p - rim[0], side);
        left = std::min(left, across), right = std::max(right, across);
        o.low = std::min(o.low, p.y), o.high = std::max(o.high, p.y);
        o.centre = o.centre + p * (1.f / rim.size());
    }
    o.half = (right - left) / 2;
    o.centre = o.centre + side * ((left + right) / 2 - use::dot(o.centre - rim[0], side));
    return o;
}

bool passable(const Opening& o) {
    return o.broken && o.clear && std::abs(o.normal.y) < 0.2f && o.half * 2 >= narrow && o.high - o.low >= shortest;
}

bool approach(const Opening& o, V feet, V facing, Approach& out) {
    if (!passable(o)) return false;
    V way = use::unit(V{o.normal.x, 0, o.normal.z});
    if (use::dot(way, facing) < 0) way = -way;
    if (use::dot(way, use::unit(V{facing.x, 0, facing.z})) < straight) return false;
    V side = use::cross({0, 1, 0}, way);
    float reach = use::dot(o.centre - feet, way), across = use::dot(feet - o.centre, side), room = std::max(0.f, o.half - body);
    float want = std::clamp(across, -room, room);
    if (reach < 0.05f || reach > 1.15f || std::abs(across - want) > 0.35f) return false;
    if (o.low - feet.y > Pass::highest || o.low - feet.y < -0.3f || o.high - feet.y < 1) return false;
    V entry = o.centre + side * want;
    entry.y = o.low;
    out = {entry, way, reach};
    return true;
}

static bool crosses(const Opening& o, V from, V way, float length) {
    float slope = use::dot(o.normal, way);
    if (std::abs(slope) < 0.05f) return false;
    float along = use::dot(o.centre - from, o.normal) / slope;
    if (along < 0 || along > length) return false;
    V at = from + way * along, side = use::unit(use::cross({0, 1, 0}, o.normal), {1, 0, 0});
    return std::abs(use::dot(at - o.centre, side)) < o.half && at.y > o.low && at.y < o.high;
}

bool glassBetween(const std::vector<Opening>& all, const Opening& through, const Approach& a, float beyond) {
    V side = use::cross({0, 1, 0}, a.way);
    float width = std::min(0.25f, through.half * 0.8f);
    for (auto& o : all) {
        if (o.broken) continue;
        for (float across : {-width, 0.f, width})
            for (float up : {0.15f, 0.4f, 0.65f, 0.9f}) {
                V from = a.entry - a.way * a.reach + side * across;
                from.y = use::mix(through.low, through.high, up);
                if (crosses(o, from, a.way, a.reach + beyond)) return true;
            }
    }
    return false;
}

bool goodFloor(float low, float ground) { return ground < low + 0.25f && low - ground < 3; }

void Pass::begin(const Opening& o, const Approach& a, V from, V landing, float eyeHeight) {
    *this = {};
    on = true, start = from, end = landing, way = a.way, reach = a.reach, low = o.low, high = o.high, eye = eyeHeight;
    length = std::max(reach + 0.3f, use::dot(end - start, way));
    float climb = std::max(0.f, low - start.y), drop = std::max(0.f, low - end.y);
    total = 0.62f + climb * 0.28f + reach * 0.16f + std::max(0.f, drop - 0.6f) * 0.12f;
    falls = 0;
    while (falls < 0.9f && gone(falls) < reach + 0.22f) falls += 0.01f;
}

float Pass::top() const { return std::max({low + 0.05f, start.y, end.y}); }

V Pass::feet() const {
    float u = share(), far = gone(u);
    float sideways = use::ramp(far, 0, reach);
    V across = (end - start) - way * use::dot(end - start, way);
    across.y = 0;
    V at = start + way * far + across * sideways;
    at.y = u < falls ? use::mix(start.y, top(), use::ramp(u, 0, std::min(0.34f, falls))) : use::mix(top(), end.y, use::ramp(u, falls, 1));
    return u >= 1 ? end : at;
}

V Pass::step(float dt) {
    time += std::max(0.f, dt);
    if (time >= total) on = false;
    return feet();
}

float Pass::dip() const {
    float far = gone(), inside = use::ramp(far, reach - 0.65f, reach - 0.2f) * (1 - use::ramp(far, reach + 0.25f, reach + 0.6f));
    return std::max(0.f, feet().y + eye - (high - 0.18f)) * inside;
}
}
