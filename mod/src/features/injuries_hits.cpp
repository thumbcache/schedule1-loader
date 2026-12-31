#include "injuries.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include <map>

namespace injuries {
struct Car {
    il::Held vehicle, shape;
    V centre, half{0.95f, 0.75f, 2.2f};
    Contact contact;
};
static std::map<void*, Car> cars;
static float sinceSearch = 9;
static V stoodAt;
static bool stood;
static constexpr float noticed = 45, dropped = 60;

static V vec(Object* t, const char* getter) { return il::value(il::call(t, getter), V{}); }
static Object* transformOf(Object* o) {
    Object* t = il::alive(o) ? il::call(o, "get_transform") : nullptr;
    return il::alive(t) ? t : nullptr;
}

static void drop(Car& c) { c.vehicle.set(nullptr), c.shape.set(nullptr); }

void forgetCars() {
    for (auto& [key, c] : cars) drop(c);
    cars.clear();
    sinceSearch = 9, stood = false;
}

static void measure(Car& c, Object* vehicle) {
    c.vehicle.set(vehicle);
    Object* box = il::get<Object*>(vehicle, "boundingBox", nullptr);
    Object* t = transformOf(box);
    static bool told;
    if (!told) told = true, logf("injuries: size of cars %s", t ? "found" : "missing, using a usual car");
    c.shape.set(t ? t : transformOf(vehicle));
    if (!t) return void(c.centre = {0, 0.75f, 0});
    V size = vec(box, "get_size"), scale = vec(t, "get_lossyScale");
    c.centre = vec(box, "get_center");
    c.half = V{std::fabs(size.x * scale.x), std::fabs(size.y * scale.y), std::fabs(size.z * scale.z)} * 0.5f;
}

static void search(V me) {
    Object* manager = il::singleton(il::cls("ScheduleOne.Vehicles", "VehicleManager"));
    int count = 0;
    for (Object* v : il::list(manager ? il::get<Object*>(manager, "AllVehicles", nullptr) : nullptr)) {
        void* key = il::nativePtr(v);
        if (!key) continue;
        count++;
        if (cars.count(key) || use::length(vec(transformOf(v), "get_position") - me) > noticed) continue;
        measure(cars[key], v);
    }
    static bool told;
    if (!told && count) told = true, logf("injuries: watching for %d vehicles", count);
}

static Box boxOf(const Car& c) {
    Object* t = c.shape.object;
    V centre = c.centre;
    return {il::value(il::call(t, "TransformPoint", {&centre}, "Vector3"), V{}), il::value(il::call(t, "get_rotation"), Q{}), c.half};
}

static Person personOf(const Frame& f, float dt) {
    Person p;
    Object* controller = il::get<Object*>(f.move, "Controller", nullptr);
    if (il::alive(controller)) p.height = il::value(il::call(controller, "get_height"), p.height), p.radius = il::value(il::call(controller, "get_radius"), p.radius);
    V at = vec(transformOf(f.player), "get_position"), moved = at - stoodAt;
    p.feet = at - V{0, p.height / 2 + 0.08f, 0};
    if (stood && use::length(moved) < 3) p.speed = moved * (1 / dt);
    else if (stood) for (auto& [key, c] : cars) c.contact.forget();
    stoodAt = at, stood = true;
    return p;
}

bool watch(const Frame& f, Strike& strike) {
    if (f.dt <= 0) return false;
    Person me = personOf(f, f.dt);
    if ((sinceSearch += f.dt) > 0.3f) sinceSearch = 0, search(stoodAt);
    strike = {};
    std::erase_if(cars, [&](auto& entry) {
        Car& c = entry.second;
        if (!il::alive(c.vehicle.object) || !il::alive(c.shape.object)) return drop(c), true;
        Box box = boxOf(c);
        if (use::length(box.centre - stoodAt) > dropped) return drop(c), true;
        Strike s = c.contact.see(box, me, f.dt);
        if (s.hit && s.speed > strike.speed) strike = s;
        return false;
    });
    return strike.hit;
}
}
