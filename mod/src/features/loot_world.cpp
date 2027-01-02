#include "market.hpp"
#include "loot_world.hpp"
#include "cardoors.hpp"
#include "cartheft.hpp"
#include "frame.hpp"
#include "breakin.hpp"
#include "camera_cast.hpp"
#include "glass_break.hpp"
#include "il2cpp.hpp"
#include <algorithm>
#include <cmath>
#include <random>

namespace robbery::loot {
struct Car { il::Held vehicle; int key = 0; std::string name; bool spawned = false; };
struct Door { il::Held door, building; };
struct Street {
    std::vector<Car> cars;
    std::vector<Door> doors;
    il::Held shut;
    DWORD listed = 0;
    bool looked = false, could = true;
};
static Street& street = *new Street;

static Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }
static Vec3 at(Object* o) {
    Object* t = transformOf(o);
    return t ? il::value(il::call(t, "get_position"), Vec3{}) : Vec3{};
}
static std::string nameOf(Object* o) { return il::alive(o) ? il::text(il::call(o, "get_name")) : ""; }
static Class* manager() { return il::cls("ScheduleOne.Vehicles", "VehicleManager"); }
static std::vector<Object*> vehicles() {
    Object* m = il::singleton(manager());
    return il::list(m ? il::get<Object*>(m, "AllVehicles", nullptr) : nullptr);
}

static int parkedAs(Object* v) {
    Spot here = spot(at(v));
    for (int i = 0; i < (int)props.size(); i++)
        if (within(here, props[i].at, 1.6f) && !carBy(propKeys + i)) return propKeys + i;
    return carKey("car " + std::to_string(il::value(il::call(v, "get_ObjectId"), -1)));
}

static void listCars() {
    if (street.listed && GetTickCount() - street.listed < 5000) return;
    street.listed = GetTickCount();
    std::erase_if(street.cars, [](Car& c) {
        bool gone = !il::alive(c.vehicle.object);
        if (gone) c.vehicle.set(nullptr);
        return gone;
    });
    for (Object* v : vehicles()) {
        if (!il::alive(v) || std::any_of(street.cars.begin(), street.cars.end(), [&](Car& c) { return c.vehicle.object == v; })) continue;
        Object* t = transformOf(v);
        Object* up = t ? il::call(t, "get_parent") : nullptr;
        std::string own = nameOf(v), group = nameOf(up);
        if (own.find("Police") != std::string::npos) continue;
        if (own.find("(Clone)") != std::string::npos || group == "Decorative Vehicles") {
            if (il::value(il::call(v, "get_ObjectId"), -1) < 0) continue;
            int key = parkedAs(v);
            Car& c = street.cars.emplace_back();
            c.vehicle.set(v), c.key = key, c.spawned = true, c.name = key < propKeys + (int)props.size() ? props[key - propKeys].name : "Car";
            continue;
        }
        if (!up) continue;
        if (group == "Delivery Vehicles" || group == "@Cartel") continue;
        Car& c = street.cars.emplace_back();
        c.vehicle.set(v), c.key = carKey(group + "/" + own), c.name = group + "'s car";
    }
}

static void findDoors() {
    if (street.looked) return;
    street.looked = true;
    street.doors.resize(homes.size());
    int found = 0;
    for (Object* d : frame::findAll(il::cls("ScheduleOne.Doors", "StaticDoor"))) {
        Object *access = il::alive(d) ? il::get<Object*>(d, "AccessPoint", nullptr) : nullptr, *building = access ? il::get<Object*>(d, "Building", nullptr) : nullptr;
        if (!il::alive(access) || !il::alive(building)) continue;
        for (size_t i = 0; i < homes.size(); i++)
            if (!street.doors[i].door.object && within(spot(at(access)), homes[i].door, 1.5f)) street.doors[i].door.set(d), street.doors[i].building.set(building), found++;
    }
    logf("loot: %d of %d homes found", found, (int)homes.size());
}

