#include "raid_road.hpp"
#include <algorithm>
#include <cmath>

namespace road {
struct Piece { Vec3 a, b; };
static std::vector<Piece> pieces;
static std::vector<il::Held> left;
static bool looked;
static il::Held settings;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Class* game(const char* space, const char* name) { return il::cls(space, name); }
static Object* manager() { return il::singleton(game("ScheduleOne.Vehicles", "VehicleManager")); }
static float roll() { return (float)(rand() % 10000) / 10000.f; }
float flat(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
Vec3 spotOf(Object* o) { return il::alive(o) ? il::value(il::call(il::call(o, "get_transform"), "get_position"), Vec3{}) : Vec3{}; }

static std::vector<Vec3> eyes() {
    Object* all = nullptr;
    il::getStatic(game("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &all);
    std::vector<Vec3> out;
    for (Object* p : il::list(all))
        if (il::alive(p)) out.push_back(spotOf(p) + Vec3{0, 0.7f, 0});
    return out;
}

float watcher(Vec3 at) {
    float least = 1e9f;
    for (Vec3 e : eyes()) least = std::min(least, flat(e, at));
    return least;
}

static int walls() {
    static int mask;
    if (!mask) {
        int terrain = il::value(il::callStatic(unity("LayerMask"), "NameToLayer", {il::str("Terrain")}), -1);
        mask = 1 | (terrain > 0 ? 1 << terrain : 0);
    }
    return mask;
}

bool blocked(Vec3 from, Vec3 to) {
    int mask = walls(), ignore = 1;
    return il::value(il::callStatic(unity("Physics"), "Linecast", {&from, &to, &mask, &ignore}, "Vector3"), false);
}

bool hidden(Vec3 at) {
    for (Vec3 e : eyes()) {
        float d = flat(e, at);
        if (d > 140) continue;
        if (d < 45 || !blocked(e, at + Vec3{0, 0.6f, 0}) || !blocked(e, at + Vec3{0, 1.8f, 0})) return false;
    }
    return true;
}

bool ground(Vec3 wanted, float reach, Vec3& found) {
    struct Hit { Vec3 at, normal; float distance; int mask, hit; } hit{};
    int all = -1;
    if (!il::value(il::callStatic(game("UnityEngine.AI", "NavMesh"), "SamplePosition", {&wanted, &hit, &reach, &all}), false)) return false;
    return found = hit.at, true;
}

bool unseen(Vec3 goal, float least, float most, Vec3& found) {
    float turn = roll() * 6.2832f;
    for (float reach = least; reach <= most; reach += 12)
        for (int i = 0; i < 8; i++, turn += 0.7854f) {
            Vec3 at;
            if (!ground(goal + Vec3{std::sin(turn) * reach, 0, std::cos(turn) * reach}, 5, at) || flat(at, goal) < least * 0.8f || std::fabs(at.y - goal.y) > 8 || !hidden(at)) continue;
            return found = at, true;
        }
    return false;
}

static void look() {
    if (looked) return;
    looked = true;
    Object* all = nullptr;
    il::getStatic(game("Pathfinding", "NodeLink"), "validNodeLinks", &all);
    for (Object* link : il::list(all)) {
        Object* end = il::alive(link) ? il::call(link, "get_End") : nullptr;
        if (!il::alive(end)) continue;
        Piece p{spotOf(link), il::value(il::call(end, "get_position"), Vec3{})};
        if (flat(p.a, p.b) > 0.5f) pieces.push_back(p);
    }
    logf("raids: %d pieces of road", (int)pieces.size());
}

static std::vector<Object*> vehicles() {
    std::vector<Object*> out;
    for (Object* c : il::list(manager() ? il::get<Object*>(manager(), "AllVehicles", nullptr) : nullptr))
        if (il::alive(c)) out.push_back(c);
    return out;
}
static bool roomy(Vec3 at, const std::vector<Vec3>& cars, const std::vector<Vec3>& taken, float gap) {
    auto close = [&](Vec3 c) { return flat(c, at) < gap; };
    return std::none_of(cars.begin(), cars.end(), close) && std::none_of(taken.begin(), taken.end(), close);
}
static std::vector<Vec3> parked() {
    std::vector<Vec3> out;
    for (Object* c : vehicles()) out.push_back(spotOf(c));
    return out;
}

static void settle(Vec3& at) {
    struct Hit { Vec3 at, normal; unsigned face; float distance; float uv[2]; int collider; } hit{};
    Vec3 from = at + Vec3{0, 3, 0}, down{0, -1, 0};
    float reach = 8;
    int mask = walls(), ignore = 1;
    if (il::value(il::callStatic(unity("Physics"), "Raycast", {&from, &down, &hit, &reach, &mask, &ignore}, "Vector3"), false)) at.y = hit.at.y;
}

static bool solid(Vec3 at) {
    Vec3 middle = at + Vec3{0, 1.4f, 0};
    float size = 1.05f;
    int mask = walls(), ignore = 1;
    return il::value(il::callStatic(unity("Physics"), "CheckSphere", {&middle, &size, &mask, &ignore}, "Vector3,Single,Int32"), false);
}

struct Pick { Spot spot; float score; };
static bool firstUnseen(std::vector<Pick>& all, const std::vector<Vec3>& taken, Spot& out) {
    std::sort(all.begin(), all.end(), [](const Pick& a, const Pick& b) { return a.score < b.score; });
    auto cars = parked();
    int tried = 0;
    for (auto& p : all) {
        if (!roomy(p.spot.at, cars, taken, 9)) continue;
        if (tried++ > 40) return false;
        settle(p.spot.at);
        if (solid(p.spot.at)) continue;
        if (hidden(p.spot.at)) return out = p.spot, true;
    }
    return false;
}

static float yawOf(const Piece& p) { return std::atan2(p.b.x - p.a.x, p.b.z - p.a.z); }

bool entry(Vec3 goal, const std::vector<Vec3>& taken, Spot& out) {
    look();
    std::vector<Pick> all;
    for (auto& p : pieces)
        if (float d = flat(p.a, goal); d > 100 && d < 300) all.push_back({{p.a, yawOf(p)}, taken.empty() ? std::fabs(d - 170) + roll() * 60 : flat(p.a, taken[0])});
    return firstUnseen(all, taken, out);
}

bool away(Vec3 from, Spot& out) {
    look();
    std::vector<Pick> all;
    for (auto& p : pieces)
        if (float d = flat(p.b, from); d > 150 && d < 420) all.push_back({{p.b, yawOf(p)}, std::fabs(d - 240) + roll() * 80 - std::min(watcher(p.b), 200.f)});
    return firstUnseen(all, {}, out);
}

bool kerb(Vec3 door, const std::vector<Vec3>& taken, Spot& out) {
    look();
    std::vector<Pick> all;
    for (auto& p : pieces) {
        Vec3 way = p.b - p.a;
        float size = std::hypot(way.x, way.z), part = std::clamp(((door.x - p.a.x) * way.x + (door.z - p.a.z) * way.z) / (size * size), 0.f, 1.f);
        Vec3 at = p.a + way * part;
        if (float d = flat(at, door); d > 7 && d < 75 && std::fabs(at.y - door.y) < 10) all.push_back({{at, yawOf(p)}, d});
    }
    std::sort(all.begin(), all.end(), [](const Pick& a, const Pick& b) { return a.score < b.score; });
    auto cars = parked();
    for (size_t i = 0; i < all.size() && i < 12; i++) {
        float yaw = all[i].spot.yaw;
        Vec3 ahead{std::sin(yaw), 0, std::cos(yaw)}, right{ahead.z, 0, -ahead.x};
        for (float along : {0.f, -9.f, 9.f})
            for (float side : {2.f, 1.f, 0.f}) {
                Vec3 at = all[i].spot.at + ahead * along + right * side;
                if (flat(at, door) < 6 || !roomy(at, cars, taken, 7)) continue;
                settle(at);
                if (solid(at)) continue;
                return out = {at, yaw}, true;
            }
    }
    Vec3 close = il::value(il::callStatic(game("ScheduleOne.Vehicles.AI", "NavigationUtility"), "SampleVehicleGraph", {&door}), Vec3{});
    if (flat(close, door) > 60 || flat(close, door) < 5 || !roomy(close, cars, taken, 7) || solid(close)) return false;
    return out = {close, 0}, true;
}

std::vector<Model> models() {
    std::vector<Model> out;
    for (const char* code : {"hounddog", "shitbox", "bruiser", "dinkler", "veeper"}) {
        Object* prefab = manager() ? il::call(manager(), "GetVehiclePrefab", {il::str(code)}) : nullptr;
        if (int seats = il::alive(prefab) ? il::value(il::call(prefab, "get_Capacity"), 0) : 0; seats > 1) out.push_back({code, seats});
    }
    std::string line;
    for (auto& m : out) line += " " + m.code + " " + std::to_string(m.seats);
    static bool told;
    if (!told) told = true, logf("raids: seats%s", line.empty() ? " unknown" : line.c_str());
    return out;
}

Object* make(const std::string& code, const Spot& spot) {
    Vec3 at = spot.at + Vec3{0, 0.4f, 0};
    Quat turn{0, std::sin(spot.yaw / 2), 0, std::cos(spot.yaw / 2)};
    bool owned = false;
    Object* car = manager() ? il::call(manager(), "SpawnAndReturnVehicle", {il::str(code), &at, &turn, &owned}) : nullptr;
    return il::alive(car) ? car : nullptr;
}

static Object* agentOf(Object* car) {
    Object* agent = il::alive(car) ? il::get<Object*>(car, "Agent", nullptr) : nullptr;
    return il::alive(agent) ? agent : nullptr;
}

static Object* rules() {
    if (settings.object) return settings.object;
    settings.set(il::create(game("ScheduleOne.Vehicles.AI", "NavigationSettings")));
    if (!settings.object) return nullptr;
    il::call(settings.object, ".ctor");
    il::write(settings.object, "endAtRoad", false), il::write(settings.object, "ensureProximityToGraph", false), il::write(settings.object, "teleportToGraphIfCalculationFails", false);
    return settings.object;
}

bool drive(Object* car, Vec3 to, bool fast, bool afresh) {
    Object* agent = agentOf(car);
    Object* flags = agent ? il::get<Object*>(agent, "Flags", nullptr) : nullptr;
    if (!flags || !rules()) return false;
    il::call(flags, "ResetFlags");
    il::write(flags, "OverrideSpeed", fast), il::write(flags, "OverriddenSpeed", fast ? 62.f : 50.f), il::write(flags, "IgnoreTrafficLights", fast), il::write(flags, "ObstacleMode", fast ? 2 : 0);
    if (il::value(il::call(agent, "get_NavigationCalculationInProgress"), false)) return true;
    if (!afresh && il::value(il::call(agent, "get_AutoDriving"), false)) return true;
    bool ok = false;
    il::call(agent, "Navigate", {&to, rules(), nullptr}, nullptr, &ok);
    return ok;
}

void halt(Object* car) {
    if (Object* agent = agentOf(car)) il::call(agent, "StopNavigating");
}

void lights(Object* car) {
    Object* lamps = il::alive(car) ? il::get<Object*>(car, "lights", nullptr) : nullptr;
    bool on = true;
    if (il::alive(lamps) && !il::value(il::call(lamps, "get_HeadlightsOn"), true)) il::call(lamps, "set_HeadlightsOn", {&on});
}

float speedOf(Object* car) { return il::alive(car) ? std::fabs(il::value(il::call(car, "get_Speed_Kmh"), 0.f)) : 0; }

void abandon(Object* car) {
    if (!il::alive(car)) return;
    halt(car);
    left.emplace_back().set(car);
}

void tidy() {
    std::erase_if(left, [](il::Held& h) {
        bool there = il::alive(h.object);
        if (there && (il::value(il::call(h.object, "get_IsOccupied"), true) || watcher(spotOf(h.object)) < 70 || !hidden(spotOf(h.object)))) return false;
        if (there) il::call(h.object, "DestroyVehicle");
        h.set(nullptr);
        return true;
    });
}

void forget() {
    for (auto& h : left) h.set(nullptr);
    left.clear(), pieces.clear(), settings.set(nullptr);
    looked = false;
}
}
