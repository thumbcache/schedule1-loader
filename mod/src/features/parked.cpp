#include "camera.hpp"
#include "camera_cast.hpp"
#include "cars.hpp"
#include "module.hpp"
#include "parked_core.hpp"
#include "raid_road.hpp"
#include "showroom.hpp"
#include "showroom_core.hpp"
#include <cmath>
#include <memory>

namespace parked {
struct Place { il::Held model, real; std::string code; road::Spot at; int stand = -1, day = -1; bool covered = false, touched = false; };
static auto& places = *new std::vector<std::unique_ptr<Place>>;
static bool listed;
static float age, beat;
static size_t turn_;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static int today() {
    Object* time = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    return time ? il::value(il::call(time, "get_ElapsedDays"), 0) : 0;
}
static Object* child(Object* t, int i) { return il::call(t, "GetChild", {&i}, "Int32"); }

static void list() {
    listed = true;
    Object* root = il::callStatic(unity("GameObject"), "Find", {il::str("Map/Hyland Point/Decorative Vehicles")});
    Object* t = il::alive(root) ? camera::transformOf(root) : nullptr;
    int count = t ? il::value(il::call(t, "get_childCount"), 0) : 0;
    for (int i = 0; i < count; i++) {
        Object* one = child(t, i);
        std::string name = il::alive(one) ? il::text(il::call(one, "get_name")) : "", code = codeOf(name);
        if (code.empty()) continue;
        if (il::alive(il::call(one, "GetComponent", {il::typeOf(il::cls("ScheduleOne.Vehicles", "LandVehicle"))}, "Type"))) { logf("parked: %s is a real car already", name.c_str()); continue; }
        Vec3 front, back, middle;
        int fronts = 0, backs = 0, wheels = il::value(il::call(one, "get_childCount"), 0);
        for (int k = 0; k < wheels; k++) {
            Object* w = child(one, k);
            std::string n = il::alive(w) ? il::text(il::call(w, "get_name")) : "";
            Axle part = axleOf(n);
            Vec3 p = road::spotOf(w);
            front = front + p * (float)part.front, back = back + p * (float)part.rear, fronts += part.front, backs += part.rear;
        }
        if (fronts != 2 || backs != 2) { logf("parked: %s has %d and %d wheels", name.c_str(), fronts, backs); continue; }
        front = front * 0.5f, back = back * 0.5f, middle = (front + back) * 0.5f;
        auto& p = places.emplace_back(std::make_unique<Place>());
        p->model.set(il::call(one, "get_gameObject")), p->code = code, p->at = {middle, std::atan2(front.x - back.x, front.z - back.z)};
    }
    logf("parked: %d cars on the map can be stolen", (int)places.size());
    for (int i = 0; i < showroom::standCount; i++) {
        auto& p = places.emplace_back(std::make_unique<Place>());
        const showroom::Stand& s = showroom::stands[(size_t)i];
        p->stand = i, p->at = {{s.x, s.y, s.z}, s.yaw * 0.01745329f};
    }
}

static void cover(Place& p, bool on) {
    if (p.covered == on) return;
    p.covered = on;
    bool shown = !on;
    if (p.stand >= 0) showroom::taken(p.stand, on);
    else if (il::alive(p.model.object)) il::call(p.model.object, "SetActive", {&shown});
}

static Object* standing(Vec3 at) {
    Object* m = il::singleton(il::cls("ScheduleOne.Vehicles", "VehicleManager"));
    for (Object* car : il::list(m ? il::get<Object*>(m, "AllVehicles", nullptr) : nullptr))
        if (il::alive(car) && road::flat(road::spotOf(car), at) < 1.2f && std::fabs(road::spotOf(car).y - at.y) < 2.5f) return car;
    return nullptr;
}

static void look(Place& p, bool host) {
    int day = today();
    if (p.stand >= 0 && !p.real.object) p.code = showroom::carAt(p.stand, day);
    if (!host) return cover(p, p.touched ? true : standing(p.at.at) != nullptr);
    if (p.real.object && !il::alive(p.real.object)) p.real.set(nullptr), p.touched = true;
    Object* car = p.real.object;
    if (car && !p.touched && (road::flat(road::spotOf(car), p.at.at) > 2 || il::value(il::call(car, "get_IsPlayerOwned"), false) || il::value(il::call(car, "get_IsOccupied"), false))) p.touched = true, p.day = day;
    Now n{car != nullptr, true, p.touched, day != p.day, road::watcher(p.at.at)};
    if (!car && p.touched && day != p.day && n.away > 110) return p.touched = false, cover(p, false);
    Step step = stepOf(n);
    if (step == Step::Swap) {
        if (standing(p.at.at)) return;
        Object* made = road::make(p.code, p.at);
        if (!made) return;
        p.real.set(made), cover(p, true);
        if (bool still = true; true) il::write(made, "overrideControls", still), il::write(made, "handbrakeOverride", still);
        logf("parked: %s is real now", p.code.c_str());
    } else if (step == Step::Back) {
        bool ours = !il::value(il::call(car, "get_IsPlayerOwned"), true) && !il::value(il::call(car, "get_IsOccupied"), true) && road::watcher(road::spotOf(car)) > 90;
        if (!p.touched && ours) il::call(car, "DestroyVehicle");
        else if (ours) road::abandon(car);
        else if (!p.touched) return;
        p.real.set(nullptr), p.touched = false, cover(p, false);
    }
}

static void tick(const Frame& f) {
    if (!il::alive(f.player) || f.paused) return;
    if (!listed) {
        if ((age += f.dt) < 15) return;
        list();
    }
    if (places.empty() || (beat += f.dt) < 0.12f) return;
    beat = 0;
    look(*places[turn_++ % places.size()], f.host);
}

static void leave() {
    for (auto& p : places) p->model.set(nullptr), p->real.set(nullptr);
    places.clear(), listed = false, age = beat = 0, turn_ = 0;
}
}

extern const Module parkedModule;
const Module parkedModule{.name = "Parked cars", .tick = parked::tick, .leave = parked::leave};
