#include "roulette.hpp"
#include "places_build.hpp"
#include <algorithm>
#include <cmath>

namespace roulette {
namespace {
struct Seat {
    Hold hold;
    int desk = -1, misses = 0;
    float part = 0, leaving = 0, free = 0, waited = 0;
    bool owed = false;
    Eye from, given;
    Vec3 put;
    il::Held camera, inventory;
};
}
static Seat& seat = *new Seat;
static constexpr float wayTime = 0.6f, lookOff = 0.0001f;

static bool flag(Object* o, const char* name) { return il::get<bool>(o, name, false); }
static Object* healthOf(Object* player) { return il::alive(player) ? il::get<Object*>(player, "Health", nullptr) : nullptr; }
static bool living(Object* player) {
    Object* health = healthOf(player);
    return !il::alive(health) || il::value(il::call(health, "get_IsAlive"), true);
}
static bool standing(Object* player) {
    if (!il::alive(player) || !living(player)) return false;
    for (const char* name : {"<IsArrested>k__BackingField", "<IsUnconscious>k__BackingField", "<IsRagdolled>k__BackingField", "<IsTased>k__BackingField", "<IsSleeping>k__BackingField"})
        if (flag(player, name)) return false;
    return true;
}
static bool overridden(Object* camera) { return flag(camera, "<transformOverriden>k__BackingField"); }
static Vec3 placeOf(Object* camera) { return il::value(il::call(places::transformOf(camera), "get_position"), Vec3{}); }

static Eye own(Object* camera, const Desk3& d) {
    Object *t = places::transformOf(camera), *lens = il::get<Object*>(camera, "Camera", nullptr);
    P3 at = d.in(local(placeOf(camera))), way = d.wayIn(local(il::value(il::call(t, "get_forward"), Vec3{0, 0, 1})));
    float field = il::alive(lens) ? il::value(il::call(lens, "get_fieldOfView"), 70.f) : 70;
    return looking(at, at + way, field);
}

static void hands(bool on) {
    if (!il::alive(seat.inventory.object)) return;
    il::call(seat.inventory.object, "SetInventoryEnabled", {&on});
    il::call(seat.inventory.object, "SetViewmodelVisible", {&on});
}

static void aim(const Desk3& d, const Eye& e, bool first) {
    const Eye& g = seat.given;
    if (!first && length(e.at - g.at) < lookOff && std::fabs(e.yaw - g.yaw) + std::fabs(e.pitch - g.pitch) < 0.005f && std::fabs(e.field - g.field) < 0.005f) return;
    float yaw = (e.yaw + d.yaw) * 0.00872665f, pitch = e.pitch * 0.00872665f, none = 0, field = e.field;
    Quat turn{std::cos(yaw) * std::sin(pitch), std::sin(yaw) * std::cos(pitch), -std::sin(yaw) * std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
    bool keep = false, ok = false;
    Vec3 place = vec(d.out(e.at));
    il::call(seat.camera.object, "OverrideTransform", {&place, &turn, &none, &keep}, nullptr, &ok);
    seat.misses = ok ? 0 : seat.misses + 1;
    if (!ok && !first) return;
    seat.put = ok ? place : placeOf(seat.camera.object);
    if (first || std::fabs(e.field - g.field) > 0.005f) il::call(seat.camera.object, "OverrideFOV", {&field, &none});
    seat.given = e;
}

static void giveBack(bool gently) {
    float time = gently ? wayTime : 0;
    bool look = gently, turnBack = true;
    if (il::alive(seat.camera.object)) {
        il::call(seat.camera.object, "StopTransformOverride", {&time, &look, &turnBack});
        il::call(seat.camera.object, "StopFOVOverride", {&time});
    }
    if (gently) hands(true);
    seat.leaving = gently ? wayTime + 0.05f : 0, seat.owed = true, seat.free = seat.waited = 0;
}

static void lose(Object* player, bool stillOurs) {
    bool alive = living(player);
    logf("roulette: the seat was left, %s", !alive ? "the player died" : stillOurs ? "the player can not sit" : "something else took the camera");
    if (alive && stillOurs) return giveBack(false);
    float none = 0;
    if (il::alive(seat.camera.object)) il::call(seat.camera.object, "StopFOVOverride", {&none});
    seat.leaving = 0, seat.owed = true, seat.free = seat.waited = 0;
}

static void settleDebts(const Frame& f) {
    if (!seat.owed || seat.hold.on || seat.leaving > 0) return;
    if ((seat.waited += f.dt) > 180) return void(seat.owed = false);
    bool calm = standing(f.player) && !f.covered && !f.paused && il::alive(f.camera) && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 1) == 0 && !overridden(f.camera);
    seat.free = calm ? seat.free + f.dt : 0;
    if (seat.free < 0.8f) return;
    bool yes = true;
    std::string fixed;
    if (!il::value(il::call(f.camera, "get_CanLook"), true)) il::call(f.camera, "SetCanLook", {&yes}), il::call(f.camera, "LockMouse", {&yes}), fixed += " look";
    if (il::alive(f.move) && !il::value(il::call(f.move, "get_CanMove"), true)) il::call(f.move, "set_CanMove", {&yes}), fixed += " move";
    if (il::alive(seat.inventory.object)) {
        if (!flag(seat.inventory.object, "<HotbarEnabled>k__BackingField")) il::call(seat.inventory.object, "SetInventoryEnabled", {&yes}), fixed += " inventory";
        il::call(seat.inventory.object, "SetViewmodelVisible", {&yes});
    }
    if (!fixed.empty()) logf("roulette: given back late,%s", fixed.c_str());
    seat.owed = false, seat.inventory.set(nullptr);
}

bool seatTick(const Frame& f, int desk, const Eye& target, Eye& shown) {
    seat.leaving = std::max(0.f, seat.leaving - f.dt);
    Desk3 d;
    int there = seat.hold.on ? seat.desk : desk;
    bool known = there >= 0 && deskSpace(there, d);
    Object* camera = seat.hold.on ? seat.camera.object : f.camera;
    Signs s;
    s.wanted = known && desk >= 0 && desk == there;
    s.healthy = standing(f.player) && (!seat.hold.on || seat.misses < 4);
    s.camera = il::alive(camera) && camera == f.camera && (seat.hold.on || (!overridden(camera) && seat.leaving <= 0));
    if (seat.hold.on && s.camera) {
        Vec3 off = placeOf(camera) - seat.put;
        s.mine = overridden(camera) && std::fabs(off.x) + std::fabs(off.y) + std::fabs(off.z) < 0.6f;
    }
    Ask ask = seat.hold.step(s);
    if (ask == Ask::Take) {
        seat.camera.set(f.camera), seat.inventory.set(f.inventory);
        seat.desk = desk, seat.part = 0, seat.misses = 0, seat.owed = false;
        seat.from = own(f.camera, d);
        hands(false);
        aim(d, seat.from, true);
        logf("roulette: seat taken at table %d", desk);
    }
    if (ask == Ask::Move) {
        seat.part = std::min(1.f, seat.part + f.dt / wayTime);
        aim(d, between(seat.from, target, seat.part), false);
    }
    if (ask == Ask::GiveBack) giveBack(true);
    if (ask == Ask::LetGo) lose(f.player, s.camera && s.mine);
    settleDebts(f);
    shown = seat.given;
    return seat.hold.on;
}

bool seatBusy() { return seat.hold.on || seat.leaving > 0; }

void seatLeave() {
    if (seat.hold.on) giveBack(false), hands(true);
    for (auto* h : {&seat.camera, &seat.inventory}) h->set(nullptr);
    seat = {};
}
}
