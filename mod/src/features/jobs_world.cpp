#include "raid_road.hpp"
#include "il2cpp.hpp"
#include "jobs.hpp"
#include "models.hpp"
#include <cmath>

namespace jobs {
static il::Held car, parcel;
static std::vector<il::Held> retired;

static Class* cManager() { return il::cls("ScheduleOne.Vehicles", "VehicleManager"); }
static Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }
static Point placeOf(Object* o) {
    Vec3 v = il::value(il::call(transformOf(o), "get_position"), Vec3{});
    return {v.x, v.y, v.z};
}
static bool yes(Object* o, const char* getter) { return il::value(il::call(o, getter), false); }
static int networkId(Object* vehicle) { return il::value(il::call(vehicle, "get_ObjectId"), -1); }

static std::vector<Object*> vehicles(const char* field) {
    Object* manager = il::singleton(cManager());
    std::vector<Object*> out;
    for (Object* v : il::list(manager ? il::get<Object*>(manager, field, nullptr) : nullptr))
        if (il::alive(v)) out.push_back(v);
    return out;
}

static bool loaded(Object* vehicle) {
    Object* storage = il::get<Object*>(vehicle, "Storage", nullptr);
    return il::alive(storage) && il::value(il::call(storage, "get_ItemCount"), 0) > 0;
}

static void findCar(const Job& job) {
    if (il::alive(car.object) || job.kind != Kind::Repo || job.vehicle < 0) return;
    static DWORD last;
    if (GetTickCount() - last < 700) return;
    last = GetTickCount();
    for (Object* v : vehicles("AllVehicles")) {
        if (networkId(v) != job.vehicle || il::text(il::get<Object*>(v, "vehicleCode", nullptr)) != cars[job.car].code) continue;
        il::write(v, "<IsPlayerOwned>k__BackingField", true);
        car.set(v);
        return logf("jobs: found the listed car");
    }
}

static Runner runnerOf(Object* player) {
    Runner r;
    r.who = strtoull(il::text(il::call(player, "get_PlayerCode")).c_str(), nullptr, 10);
    Object* seat = yes(player, "get_IsInVehicle") ? il::call(player, "get_CurrentVehicle") : nullptr;
    r.inCar = il::alive(seat);
    r.at = placeOf(r.inCar ? seat : player);
    return r;
}

World lookAround(const Frame& f, const Job& job) {
    World w;
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &all);
    for (Object* p : il::list(all)) {
        if (!il::alive(p)) continue;
        w.runners.push_back(runnerOf(p));
        w.shares += il::nativePtr(p) != il::nativePtr(f.player) && partner(w.runners.back().who);
    }
    findCar(job);
    w.car.known = car.object != nullptr;
    w.car.alive = il::alive(car.object);
    if (w.car.alive) w.car.occupied = yes(car.object, "get_IsOccupied"), w.car.loaded = loaded(car.object), w.car.at = placeOf(car.object);
    static DWORD last;
    static int rank;
    static bool owns;
    if (GetTickCount() - last > 2000) {
        last = GetTickCount();
        rank = il::value(il::call(il::singleton(il::cls("ScheduleOne.Levelling", "LevelManager")), "get_Rank"), 0);
        owns = !vehicles("PlayerOwnedVehicles").empty();
    }
    w.rank = rank, w.ownsCar = owns;
    w.people = peopleReady(), w.quarry = quarryNow(job);
    return w;
}

static int freeSpot(int want) {
    auto all = vehicles("AllVehicles");
    auto free = [&](int i) {
        for (Object* v : all)
            if (within(placeOf(v), spots[i].at, 3.5f)) return false;
        return true;
    };
    if (free(want)) return want;
    for (int i = 0; i < (int)spots.size(); i++)
        if (!std::string(spots[i].name).compare(spots[want].name) && free(i)) return i;
    for (int i = 0; i < (int)spots.size(); i++)
        if (free(i)) return i;
    return -1;
}

static bool spawnCar(Job& job) {
    int spot = freeSpot(job.from);
    if (spot < 0) return logf("jobs: every parking place is taken"), false;
    job.from = spot;
    Vec3 at{spots[spot].at.x, spots[spot].at.y + 0.3f, spots[spot].at.z};
    float half = spots[spot].yaw * 0.00872665f;
    Quat turn{0, std::sin(half), 0, std::cos(half)};
    bool mine = false;
    Object* made = il::call(il::singleton(cManager()), "SpawnAndReturnVehicle", {il::str(cars[job.car].code), &at, &turn, &mine});
    logf("jobs: %s for the repossession %s", cars[job.car].code, il::alive(made) ? "ok" : "failed");
    if (!il::alive(made)) return false;
    il::write(made, "<IsPlayerOwned>k__BackingField", true);
    car.set(made);
    return true;
}