static bool beside(const std::vector<Person>& people, Spot p, float reach) {
    return std::any_of(people.begin(), people.end(), [&](auto& x) { return within(x.at, p, reach); });
}

static bool belongs(const panes::Body& b, Object* vehicle, Spot p) {
    if (vehicle) return b.thing.object == vehicle;
    return b.group >= 0 && flat(spot(panes::data().groups[b.group].centre), p) < 1.8f && std::fabs(panes::data().groups[b.group].centre.y - p.y) < 2;
}

static bool broken(Object* vehicle, Spot p) {
    for (auto& b : panes::bodies())
        if (belongs(*b, vehicle, p) && std::any_of(b->sites.begin(), b->sites.end(), [](auto& s) { return panes::holeOpen(s); })) return true;
    return false;
}

static Object* driverOf(Object* vehicle) {
    for (Object* npc : il::array(il::get<Object*>(vehicle, "<OccupantNPCs>k__BackingField", nullptr)))
        if (il::alive(npc)) return npc;
    return nullptr;
}

std::vector<Place> places(const std::vector<Person>& people) {
    listCars(), findDoors();
    std::vector<Place> out;
    for (auto& c : street.cars) {
        Object* v = c.vehicle.object;
        if (!il::alive(v)) continue;
        Spot p = spot(at(v));
        if (!beside(people, p, 14) || !il::get<bool>(v, "<IsVisible>k__BackingField", false)) continue;
        bool owned = il::get<bool>(v, "<IsPlayerOwned>k__BackingField", true), seated = owned && il::value(il::call(v, "get_CurrentPlayerOccupancy"), 0) > 0 && market::hotCar(v);
        if (owned && !seated) continue;
        Object* driver = driverOf(v);
        if (driver && c.spawned) continue;
        if (il::alive(driver) && il::isA(driver, il::cls("ScheduleOne.Police", "PoliceOfficer"))) continue;
        if (!driver && !seated && il::value(il::call(v, "get_IsOccupied"), false)) continue;
        Place& place = out.emplace_back(Place{Target::Car, c.key, p, c.name});
        place.seated = seated, place.driver = driver != nullptr, place.slow = std::fabs(il::value(il::call(v, "get_Speed_Kmh"), 0.f)) < 12, place.open = seated || broken(v, p);
    }
    for (int i = 0; i < (int)props.size(); i++) {
        if (!beside(people, props[i].at, 5) || carBy(propKeys + i)) continue;
        Place& place = out.emplace_back(Place{Target::Car, propKeys + i, props[i].at, props[i].name});
        place.open = broken(nullptr, props[i].at);
    }
    for (int i = 0; i < (int)homes.size(); i++) {
        if (!beside(people, homes[i].door, 60) || !il::alive(street.doors[i].door.object) || !il::alive(street.doors[i].building.object)) continue;
        Place& place = out.emplace_back(Place{Target::Home, i, homes[i].door, homes[i].name, homes[i].wealth});
        place.open = breakin::glassGone(breakin::frontOf(-1, i));
        place.someone = il::value(il::call(street.doors[i].building.object, "get_OccupantCount"), 0) > 0;
    }
    return out;
}

