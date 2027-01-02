#include "moves_ledge.hpp"

namespace moves {
using camera::Hit;
using camera::ray;
using camera::SolidBody;
using camera::SolidLedge;

static bool forbidden(V from, V way, const Hit& any, float length) {
    Hit wall = ray(from, way, length, SolidLedge);
    return !wall.any || wall.distance > any.distance + 0.04f;
}

bool inClosedProperty(V start, V end) {
    static Class* c = il::cls("ScheduleOne.Property", "Property");
    Object* all = nullptr;
    if (!c || !il::getStatic(c, "UnownedProperties", &all)) return true;
    for (Object* p : il::list(all)) {
        if (!il::alive(p) || !il::value(il::call(p, "DoBoundsContainPoint", {&end}), false)) continue;
        if (!il::value(il::call(p, "DoBoundsContainPoint", {&start}), false)) return true;
    }
    return false;
}

struct Front { float high = 0, clear = 0, distance = 0; V normal; };
static bool scanFront(V feet, V way, float radius, Front& f) {
    static constexpr float step = 0.12f, reachable = 0.78f, open = 0.5f;
    for (float h = 0.3f; h <= Vault::highest + open + step; h += step) {
        V from = feet + V{0, h, 0};
        Hit hit = ray(from, way, radius + reachable, SolidBody);
        if (!hit.any || (f.high > 0 && hit.distance > f.distance + 0.55f)) {
            if (f.high > 0 && f.clear == 0) f.clear = h;
            if (f.clear > 0 && h - f.clear > open) return true;
            continue;
        }
        if (std::abs(hit.normal.y) > 0.6f || use::dot(hit.normal, way) > -0.4f || forbidden(from, way, hit, radius + reachable)) return false;
        if (f.high == 0) f.distance = hit.distance, f.normal = hit.normal;
        f.high = h, f.clear = 0, f.distance = std::min(f.distance, hit.distance);
    }
    return f.high > 0 && f.clear > 0;
}

bool roomAt(V feet, float tall, float radius) {
    return camera::roomFor(feet + V{0, radius + 0.04f, 0}, feet + V{0, tall - radius, 0}, radius - 0.03f);
}

bool findLedge(V feet, V way, float tall, float radius, Ledge& found) {
    Front front;
    if (!scanFront(feet, way, radius, front)) return false;
    V inside = feet + way * (front.distance + 0.06f);
    Hit top = ray(inside + V{0, front.clear, 0}, {0, -1, 0}, front.clear - front.high + 0.1f, SolidLedge);
    if (top.any && top.normal.y < 0.6f) return false;
    found = {top.any ? top.point.y - feet.y : front.clear, std::max(0.f, front.distance - radius), 0, false};
    if (!Vault::fits(found)) return false;
    float raised = found.height + Vault::clearance;
    V beyond = feet + way * (front.distance + 0.55f) + V{0, raised + 0.1f, 0};
    Hit ground = ray(beyond, {0, -1, 0}, raised + 4.5f, SolidLedge);
    if (!ground.any) return false;
    found.over = beyond.y - ground.point.y > 0.5f, found.past = found.over ? 0.3f : 0;
    V up = feet + V{0, raised, 0}, end = up + way * (found.reach + (found.over ? found.past + 0.45f : 0.42f));
    if (!roomAt(up, tall, radius) || !roomAt(use::mix(up, end, 0.5f), tall, radius) || !roomAt(end, tall, radius)) return false;
    return !inClosedProperty(feet + V{0, 0.9f, 0}, end + V{0, 0.5f, 0});
}
}