bool prepareCar(Job& job) {
    if (job.kind != Kind::Repo || job.vehicle >= 0) return true;
    if (!car.object && !spawnCar(job)) return false;
    if (il::alive(car.object)) job.vehicle = networkId(car.object);
    return true;
}

void retireCar() {
    if (!car.object) return;
    retired.push_back({});
    retired.back().set(car.object);
    car.set(nullptr);
}

void tidyCars() {
    static DWORD last;
    if (retired.empty() || GetTickCount() - last < 2000) return;
    last = GetTickCount();
    std::erase_if(retired, [](il::Held& h) {
        bool there = il::alive(h.object);
        if (there && (road::occupied(h.object) || loaded(h.object))) return false;
        if (there) road::scrap(h.object);
        h.set(nullptr);
        return true;
    });
}

int impact(const Frame& f, const Job& job) {
    static Vec3 before;
    static float since = -1;
    findCar(job);
    Object* body = il::alive(car.object) && yes(car.object, "get_LocalPlayerIsDriver") ? il::get<Object*>(car.object, "Rb", nullptr) : nullptr;
    if (!il::alive(body) || job.kind != Kind::Repo) return since = -1, 0;
    Vec3 now = il::value(il::call(body, "get_velocity"), Vec3{});
    if (since < 0) return before = now, since = 0, 0;
    if ((since += f.dt) < 0.08f) return 0;
    float change = std::hypot(now.x - before.x, now.z - before.z);
    bool steady = since < 0.2f;
    before = now, since = 0;
    return steady && change > 4 ? std::min(35, (int)std::lround((change - 3) * 5)) : 0;
}

static Object* cardboard() {
    for (Object* v : vehicles("VehiclePrefabs")) {
        Object* colour = il::get<Object*>(v, "Color", nullptr);
        auto bodies = il::array(il::alive(colour) ? il::get<Object*>(colour, "BodyMeshes", nullptr) : nullptr);
        Object* renderer = !bodies.empty() && bodies[0] ? il::get<Object*>(bodies[0], "Renderer", nullptr) : nullptr;
        Object* donor = il::alive(renderer) ? il::call(renderer, "get_sharedMaterial") : nullptr;
        if (il::alive(donor)) return models::material(donor, "jobs/parcel.png", 1, 1, 1, 0, 0.15f);
    }
    return nullptr;
}

static void makeParcel() {
    static bool failed;
    if (failed) return;
    Object* manager = il::singleton(il::cls("ScheduleOne.Quests", "QuestManager"));
    Object* parent = manager ? il::get<Object*>(manager, "QuestContainer", nullptr) : nullptr;
    Object* mesh = models::mesh("jobs/parcel.mesh");
    Object* look = mesh ? cardboard() : nullptr;
    parcel.set(look ? models::attach(parent, "leet parcel", mesh, {look}, 0) : nullptr);
    failed = !parcel.object;
    logf("jobs: parcel model %s", failed ? "failed, markers still work" : "ok");
}

void showParcel(const Point* at) {
    static bool shown;
    static Point last;
    if (at && !il::alive(parcel.object)) makeParcel(), shown = false;
    if (!il::alive(parcel.object)) return;
    bool on = at != nullptr;
    if (on && (!shown || flat(last, *at) > 0.1f)) {
        Vec3 to{at->x, at->y, at->z};
        il::call(transformOf(parcel.object), "set_position", {&to});
        last = *at;
    } else if (on == shown) return;
    il::call(parcel.object, "SetActive", {&on});
    shown = on;
}

Mark project(const Frame& f, Point at) {
    Mark m;
    Object* camera = il::get<Object*>(f.camera, "Camera", nullptr);
    if (!il::alive(camera)) return m;
    Vec3 p{at.x, at.y + 1.6f, at.z};
    bool ok = false;
    Vec3 v = il::value(il::call(camera, "WorldToViewportPoint", {&p}, nullptr, &ok), Vec3{});
    m.shown = ok && v.z > 0.5f && v.x > 0 && v.x < 1 && v.y > 0 && v.y < 1;
    m.x = v.x, m.y = 1 - v.y, m.distance = v.z;
    return m;
}

void clearWorld() {
    car.set(nullptr), parcel.set(nullptr);
    for (auto& h : retired) h.set(nullptr);
    retired.clear();
}
}
