#include "wreck.hpp"
#include "camera_cast.hpp"
#include "cardoors.hpp"
#include "cars.hpp"
#include "exhaust.hpp"
#include "garage.hpp"
#include "raid_road.hpp"
#include "robbery.hpp"
#include "sparks.hpp"
#include "wreck_core.hpp"
#include <algorithm>
#include <cmath>
#include <memory>
#include <random>

namespace wreck {
struct Car {
    il::Held vehicle, filter, was, made;
    cardoor::Shape whole;
    std::vector<Blow> blows, worldly;
    State state;
    float radius[4] = {}, puff = 0, shaped = -10;
    int day = 0;
    bool looked = false, stale = false, damaged = false;
};
static auto& cars_ = *new std::vector<std::unique_ptr<Car>>;
struct Event { il::Held vehicle; V at, way; float change = 0; bool bullet = false; };
static auto& events = *new std::vector<std::unique_ptr<Event>>;
static float clockNow;
static bool inWorld;
static constexpr size_t mostCars = 24, mostBlows = 20;

static float dice() {
    static std::mt19937 rng(std::random_device{}());
    return float(rng() >> 8) / 16777216.f;
}
static V v(Vec3 a) { return {a.x, a.y, a.z}; }
static V turned(Object* t, const char* how, V a) { return v(il::value(il::call(t, how, {&a}, "Vector3"), Vec3{})); }
static void destroy(il::Held& h) {
    if (il::alive(h.object)) il::callStatic(il::cls("UnityEngine", "Object"), "Destroy", {h.object}, "Object");
    h.set(nullptr);
}
static int dayNow() { return il::value(il::call(il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager")), "get_ElapsedDays"), 0); }

static std::vector<Object*> wheelsOf(Object* vehicle) {
    auto all = il::list(il::call(vehicle, "get_Wheels"));
    Object* root = camera::transformOf(vehicle);
    std::vector<std::pair<V, Object*>> at;
    for (Object* w : all)
        if (il::alive(w)) at.push_back({turned(root, "InverseTransformPoint", camera::vec(camera::transformOf(w), "get_position")), w});
    std::vector<Object*> out(4, nullptr);
    float middle = 0;
    for (auto& [p, w] : at) middle += p.z / (float)std::max<size_t>(1, at.size());
    for (auto& [p, w] : at) out[(p.z < middle ? 2 : 0) + (p.x > 0 ? 1 : 0)] = w;
    return out;
}

static Car* carFor(Object* vehicle, bool make) {
    for (auto& c : cars_)
        if (c->vehicle.object == vehicle) return c.get();
    if (!make || !il::alive(vehicle)) return nullptr;
    if (cars_.size() >= mostCars) return nullptr;
    auto c = std::make_unique<Car>();
    c->vehicle.set(vehicle), c->day = dayNow();
    cars_.push_back(std::move(c));
    return cars_.back().get();
}

static void wheel(Car& c, int i, bool flat) {
    static auto get = (float (*)(Object*))il::engine("UnityEngine.WheelCollider::get_radius");
    static auto set = (void (*)(Object*, float))il::engine("UnityEngine.WheelCollider::set_radius");
    Object* w = wheelsOf(c.vehicle.object)[i];
    Object* rim = il::alive(w) ? il::get<Object*>(w, "wheelCollider", nullptr) : nullptr;
    if (!il::alive(rim) || !get || !set) return;
    if (c.radius[i] <= 0) c.radius[i] = get(rim);
    set(rim, c.radius[i] * (flat ? 0.84f : 1));
}

static void undress(Car& c) {
    if (il::alive(c.filter.object) && il::alive(c.was.object) && il::call(c.filter.object, "get_sharedMesh") == c.made.object) il::call(c.filter.object, "set_sharedMesh", {c.was.object});
    destroy(c.made);
}
static void drop(Car& c, bool healthy) {
    undress(c);
    if (healthy && il::alive(c.vehicle.object)) {
        for (int i = 0; i < 4; i++)
            if (c.state.flat[i]) wheel(c, i, false);
        for (int i = 0; i < 2; i++)
            if (c.state.ajar[i]) cardoor::open(c.vehicle.object, i ? 1 : -1, false);
    }
    c.vehicle.set(nullptr), c.filter.set(nullptr), c.was.set(nullptr);
}

static void reshape(Car& c) {
    Object* vehicle = c.vehicle.object;
    if (!cars::styleOf(vehicle).empty() || cardoor::busy(vehicle)) return;
    if (!std::exchange(c.looked, true)) {
        Object *body = cardoor::bodyOf(vehicle), *filter = body ? il::call(body, "GetComponent", {il::typeOf(il::cls("UnityEngine", "MeshFilter"))}, "Type") : nullptr;
        Object* mesh = il::alive(filter) ? il::call(filter, "get_sharedMesh") : nullptr;
        if (mesh && cardoor::shapeOf(mesh, c.whole)) c.filter.set(filter), c.was.set(mesh);
        logf("wreck: body of %s %s, %d faces", il::text(il::get<Object*>(vehicle, "vehicleCode", nullptr)).c_str(), c.was.object ? "ok" : "cannot be bent", c.whole.triangles());
    }
    if (!il::alive(c.filter.object) || !il::alive(c.was.object)) return;
    Object* now = il::call(c.filter.object, "get_sharedMesh");
    if (now != c.was.object && now != c.made.object) return;
    Object* t = camera::transformOf(c.filter.object);
    Vec3 scale = il::value(il::call(t, "get_lossyScale"), Vec3{1, 1, 1});
    float size = std::max(0.001f, std::cbrt(std::fabs(scale.x * scale.y * scale.z)));
    for (auto& b : std::exchange(c.worldly, {})) {
        Object* root = camera::transformOf(vehicle);
        V at = turned(t, "InverseTransformPoint", turned(root, "TransformPoint", b.at)), way = use::unit(turned(t, "InverseTransformDirection", turned(root, "TransformDirection", b.way)));
        c.blows.push_back({at, way, b.radius / size, b.depth / size});
    }
    if (c.blows.size() > mostBlows) c.blows.erase(c.blows.begin(), c.blows.end() - mostBlows);
    cardoor::Shape bent = c.whole;
    if (!bend(bent, c.blows)) return;
    Object* made = cardoor::meshFrom(bent);
    if (!il::alive(made)) return;
    il::Held before;
    before.set(c.made.object);
    c.made.set(made);
    il::call(c.filter.object, "set_sharedMesh", {made});
    destroy(before);
}

static void burst(Car& c, int i) {
    wheel(c, i, true);
    Object* w = wheelsOf(c.vehicle.object)[i];
    V at = il::alive(w) ? camera::vec(camera::transformOf(w), "get_position") : V{};
    if (il::alive(w)) exhaust::dust(at.x, at.y, at.z, 0, 0.4f, 0, 0.8f), robbery::noise(robbery::Noise::Thud, {at.x, at.y, at.z}, 1);
    logf("wreck: tyre %d is flat", i);
}

static void suffer(const Event& e) {
    Object *vehicle = e.vehicle.object, *root = camera::transformOf(vehicle);
    if (!root) return;
    Car* c = carFor(vehicle, true);
    if (!c) return;
    if (e.bullet) {
        V at[4];
        auto wheels = wheelsOf(vehicle);
        for (int i = 0; i < 4; i++) at[i] = il::alive(wheels[i]) ? camera::vec(camera::transformOf(wheels[i]), "get_position") : V{0, -999, 0};
        if (int i = wheelNear(e.at, at, 4, 0.48f); i >= 0 && !c->state.flat[i]) c->state.flat[i] = true, burst(*c, i);
        return;
    }
    Vec3 size = il::value(il::call(vehicle, "get_BoundingBoxDimensions"), Vec3{1.8f, 1.4f, 4});
    Hit h{turned(root, "InverseTransformPoint", e.at), turned(root, "InverseTransformDirection", e.way), e.change, {size.x / 2, size.y / 2, size.z / 2}};
    c->worldly.push_back(blowOf(h)), c->stale = true;
    Told t = take(c->state, h, dice());
    if (t.burst >= 0) burst(*c, t.burst);
    if (t.door >= 0) logf("wreck: door %d knocked open %s", t.door, cardoor::open(vehicle, t.door ? 1 : -1, true) ? "ok" : "not possible");
}

void hit(Object* vehicle, const float* at, const float* normal, float change) {
    if (!inWorld || !garage::rulesNow().damage || change < 2.5f || events.size() >= 24 || std::fabs(normal[1]) > 0.8f) return;
    auto e = std::make_unique<Event>();
    e->vehicle.set(vehicle), e->at = {at[0], at[1], at[2]}, e->way = {normal[0], normal[1], normal[2]}, e->change = change;
    events.push_back(std::move(e));
}

void prick(Object* vehicle, V wheel) {
    if (!inWorld || events.size() >= 24) return;
    auto e = std::make_unique<Event>();
    e->vehicle.set(vehicle), e->at = wheel, e->bullet = true;
    events.push_back(std::move(e));
}

void shot(V from, V way, float range) {
    if (!inWorld || !garage::rulesNow().damage || events.size() >= 24) return;
    way = use::unit(way);
    camera::Hit wall = camera::ray(from, way, std::min(range, 120.f), camera::SolidAim);
    float stop = wall.any ? wall.distance + 0.35f : std::min(range, 120.f);
    for (Object* car : garage::vehicles()) {
        V to = v(road::spotOf(car)) - from;
        float along = to.x * way.x + to.y * way.y + to.z * way.z;
        if (along < 0 || along > stop + 4 || use::length(to - way * along) > 3.2f) continue;
        for (Object* w : wheelsOf(car)) {
            if (!il::alive(w)) continue;
            V d = camera::vec(camera::transformOf(w), "get_position") - from;
            float a = d.x * way.x + d.y * way.y + d.z * way.z;
            if (a < 0 || a > stop || use::length(d - way * a) > 0.33f) continue;
            auto e = std::make_unique<Event>();
            e->vehicle.set(car), e->at = from + way * a, e->bullet = true;
            return events.push_back(std::move(e));
        }
    }
}

static void fumes(Car& c, float dt) {
    if (c.state.engine < steamFrom) return;
    Object* root = camera::transformOf(c.vehicle.object);
    Vec3 size = il::value(il::call(c.vehicle.object, "get_BoundingBoxDimensions"), Vec3{1.8f, 1.4f, 4});
    bool smoke = c.state.engine >= smokeFrom;
    if ((c.puff -= dt) > 0) return;
    c.puff = smoke ? 0.09f : 0.22f;
    V at = turned(root, "TransformPoint", {(dice() - 0.5f) * size.x * 0.5f, size.y * 0.12f, size.z * 0.42f});
    exhaust::dust(at.x, at.y, at.z, (dice() - 0.5f) * 0.3f, 1, (dice() - 0.5f) * 0.3f, smoke ? 0.35f + 0.4f * c.state.engine : 0.2f);
    if (c.state.engine > 0.95f && dice() < 0.25f) sparks::burst(at, {0, 1, 0}, 5);
}

static void handle(Car& c, float dt) {
    Object* body = il::get<Object*>(c.vehicle.object, "Rb", nullptr);
    if (!il::get<bool>(c.vehicle.object, "<LocalPlayerIsDriver>k__BackingField", false) || !il::alive(body) || il::value(il::call(body, "get_isKinematic"), true)) return;
    Vec3 way = il::value(il::call(body, "get_velocity"), Vec3{});
    float speed = std::hypot(way.x, way.z);
    Pull p = pullOf(c.state, speed);
    if (speed < 1.5f || (p.yaw == 0 && p.slow == 0)) return;
    int change = 2;
    float off = std::min(0.5f, p.slow * dt / speed);
    Vec3 brake{-way.x * off, 0, -way.z * off}, turn{0, p.yaw * dt, 0};
    il::call(body, "AddForce", {&brake, &change}, "Vector3,ForceMode"), il::call(body, "AddTorque", {&turn, &change}, "Vector3,ForceMode");
    if (speed < 6) return;
    auto wheels = wheelsOf(c.vehicle.object);
    for (int i = 0; i < 4; i++) {
        if (!c.state.flat[i] || !il::alive(wheels[i])) continue;
        V at = camera::vec(camera::transformOf(wheels[i]), "get_position");
        sparks::grind({at.x, at.y - c.radius[i] * 0.8f, at.z}, {-way.x / speed, 0.3f, -way.z / speed}, std::min(1.f, speed / 25), dt);
    }
}

static void tick(const Frame& f) {
    if (!inWorld || !il::alive(f.player) || f.paused || f.dt <= 0) return;
    clockNow += f.dt;
    for (auto& e : std::exchange(events, {})) {
        if (il::alive(e->vehicle.object)) suffer(*e);
        e->vehicle.set(nullptr);
    }
    static float slow;
    bool check = (slow += f.dt) > 1;
    int day = check ? dayNow() : 0;
    Vec3 me = road::spotOf(f.player);
    bool shaped = false;
    for (size_t i = 0; i < cars_.size();) {
        Car& c = *cars_[i];
        bool there = il::alive(c.vehicle.object), done = !there;
        if (there && check) {
            bool bad = garage::carOf(c.vehicle.object).damage > 0;
            done = (c.damaged && !bad) || (!bad && day != c.day) || (!garage::ownedCar(c.vehicle.object) && road::flat(road::spotOf(c.vehicle.object), me) > 160);
            c.damaged |= bad;
            if (done) logf("wreck: a car is whole again");
        }
        if (done) {
            drop(c, there), cars_.erase(cars_.begin() + (long)i);
            continue;
        }
        if (road::flat(road::spotOf(c.vehicle.object), me) < 70) {
            if (c.stale && !shaped && clockNow - c.shaped > 0.35f) c.stale = false, c.shaped = clockNow, shaped = true, reshape(c);
            fumes(c, f.dt), handle(c, f.dt);
        }
        i++;
    }
    if (check) slow = 0;
}

static void enter(const Frame&) { inWorld = true, clockNow = 0; }
static void leave() {
    inWorld = false;
    for (auto& c : cars_) drop(*c, false);
    for (auto& e : events) e->vehicle.set(nullptr);
    cars_.clear(), events.clear();
}
}

extern const Module wreckModule;
const Module wreckModule{.name = "Wrecks", .enter = wreck::enter, .tick = wreck::tick, .leave = wreck::leave};