void feel(Place& car, camera::V eye, camera::V way) {
    using camera::V;
    car.touch = 0;
    if (car.seated) {
        Object* v = carBy(car.key);
        V glove;
        if (!v || !il::value(il::call(v, "get_LocalPlayerIsInVehicle"), false) || !cardoor::gloveAt(v, glove)) return;
        V to = glove - eye;
        float away = use::length(to);
        if (away > 1.5f || away < 0.05f || use::dot(to, way) < 0.93f * away) return;
        car.touch = touch::AtDoor, car.hand = {glove.x, glove.y, glove.z};
        return;
    }
    V middle;
    use::Q turn;
    touch::Box box;
    int prop = car.key - propKeys;
    if (Object* v = carBy(car.key)) {
        Object* solid = il::get<Object*>(v, "boundingBox", nullptr);
        Object* t = transformOf(solid);
        if (!t) return;
        V size = camera::vec(solid, "get_size"), centre = camera::vec(solid, "get_center"), scale = camera::vec(t, "get_lossyScale");
        V half{std::fabs(size.x * scale.x) / 2, std::fabs(size.y * scale.y) / 2, std::fabs(size.z * scale.z) / 2}, in{centre.x * scale.x, centre.y * scale.y, centre.z * scale.z};
        middle = camera::vec(t, "get_position"), turn = camera::quat(t, "get_rotation");
        box = {{in.x - half.x, in.y - half.y, in.z - half.z}, {in.x + half.x, in.y + half.y, in.z + half.z}};
    } else if (prop >= 0 && prop < (int)props.size()) {
        middle = {props[prop].at.x, props[prop].at.y, props[prop].at.z}, turn = use::around({0, 1, 0}, props[prop].turn), box = props[prop].box;
    } else return;
    V right = use::turn(turn, {1, 0, 0}), up = use::turn(turn, {0, 1, 0}), ahead = use::turn(turn, {0, 0, 1}), from = eye - middle;
    auto local = [&](V p) { return Spot{use::dot(p, right), use::dot(p, up), use::dot(p, ahead)}; };
    auto world = [&](Spot p) { return right * p.x + up * p.y + ahead * p.z; };
    touch::Found found = touch::car(local(from), local(way), box);
    if (!found.part) return;
    V at = middle + world(found.at), out = world(found.out);
    car.side = found.part == touch::AtDoor ? found.out.x < 0 ? -1 : 1 : 0;
    car.touch = found.part, car.hand = {at.x, at.y, at.z}, car.out = {out.x, out.y, out.z};
}

static std::map<int, int>& sides = *new std::map<int, int>;
void face(int key, int side) {
    if (auto it = sides.find(key); it != sides.end()) it->second = side;
}

void doors(const Ledger& l, Spot me) {
    for (auto& s : l.running) {
        Object* v = s.kind == Target::Car && !s.away ? carBy(s.key) : nullptr;
        if (!v || !within(s.at, me, 30)) continue;
        if (s.left & Shut || il::value(il::call(v, "get_CurrentPlayerOccupancy"), 0) > 0) continue;
        auto [it, fresh] = sides.try_emplace(s.key, cardoor::driver);
        if (fresh) cartheft::forced(v);
        cardoor::open(v, -it->second, false), cardoor::open(v, it->second, true);
    }
    for (auto it = sides.begin(); it != sides.end();) {
        if (const Search* s = running(l, Target::Car, it->first); s && !(s->left & Shut)) { ++it; continue; }
        if (Object* v = carBy(it->first)) cardoor::open(v, it->second, false);
        it = sides.erase(it);
    }
}

bool witnessed(Spot p) {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.NPCs", "NPCManager"), "NPCRegistry", &all);
    Vec3 here{p.x, p.y + 1.2f, p.z};
    for (Object* npc : il::list(all)) {
        if (!il::alive(npc)) continue;
        Vec3 eye = at(npc);
        if (!within(spot(eye), p, 14)) continue;
        if (!il::value(il::call(npc, "get_IsConscious"), false) || il::alive(il::call(npc, "get_CurrentBuilding"))) continue;
        eye.y += 1.6f;
        int mask = 1, triggers = 1;
        if (!il::value(il::callStatic(il::cls("UnityEngine", "Physics"), "Linecast", {&eye, &here, &mask, &triggers}, "Vector3"), true)) return true;
    }
    return false;
}

Object* carBy(int key) {
    for (auto& c : street.cars)
        if (c.key == key && il::alive(c.vehicle.object)) return c.vehicle.object;
    return nullptr;
}

Object* doorOf(int home) { return home >= 0 && home < (int)street.doors.size() ? street.doors[home].door.object : nullptr; }

