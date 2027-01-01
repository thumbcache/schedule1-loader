#include "camera_cast.hpp"
#include "module.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "weapons.hpp"
#include <cmath>
#include <set>

namespace probe {
static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static std::string nameOf(Object* o) { return il::alive(o) ? il::text(il::call(o, "get_name")) : "none"; }

static std::string pathOf(Object* t) {
    std::string path;
    for (int i = 0; il::alive(t) && i < 9; i++) path = nameOf(t) + (path.empty() ? "" : "/" + path), t = il::call(t, "get_parent");
    return path;
}

static bool seen(Object* t) {
    bool hidden = false;
    for (int i = 0; il::alive(t) && i < 3; i++) {
        Object* r = il::call(t, "GetComponentInChildren", {il::typeOf(unity("Renderer")), &hidden}, "Type,Boolean");
        if (il::alive(r) && il::value(il::call(r, "get_enabled"), false)) return true;
        t = il::call(t, "get_parent");
    }
    return false;
}

static void line(const char* what, Object* collider) {
    struct Bounds { Vec3 middle, half; };
    Object* t = camera::transformOf(collider);
    Object* o = il::alive(t) ? il::call(t, "get_gameObject") : nullptr;
    if (!o) return;
    Bounds b = il::value(il::call(collider, "get_bounds"), Bounds{});
    logf("report: %s %s | layer %d | trigger %d | visible %d | at %.1f %.1f %.1f | size %.1f %.1f %.1f", what, pathOf(t).c_str(), il::value(il::call(o, "get_layer"), -1),
        il::value(il::call(collider, "get_isTrigger"), false), seen(t), b.middle.x, b.middle.y, b.middle.z, b.half.x * 2, b.half.y * 2, b.half.z * 2);
}

static std::vector<Object*> touching(camera::V at, float wide) {
    camera::V half{wide, 1, wide};
    camera::Q turn;
    int mask = ~0, triggers = 1;
    return il::array(il::callStatic(unity("Physics"), "OverlapBox", {&at, &half, &turn, &mask, &triggers}));
}

static void write(const Frame& f) {
    using camera::V;
    Object* eye = camera::transformOf(f.camera);
    if (!eye) return;
    V from = camera::vec(eye, "get_position"), way = use::turn(camera::quat(eye, "get_rotation"), {0, 0, 1});
    logf("report: at %.2f %.2f %.2f, looking %.2f %.2f %.2f", from.x, from.y, from.z, way.x, way.y, way.z);
    std::set<Object*> told;
    for (Object* c : touching(from - V{0, 0.6f, 0}, 0.9f))
        if (il::alive(c) && told.size() < 60 && told.insert(c).second) line("near", c);
    for (float step = 1; step <= 12; step += 1)
        for (Object* c : touching(from + way * step, 0.25f))
            if (il::alive(c) && told.size() < 110 && told.insert(c).second) line("ahead", c);
    weapons::say("Report written. Say what is wrong here.");
}

static void tick(const Frame& f) {
    static bool was;
    bool down = f.focused && (GetAsyncKeyState(VK_F9) & 0x8000);
    if (down && !was && il::alive(f.camera)) write(f);
    was = down;
}
}

extern const Module probeModule;
const Module probeModule = {.name = "Report", .tick = probe::tick};
