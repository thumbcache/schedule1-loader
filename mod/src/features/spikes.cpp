#include "crime.hpp"
#include "models.hpp"
#include "module.hpp"
#include "places_build.hpp"
#include "police.hpp"
#include "raid_road.hpp"
#include "wreck.hpp"
#include <cmath>
#include <utility>

namespace spikes {
struct Strip { il::Held made; bool tried = false; };
static Strip strips[4][2];
static float beat, calm = 99;

static Object* checkpoint(int where) {
    Object* all = il::singleton(il::cls("ScheduleOne.Law", "CheckpointManager"));
    Object* c = all ? il::call(all, "GetCheckpoint", {&where}) : nullptr;
    return il::alive(c) ? c : nullptr;
}
static void drop(Strip& s) {
    if (il::alive(s.made.object)) il::callStatic(il::cls("UnityEngine", "Object"), "Destroy", {s.made.object}, "Object");
    s.made.set(nullptr), s.tried = false;
}

static bool lay(Strip& s, Object* block, int side) {
    s.tried = true;
    Object* t = places::transformOf(block);
    float way = side ? 1.f : -1.f;
    auto world = [&](Vec3 in) { return il::value(il::call(t, "TransformPoint", {&in}, "Vector3"), Vec3{}); };
    Vec3 middle = world({-way * 2.75f, 1.2f, way * 11.5f}), fore = world({-way * 2.75f, 1.2f, way * 12.5f}), end = world({-way * 4.75f, 1.2f, way * 11.5f}), a, b, c;
    if (!road::ground(middle, 3, a) || !road::ground(fore, 3, b) || !road::ground(end, 3, c)) return false;
    Object *mesh = models::mesh("street/spike_strip.mesh"), *steel = places::paint("farm_steel"), *dark = places::paint("bag_black"), *yellow = places::paint("paint-d9a514");
    Object* made = mesh && steel && dark && yellow ? models::attach(t, "leet spikes", mesh, {steel, dark, yellow}, 0) : nullptr;
    if (!made) return false;
    Vec3 f = b - a, r = c - a, up{f.y * r.z - f.z * r.y, f.z * r.x - f.x * r.z, f.x * r.y - f.y * r.x};
    if (up.y < 0) up = up * -1.f;
    Quat turn = il::value(il::callStatic(il::cls("UnityEngine", "Quaternion"), "LookRotation", {&f, &up}, "Vector3,Vector3"), Quat{});
    Vec3 at = a + Vec3{0, 0.005f, 0};
    il::call(places::transformOf(made), "SetPositionAndRotation", {&at, &turn});
    s.made.set(made);
    logf("spikes: laid %.0f m in front of a roadblock", road::flat(at, road::spotOf(block)));
    return true;
}

static void touch(Object* car) {
    auto wheels = il::list(il::call(car, "get_Wheels"));
    for (auto& pair : strips)
        for (auto& s : pair) {
            if (!il::alive(s.made.object)) continue;
            Object* t = places::transformOf(s.made.object);
            for (Object* w : wheels) {
                if (!il::alive(w)) continue;
                Vec3 at = road::spotOf(w), in = il::value(il::call(t, "InverseTransformPoint", {&at}, "Vector3"), Vec3{0, 99, 0});
                if (std::fabs(in.x) < 2.75f && std::fabs(in.z) < 0.42f && in.y > -0.3f && in.y < 0.65f) wreck::prick(car, {at.x, at.y, at.z});
            }
        }
}

static void tick(const Frame& f) {
    if (!il::alive(f.player) || f.paused) return;
    Object* car = f.move ? il::get<Object*>(f.move, "<CurrentVehicle>k__BackingField", nullptr) : nullptr;
    if (il::alive(car) && il::get<bool>(car, "<LocalPlayerIsDriver>k__BackingField", false)) touch(car);
    if ((beat += f.dt) < 0.5f) return;
    float dt = std::exchange(beat, 0.f);
    calm = crime::stars() >= 2 && crime::options.roadblocks ? 0 : calm + dt;
    for (int i = 0; i < 4; i++) {
        Object* block = calm < 20 ? checkpoint(i) : nullptr;
        bool up = block && il::value(il::call(block, "get_ActivationState"), 0) == 1 && road::flat(road::spotOf(block), road::spotOf(f.player)) < 260;
        for (int side = 0; side < 2; side++) {
            Strip& s = strips[i][side];
            if (!up) drop(s);
            else if (!s.tried && calm == 0) lay(s, block, side);
        }
    }
}

static void leave() {
    for (auto& pair : strips)
        for (auto& s : pair) drop(s);
    beat = 0, calm = 99;
}
}

extern const Module spikesModule;
const Module spikesModule{.name = "Spike strips", .tick = spikes::tick, .leave = spikes::leave};