bool brokenPane(int key, Spot me, panes::Body*& body, int& site) {
    Object* vehicle = carBy(key);
    int prop = key - propKeys;
    if (!vehicle && (prop < 0 || prop >= (int)props.size())) return false;
    Spot p = vehicle ? spot(at(vehicle)) : props[prop].at;
    float best = 1.6f;
    for (auto& b : panes::bodies()) {
        if (b->failed || !belongs(*b, vehicle, p)) continue;
        for (size_t i = 0; i < b->sites.size(); i++) {
            const panes::Site& s = b->sites[i];
            if (!s.pane || !panes::holeOpen(s)) continue;
            float away = flat(spot(panes::frameOf(*b, s.owner).out(s.flat.at(cut::middle(s.flat.rim)))), me);
            if (away < best) best = away, body = b.get(), site = (int)i;
        }
    }
    return best < 1.6f;
}

int driverAimedAt(const Frame& f, const std::vector<Place>& all) {
    for (auto& p : all) {
        Object* driver = p.driver ? driverOf(carBy(p.key)) : nullptr;
        if (driver && aimedAt(f, at(driver) + Vec3{0, 0.9f, 0}, 0.75f, false)) return p.key;
    }
    return 0;
}

void answer(int key, const std::string& line, bool flees) {
    Object* car = carBy(key);
    Object* driver = car ? driverOf(car) : nullptr;
    Object* handler = driver ? il::call(driver, "get_DialogueHandler") : nullptr;
    float seconds = 4;
    if (il::alive(handler)) il::call(handler, "ShowRawWorldspaceText", {il::str(line), &seconds});
    logf("loot: a driver %s", flees ? "refused" : "paid");
}

bool takeKeys(int car) {
    Object* seller = nullptr;
    for (Object* d : frame::findAll(il::cls("ScheduleOne.Map", "Dealership")))
        if (il::alive(d)) seller = d;
    Object* m = il::singleton(manager());
    if (!seller || !m || car < 0 || car >= (int)lot.size()) return false;
    auto all = vehicles();
    for (Object* point : il::array(il::get<Object*>(seller, "SpawnPoints", nullptr))) {
        if (!il::alive(point)) continue;
        Vec3 where = il::value(il::call(point, "get_position"), Vec3{});
        if (std::any_of(all.begin(), all.end(), [&](Object* v) { return il::alive(v) && flat(spot(at(v)), spot(where)) < 3; })) continue;
        Quat turn = il::value(il::call(point, "get_rotation"), Quat{});
        bool mine = true;
        Object* made = il::call(m, "SpawnAndReturnVehicle", {il::str(lot[car].code), &where, &turn, &mine});
        logf("loot: %s from the dealer's lot %s", lot[car].code, il::alive(made) ? "ok" : "failed");
        if (!il::alive(made)) return false;
        int colour = int(std::random_device{}() % 16);
        il::call(made, "SendOwnedColor", {&colour});
        return true;
    }
    logf("loot: no free place on the dealer's lot");
    return false;
}

bool crouched(const Frame& f) { return il::alive(f.move) && il::get<bool>(f.move, "<IsCrouched>k__BackingField", false); }

static void knocking(Object* door, bool on) {
    Object* use = il::get<Object*>(door, "IntObj", nullptr);
    for (Object* c : il::under(il::alive(use) ? il::call(use, "get_gameObject") : nullptr, il::cls("UnityEngine", "Collider")))
        if (il::alive(c)) il::call(c, "set_enabled", {&on});
}

static void release() {
    if (il::alive(street.shut.object)) il::write(street.shut.object, "CanKnock", street.could), knocking(street.shut.object, true);
    street.shut.set(nullptr);
}

void holdDoor(int home) {
    Object* door = home >= 0 && home < (int)street.doors.size() ? street.doors[home].door.object : nullptr;
    if (door == street.shut.object) return;
    release();
    if (!il::alive(door)) return;
    street.could = il::get<bool>(door, "CanKnock", true);
    il::write(door, "CanKnock", false), knocking(door, false);
    street.shut.set(door);
}

void clear() {
    release();
    for (auto& c : street.cars) c.vehicle.set(nullptr);
    for (auto& d : street.doors) d.door.set(nullptr), d.building.set(nullptr);
    street = {};
}
}
