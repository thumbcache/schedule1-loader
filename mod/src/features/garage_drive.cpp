#include "garage.hpp"
#include "garage_drive_core.hpp"
#include "weapons.hpp"
#include <cmath>
#include <mutex>

namespace garage {
static Visit visit;
static il::Held car, chase, spot, zone;
static bool chaseWas, searched;
static Shot now, want;
static Point middle;
static float carYaw;
static int looked = -1;
static std::atomic<bool> busy{false};

static std::mutex lock;
static float dragX, dragY, wheel;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Point point(Vec3 v) { return {v.x, v.y, v.z}; }
static float yawOf(Object* t) {
    Vec3 f = il::value(il::call(t, "get_forward"), Vec3{0, 0, 1});
    return std::atan2(f.x, f.z) * 57.29578f;
}

bool driveBusy() { return busy; }
void orbit(float x, float y, float zoom) {
    std::lock_guard g(lock);
    dragX += x, dragY += y, wheel += zoom;
}

static void find() {
    if (searched) return;
    searched = true;
    Object* menu = il::singleton(il::cls("ScheduleOne.UI", "VehicleModMenu"));
    spot.set(menu ? il::get<Object*>(menu, "VehiclePosition", nullptr) : nullptr);
    Class* type = il::cls("ScheduleOne.Map", "AutoshopAccessZone");
    for (Object* z : type ? il::array(il::callStatic(unity("Resources"), "FindObjectsOfTypeAll", {il::typeOf(type)}, "Type")) : std::vector<Object*>{})
        if (il::alive(z) && !zone.object) zone.set(z);
    Vec3 at = il::alive(spot.object) ? il::value(il::call(spot.object, "get_position"), Vec3{}) : Vec3{};
    logf("garage: drive-in spot %s at %.1f %.1f %.1f, room %s, door %s", il::alive(spot.object) ? "ok" : "missing", at.x, at.y, at.z, insideRoom(shopRoom(), point(at), 0) ? "fits" : "differs", zone.object ? "ok" : "missing");
}

static void fade(bool dark) {
    float time = dark ? 0.3f : 0.4f;
    if (Object* o = il::singleton(il::cls("ScheduleOne.UI", "BlackOverlay"))) il::call(o, dark ? "Open" : "Close", {&time, nullptr});
}

static void hold(bool on) {
    if (!il::alive(car.object)) return;
    float none = 0;
    il::write(car.object, "throttleOverride", none), il::write(car.object, "steerOverride", none);
    il::write(car.object, "handbrakeOverride", on), il::write(car.object, "overrideControls", on);
}

static void still() {
    Object* body = il::get<Object*>(car.object, "Rb", nullptr);
    Vec3 none{};
    if (!il::alive(body) || il::value(il::call(body, "get_isKinematic"), false)) return;
    il::call(body, "set_velocity", {&none});
    il::call(body, "set_angularVelocity", {&none});
}

static void place() {
    Vec3 box = placeOf(car.object);
    middle = {box.x, box.y, box.z};
    middle.y = std::max(il::value(il::call(spot.object, "get_position"), Vec3{}).y, shopRoom().middle.y - 0.5f);
    carYaw = yawOf(transformOf(car.object));
}

static void watch(bool on) {
    if (on) {
        bool hidden = true;
        chase.set(il::call(car.object, "GetComponentInChildren", {il::typeOf(il::cls("ScheduleOne.Vehicles", "VehicleCamera")), &hidden}, "Type,Boolean"));
        chaseWas = il::alive(chase.object) && il::value(il::call(chase.object, "get_enabled"), false);
        if (!il::alive(chase.object)) logf("garage: the car has no camera of its own");
    }
    bool run = !on && chaseWas;
    if (il::alive(chase.object) && chaseWas) il::call(chase.object, "set_enabled", {&run});
    if (!on) chase.set(nullptr), chaseWas = false;
}

static void park() {
    int centre = 1;
    bool network = true, ok = false;
    il::call(car.object, "AlignTo", {spot.object, &centre, &network}, nullptr, &ok);
    still(), hold(true), watch(true), place();
    want = now = shotOf(Work::Paint), now.yaw += 60, now.distance += 0.6f, looked = -1;
    {
        std::lock_guard g(lock);
        dragX = dragY = wheel = 0;
    }
    openScreen(car.object, false);
    fade(false);
    logf("garage: drove in, parked %s", ok ? "ok" : "failed");
}

static void faceDoor() {
    Object* t = transformOf(car.object);
    if (!t) return;
    float door = shopRoom().yaw * 0.01745329f, own = yawOf(t) * 0.01745329f;
    if (std::cos(own - door) > 0) return;
    Vec3 at = placeOf(car.object), centre = il::value(il::call(spot.object, "get_position"), Vec3{});
    Vec3 to{2 * centre.x - at.x, at.y + 0.03f, 2 * centre.z - at.z};
    Quat was = il::value(il::call(t, "get_rotation"), Quat{}), turned{was.z, was.w, -was.x, -was.y};
    bool ok = false;
    il::call(car.object, "SetTransform_Server", {&to, &turned}, nullptr, &ok);
    logf("garage: turned to the door %s", ok ? "ok" : "failed");
}

static void openDoor() {
    if (!il::alive(zone.object) || il::get<bool>(zone.object, "rollerDoorOpen", true)) return;
    bool yes = true;
    il::call(zone.object, "SetIsOpen", {&yes});
}

static void letGo() {
    closeScreen();
    if (il::alive(car.object)) still();
    hold(false), watch(false);
    car.set(nullptr), busy = false;
}

void driveLeave() {
    bool dark = visit.stage != Stage::Out;
    letGo();
    if (dark) fade(false);
    visit = {}, searched = false, spot.set(nullptr), zone.set(nullptr);
}

static bool clearWay(Vec3 from, Vec3 to, Vec3& stop) {
    struct { Vec3 point, normal; uint32_t face; float distance; float uv[2]; int32_t collider; int32_t spare[4]; } hit{};
    Vec3 way{to.x - from.x, to.y - from.y, to.z - from.z};
    float length = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z), reach = length + 0.25f;
    if (length < 0.1f) return true;
    way = {way.x / length, way.y / length, way.z / length};
    int mask = 1, solidOnly = 1;
    if (!il::value(il::callStatic(unity("Physics"), "Raycast", {&from, &way, &hit, &reach, &mask, &solidOnly}, "Vector3,Vector3,RaycastHit,Single,Int32,QueryTriggerInteraction"), false)) return true;
    float back = std::max(hit.distance - 0.25f, 0.5f);
    if (back < 2.2f) return true;
    stop = {from.x + way.x * back, from.y + way.y * back, from.z + way.z * back};
    return false;
}

