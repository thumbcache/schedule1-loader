#include "wreck.hpp"
#include "cars.hpp"
#include "damage_core.hpp"
#include "exhaust.hpp"
#include "sparks.hpp"
#include "garage.hpp"
#include <algorithm>
#include <cmath>

namespace garage {
using HitFn = void (*)(Object*, Object*, Method*);
static HitFn originalHit;

static float massOf(Object* rigidbody) { return il::alive(rigidbody) ? il::value(il::call(rigidbody, "get_mass"), 0.f) : 0; }

static float strengthOf(Object* vehicle, Object* collision) {
    Vec3 speed = il::value(il::call(collision, "get_relativeVelocity"), Vec3{});
    Object* contacts = il::call(collision, "get_contacts");
    size_t count = contacts ? *(size_t*)((char*)contacts + 0x18) : 0;
    if (!count) return 0;
    const float* normal = (const float*)((char*)contacts + 0x20 + 12);
    float along = speed.x * normal[0] + speed.y * normal[1] + speed.z * normal[2];
    if (std::fabs(normal[1]) > 0.75f) along *= 0.4f;
    Object* other = il::call(collision, "get_rigidbody");
    return damage::felt(along, massOf(il::get<Object*>(vehicle, "Rb", nullptr)), il::alive(other) ? std::max(massOf(other), 0.1f) : 0);
}

static void crash(Object* self, Object* collision) {
    static DWORD last;
    if (GetTickCount() - last < 120) return;
    float hard = std::fabs(strengthOf(self, collision));
    if (hard < 2.2f) return;
    last = GetTickCount();
    Object* contacts = il::call(collision, "get_contacts");
    if (!contacts || !*(size_t*)((char*)contacts + 0x18)) return;
    const float *at = (const float*)((char*)contacts + 0x20), *out = at + 3;
    Vec3 speed = il::value(il::call(collision, "get_relativeVelocity"), Vec3{});
    wreck::hit(self, at, out, hard);
    float much = std::min(1.f, hard / 12);
    bool ground = std::fabs(out[1]) > 0.8f;
    sparks::burst({at[0], at[1], at[2]}, {out[0] - speed.x * 0.06f, out[1] + 0.35f, out[2] - speed.z * 0.06f}, (int)((ground ? 8 : 14) + 46 * much));
    exhaust::dust(at[0], at[1], at[2], out[0], out[1] + 0.3f, out[2], 0.3f + 0.7f * much);
}

static void onHit(Object* self, Object* collision, Method* m) {
    static DWORD last;
    if (collision) crash(self, collision);
    if (rulesNow().damage && collision && il::get<bool>(self, "<LocalPlayerIsDriver>k__BackingField", false) && GetTickCount() - last > 500) {
        float change = strengthOf(self, collision);
        if (hurt(change) > 0) last = GetTickCount(), struck(self, change);
    }
    originalHit(self, collision, m);
}

void hookDamage() {
    static bool tried;
    if (tried) return;
    tried = true;
    Method* m = il::method(il::cls("ScheduleOne.Vehicles", "LandVehicle"), "OnCollisionEnter", 1);
    logf("garage: damage hook %s", il::detour(il::code(m), (void*)onHit, (void**)&originalHit) ? "ok" : "failed");
}

struct Numbers { Object* array = nullptr; float* first = nullptr; size_t count = 0; };
static Numbers numbers(Object* mesh, const char* getter) {
    Object* array = il::call(mesh, getter);
    return array ? Numbers{array, (float*)((char*)array + 0x20), *(size_t*)((char*)array + 0x18)} : Numbers{};
}

static Object* dented(Object* mesh, const std::vector<damage::Dent>& dents, damage::Box& box, bool measure) {
    if (!il::alive(mesh) || !il::value(il::call(mesh, "get_isReadable"), false)) return nullptr;
    il::Uncollected still;
    Numbers points = numbers(mesh, "get_vertices"), normals = numbers(mesh, "get_normals");
    if (!points.count) return nullptr;
    if (measure) box = damage::boxOf(points.first, points.count);
    bool shaded = normals.count == points.count;
    if (!damage::press(points.first, shaded ? normals.first : nullptr, points.count, box, dents)) return nullptr;
    Object* copy = il::callStatic(il::cls("UnityEngine", "Object"), "Instantiate", {mesh}, "Object");
    if (!il::alive(copy)) return nullptr;
    il::call(copy, "set_vertices", {points.array});
    if (shaded) il::call(copy, "set_normals", {normals.array});
    return copy;
}

void dentsOn(Object* vehicle, const Car& car, std::vector<Bent>& bent) {
    if (cars::styleOf(vehicle).empty()) return;
    auto dents = damage::dentsOf(car.seed, wear(car.damage));
    auto surfaces = cars::surfacesOf(vehicle);
    std::stable_partition(surfaces.begin(), surfaces.end(), [](auto& s) { return s.material == "paint"; });
    std::vector<Object*> done;
    damage::Box box;
    for (auto& s : surfaces) {
        if (s.wheel || (done.empty() && s.material != "paint") || std::find(done.begin(), done.end(), s.renderer) != done.end()) continue;
        Object* filter = il::call(s.renderer, "GetComponent", {il::typeOf(il::cls("UnityEngine", "MeshFilter"))}, "Type");
        Object* mesh = il::alive(filter) ? il::call(filter, "get_sharedMesh") : nullptr;
        Object* copy = dented(mesh, dents, box, done.empty());
        done.push_back(s.renderer);
        if (!copy) continue;
        bent.emplace_back();
        bent.back().filter.set(filter), bent.back().was.set(mesh), bent.back().copy.set(copy);
        il::call(filter, "set_sharedMesh", {copy});
    }
    static bool told;
    if (!told) told = true, logf("garage: dents on %d of %d body shapes", (int)bent.size(), (int)done.size());
}
}
