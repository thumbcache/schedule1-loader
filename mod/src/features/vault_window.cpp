#include "vault_window.hpp"
#include "camera_cast.hpp"
#include "glass_break.hpp"
#include "moves_ledge.hpp"
#include <map>

namespace moves {
static V plain(Vec3 p) { return {p.x, p.y, p.z}; }

static Opening read(const panes::Pane& pane, bool broken) {
    std::vector<V> rim;
    for (Vec3 p : pane.rim) rim.push_back(plain(p));
    return openingOf(rim, plain(pane.normal), broken, pane.flags & panes::Open);
}

static bool beside(const panes::Group& g, V feet) { return use::length(plain(g.centre) - feet) < g.radius + 3; }

static bool fixed(const panes::Group& g, const panes::Pane& pane) { return pane.owner < g.refs.size() && !g.refs[pane.owner].moves; }

static bool choose(V feet, V facing, Opening& best, Approach& path) {
    path.reach = 99;
    for (auto& b : panes::bodies()) {
        if (b->group < 0 || b->failed || !beside(panes::data().groups[b->group], feet)) continue;
        for (auto& s : b->sites) {
            if (!panes::holeOpen(s) || !s.pane || !fixed(panes::data().groups[b->group], *s.pane)) continue;
            Opening o = read(*s.pane, true);
            Approach a;
            if (approach(o, feet, facing, a) && a.reach < path.reach) best = o, path = a;
        }
    }
    return path.reach < 99;
}

static std::vector<Opening> glassBeside(V feet) {
    std::map<int, const panes::Body*> known;
    for (auto& b : panes::bodies())
        if (b->group >= 0 && !b->failed) known[b->group] = b.get();
    std::vector<Opening> out;
    auto& groups = panes::data().groups;
    for (int i = 0; i < (int)groups.size(); i++) {
        if (!beside(groups[i], feet)) continue;
        auto body = known.find(i);
        for (size_t k = 0; k < groups[i].panes.size(); k++) {
            if (!fixed(groups[i], groups[i].panes[k])) continue;
            bool broken = body != known.end() && k < body->second->sites.size() && panes::holeOpen(body->second->sites[k]);
            out.push_back(read(groups[i].panes[k], broken));
        }
    }
    return out;
}

static bool landing(const Opening& o, const Approach& a, V feet, float tall, float radius, V& found) {
    V side = use::cross({0, 1, 0}, a.way);
    float middle = (o.high - o.low) / 2;
    V before = a.entry - a.way * a.reach + V{0, middle, 0};
    if (a.reach > 0.5f && camera::sphere(before, a.way, 0.15f, a.reach - 0.45f, camera::SolidBody).any) return false;
    for (float beyond : {0.85f, 1.05f, 0.7f, 1.3f, 0.6f})
        for (float across : {0.f, 0.3f, -0.3f}) {
            V over = a.entry + a.way * beyond + side * across + V{0, 0.6f, 0};
            camera::Hit ground = camera::ray(over, {0, -1, 0}, 3.6f, camera::SolidLedge);
            if (!ground.any || ground.normal.y < 0.75f || !goodFloor(o.low, ground.point.y)) continue;
            V at = ground.point;
            if (!roomAt(at, tall, radius)) continue;
            V from = a.entry + a.way * 0.42f + V{0, middle, 0}, to = at;
            to.y = from.y;
            float length = use::length(to - from);
            if (length > 0.05f && camera::sphere(from, use::unit(to - from), 0.18f, length, camera::SolidBody).any) continue;
            if (inClosedProperty(feet + V{0, 0.9f, 0}, at + V{0, 0.5f, 0})) continue;
            return found = at, true;
        }
    return false;
}

bool findWindow(V feet, V facing, float tall, float radius, float eye, Pass& out) {
    Opening o;
    Approach a;
    V floor;
    if (!choose(feet, facing, o, a) || !landing(o, a, feet, tall, radius, floor)) return false;
    if (glassBetween(glassBeside(feet), o, a, use::dot(floor - a.entry, a.way) + 0.1f)) return false;
    out.begin(o, a, feet, floor, eye);
    return true;
}
}