static void film(Object* camera, float dt) {
    View v = view();
    if (v.work != looked) looked = v.work, want = shotOf((Work)std::max(looked, 0));
    {
        std::lock_guard g(lock);
        turnShot(want, dragX * 0.3f, dragY * 0.2f, -wheel * 0.45f);
        dragX = dragY = wheel = 0;
    }
    ease(now, want, dt);
    Point eye = eyeOf(middle, carYaw, now);
    if (insideRoom(shopRoom(), middle, 0)) eye = holdIn(shopRoom(), eye, 0.55f);
    Vec3 from{middle.x, middle.y + 1.9f, middle.z}, at{eye.x, eye.y, eye.z}, stop;
    if (!clearWay(from, at, stop)) at = stop;
    float dx = middle.x - at.x, dy = middle.y + now.height - at.y, dz = middle.z - at.z, flat = std::max(std::hypot(dx, dz), 0.1f);
    float yaw = std::atan2(dx, dz) - 0.2f, pitch = -std::atan2(dy, flat);
    float sy = std::sin(yaw / 2), cy = std::cos(yaw / 2), sp = std::sin(pitch / 2), cp = std::cos(pitch / 2);
    Quat turn{cy * sp, sy * cp, -sy * sp, cy * cp};
    il::call(transformOf(camera), "SetPositionAndRotation", {&at, &turn}, "Vector3,Quaternion");
}

static const char* refusal(const Frame& f, Object* mine) {
    if (!rulesNow().shop) return f.host ? nullptr : "The garage only works when the host has it.";
    if (!ownedCar(mine)) return "Marco only works on your own cars.";
    Object* crime = il::get<Object*>(f.player, "CrimeData", nullptr);
    if (il::alive(crime) && il::value(il::call(crime, "get_CurrentPursuitLevel"), 0) != 0) return "Lose the police first.";
    return "";
}

static Object* driven(const Frame& f) {
    Object* v = il::get<Object*>(f.move, "<CurrentVehicle>k__BackingField", nullptr);
    return il::alive(v) && il::value(il::call(v, "get_LocalPlayerIsDriver"), false) ? v : nullptr;
}

void driveTick(const Frame& f) {
    find();
    if (!il::alive(spot.object)) return;
    Object* mine = driven(f);
    if (visit.stage == Stage::Out && !mine && !visit.armed) return;
    Seen s;
    s.driving = mine && (visit.stage == Stage::Out || mine == car.object);
    if (mine) {
        Vec3 a = placeOf(mine), b = il::value(il::call(spot.object, "get_position"), Vec3{});
        s.away = std::fabs(a.y - b.y) > 3 ? 1e9f : std::hypot(a.x - b.x, a.z - b.z);
    }
    const char* why = "";
    if (visit.stage == Stage::Out && visit.armed && s.away <= spotReach) {
        why = refusal(f, mine);
        s.allowed = why && !*why && !f.covered && !f.paused;
    }
    s.close = !view().open;
    switch (step(visit, s, f.dt)) {
        case Event::Refuse:
            if (why && *why) weapons::say(why);
            break;
        case Event::Fade:
            if (visit.stage == Stage::Entering) car.set(mine), busy = true, hold(true);
            fade(true);
            break;
        case Event::Park: park(); break;
        case Event::Release: faceDoor(), openDoor(), letGo(), fade(false); break;
        case Event::Abort: letGo(), fade(false); break;
        default: break;
    }
    if (visit.stage == Stage::Inside || visit.stage == Stage::Leaving) film(f.camera, f.dt);
}
}
