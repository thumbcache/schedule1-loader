#include "car_seats.hpp"
#include "cars.hpp"
#include "frame.hpp"
#include "glass_break.hpp"
#include "module.hpp"
#include "places_build.hpp"
#include "showroom.hpp"
#include "showroom_core.hpp"
#include <memory>

namespace showroom {
struct Shown { il::Held renderer; int level; };
struct Car {
    il::Held root, sign;
    std::vector<std::unique_ptr<Shown>> parts;
    int day = -1, level = -1;
    bool failed = false;
};
static auto& cars_ = *new std::array<Car, standCount>;
static float wait;
static bool hidden;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static int today() {
    Object* time = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    return time ? il::value(il::call(time, "get_ElapsedDays"), 0) : 0;
}

static void clear(Car& c) {
    for (il::Held* h : {&c.root, &c.sign}) {
        if (il::alive(h->object)) panes::destroy(h->object);
        h->set(nullptr);
    }
    c.parts.clear(), c.level = -1, c.failed = false;
}

static Quat turned(float yaw) {
    float half = yaw * 0.0087266f;
    return {0, std::sin(half), 0, std::cos(half)};
}

static std::string priced(float price) {
    std::string digits = std::to_string((long)price);
    for (int i = (int)digits.size() - 3; i > 0; i -= 3) digits.insert((size_t)i, ",");
    return "$" + digits;
}

static void label(Object* sign, const char* field, const std::string& text) {
    Object* part = il::get<Object*>(sign, field, nullptr);
    bool fit = true;
    if (!il::alive(part)) return;
    il::call(part, "set_enableAutoSizing", {&fit}), il::call(part, "set_text", {il::str(text)});
}

static void signFor(Car& c, const cars::Design& design, const Stand& s, Vec3 at) {
    Object* model = nullptr;
    for (Object* one : frame::findAll(il::cls("ScheduleOne.Tools", "VehicleSaleSign")))
        if (il::alive(one)) { model = one; break; }
    const cars::seats::Cabin* cabin = cars::seats::cabinOf(design.id);
    Object* copy = model && cabin ? il::callStatic(unity("Object"), "Instantiate", {il::call(model, "get_gameObject")}, "Object") : nullptr;
    if (!il::alive(copy)) return;
    c.sign.set(copy);
    float yaw = s.yaw * 0.0174533f, ahead = cabin->rim.at.z + 0.42f;
    Vec3 to{at.x + std::sin(yaw) * ahead, at.y + cabin->rim.at.y + 0.24f, at.z + std::cos(yaw) * ahead};
    Quat q = turned(s.yaw + 180);
    il::call(places::transformOf(copy), "SetPositionAndRotation", {&to, &q});
    bool all = true;
    Object* sign = il::call(copy, "GetComponentInChildren", {il::typeOf(il::cls("ScheduleOne.Tools", "VehicleSaleSign")), &all}, "Type,Boolean");
    if (il::alive(sign)) label(sign, "NameLabel", design.name), label(sign, "PriceLabel", priced(design.price));
}

static bool build(int index, int day) {
    Car& c = cars_[index];
    const Stand& s = stands[index];
    const cars::Design* design = cars::find(carAt(index, day));
    if (!design || cars::parts(*design).empty()) return c.failed = true, c.day = day, true;
    if (!cars::prepare(*design)) return false;
    Object* root = il::create(unity("GameObject"));
    bool ok = false;
    il::call(root, ".ctor", {il::str("leet showroom")}, "String", &ok);
    if (!ok) return c.failed = true;
    c.root.set(root), c.day = day;
    Object* t = places::transformOf(root);
    cars::Frame4 f = cars::frameOf(*design);
    Vec3 at{s.x, s.y + f.radius - f.axle + 0.005f, s.z};
    Quat q = turned(s.yaw);
    il::call(t, "SetPositionAndRotation", {&at, &q});
    std::vector<cars::Shown> made;
    if (!cars::stand(*design, t, paintAt(index, day), made)) return clear(c), c.failed = true;
    for (auto& one : made) {
        auto& part = c.parts.emplace_back(std::make_unique<Shown>());
        part->renderer.set(one.renderer), part->level = one.level;
    }
    for (bool cabin : {false, true}) {
        Object* box = il::call(root, "AddComponent", {il::typeOf(unity("BoxCollider"))}, "Type");
        float ground = f.axle - f.radius, tall = s.large ? 0.85f : 0.62f;
        Vec3 middle = cabin ? Vec3{0, ground + 0.18f + tall + 0.24f, -0.25f} : Vec3{0, ground + 0.18f + tall / 2, 0.06f}, size = cabin ? Vec3{1.35f, 0.5f, 1.9f} : Vec3{1.9f, tall, s.large ? 4.7f : 4.3f};
        if (il::alive(box)) il::call(box, "set_center", {&middle}), il::call(box, "set_size", {&size});
    }
    signFor(c, *design, s, at);
    logf("showroom: %s on stand %d, day %d, %d parts, sign %s", design->id, index, day, (int)c.parts.size(), c.sign.object ? "ok" : "missing");
    return true;
}

static void solid(Object* root, bool on) {
    for (Object* box : il::under(root, unity("BoxCollider"))) il::call(box, "set_enabled", {&on});
}

static void show(Car& c, int level) {
    if (c.level == level) return;
    c.level = level;
    for (auto& p : c.parts) {
        bool on = level != 9 && visible(p->level, level);
        if (il::alive(p->renderer.object)) il::call(p->renderer.object, "set_enabled", {&on});
    }
}

static std::array<bool, standCount> gone;
void taken(int stand, bool on) {
    if (stand < 0 || stand >= standCount || gone[(size_t)stand] == on) return;
    gone[(size_t)stand] = on;
    Object* root = cars_[(size_t)stand].root.object;
    if (il::alive(root)) cars_[(size_t)stand].level = -1, solid(root, !on);
}

static void tick(const Frame& f) {
    if (!il::alive(f.player) || (wait -= f.dt) > 0) return;
    wait = 0.25f;
    Vec3 me = places::vec(places::transformOf(f.player), "get_position");
    float away = distance(me.x, me.z);
    if (away > 170) {
        if (!hidden)
            for (auto& c : cars_) clear(c), c.day = -1;
        hidden = true;
        return;
    }
    hidden = false;
    int day = today();
    for (int i = 0; i < standCount; i++) {
        Car& c = cars_[i];
        if (c.day != day && (c.day < 0 || away > 60)) {
            clear(c);
            wait = 0.02f;
            build(i, day);
            if (gone[(size_t)i] && il::alive(c.root.object)) solid(c.root.object, false);
            return;
        }
        if (il::alive(c.root.object)) show(c, gone[(size_t)i] ? 9 : levelAt(std::hypot(me.x - stands[i].x, me.z - stands[i].z)));
    }
}

static void leave() {
    for (auto& c : cars_) clear(c), c.day = -1;
    wait = 0, hidden = false, gone = {};
}
}

extern const Module showroomModule;
const Module showroomModule{.name = "Showroom", .tick = showroom::tick, .leave = showroom::leave};
