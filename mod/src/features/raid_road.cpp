#include "raid_road.hpp"
#include <utility>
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

bool passing(Vec3 middle, float least, float most, bool unseen, Spot& out) {
    look();
    std::vector<Pick> all;
    for (auto& p : pieces)
        if (float d = flat(p.a, middle); d > least && d < most) all.push_back({{p.a, yawOf(p)}, roll()});
    if (unseen) return firstUnseen(all, {}, out);
    if (all.empty()) return false;
    return out = all[(size_t)(roll() * (float)all.size()) % all.size()].spot, true;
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

bool roomBehind(Object* car) {
    if (!il::alive(car)) return false;
    Object* body = il::call(car, "get_transform");
    Vec3 at = spotOf(car), ahead = il::value(il::call(body, "get_forward"), Vec3{}), behind = at - ahead * 7;
    if (flat(at, behind) < 5 || blocked(at + Vec3{0, 1, 0}, behind + Vec3{0, 1, 0})) return false;
    for (Object* other : vehicles())
        if (other != car && flat(spotOf(other), behind) < 5) return false;
    std::vector<Vec3> people = eyes();
    return std::none_of(people.begin(), people.end(), [&](Vec3 p) { return flat(p, behind) < 5 || flat(p, at - ahead * 3) < 3; });
}

bool back(Object* car) {
    Object* agent = agentOf(car);
    if (!agent || !il::value(il::call(agent, "get_AutoDriving"), false) || il::value(il::call(agent, "get_IsReversing"), true)) return false;
    bool ok = false;
    il::call(agent, "StartReverse", {}, nullptr, &ok);
    return ok;
}

void lights(Object* car) {
    Object* lamps = il::alive(car) ? il::get<Object*>(car, "lights", nullptr) : nullptr;
    bool on = true;
    if (il::alive(lamps) && !il::value(il::call(lamps, "get_HeadlightsOn"), true)) il::call(lamps, "set_HeadlightsOn", {&on});
}

float speedOf(Object* car) { return il::alive(car) ? std::fabs(il::value(il::call(car, "get_Speed_Kmh"), 0.f)) : 0; }

bool occupied(Object* car) {
    if (il::value(il::call(car, "get_CurrentPlayerOccupancy"), 1) > 0) return true;
    for (Object* npc : il::array(il::call(car, "get_OccupantNPCs")))
        if (il::alive(npc)) return true;
    return false;
}

void scrap(Object* car) {
    if (!il::alive(car)) return;
    halt(car);
    for (Object* npc : il::array(il::call(car, "get_OccupantNPCs")))
        if (il::alive(npc)) il::call(npc, "ExitVehicle");
    if (occupied(car)) return void(left.emplace_back().set(car));
    bool empty = false;
    if (il::value(il::call(car, "get_IsOccupied"), false)) il::call(car, "set_IsOccupied", {&empty});
    il::call(car, "DestroyVehicle");
}

void abandon(Object* car) {
    if (!il::alive(car)) return;
    halt(car);
    left.emplace_back().set(car);
}

void keep(Object* car) {
    std::erase_if(left, [&](il::Held& h) { return h.object == car; });
}

void steady(float dt) {
    static float wait;
    static auto& known = *new std::vector<il::Held>;
    if ((wait += dt) < 0.05f) return;
    wait = 0;
    static auto soften = (void (*)(Object*, float))il::engine("UnityEngine.Rigidbody::set_maxDepenetrationVelocity");
    static bool told;
    if (!std::exchange(told, true)) logf("roads: cars are pushed apart softly %s", soften ? "ok" : "not possible");
    std::erase_if(known, [](il::Held& h) {
        if (il::alive(h.object)) return false;
        h.set(nullptr);
        return true;
    });
    for (Object* car : vehicles()) {
        Object* body = il::get<Object*>(car, "Rb", nullptr);
        if (!il::alive(body)) continue;
        if (soften && std::none_of(known.begin(), known.end(), [&](auto& h) { return h.object == body; })) soften(body, 2.5f), known.emplace_back().set(body);
        if (il::value(il::call(body, "get_isKinematic"), true) || il::value(il::call(car, "get_CurrentPlayerOccupancy"), 1) > 0) continue;
        Vec3 v = il::value(il::call(body, "get_velocity"), Vec3{}), w = il::value(il::call(body, "get_angularVelocity"), Vec3{});
        float along = std::hypot(v.x, v.z), spin = std::hypot(std::hypot(w.x, w.y), w.z);
        if (v.y < 4 && along < 45 && spin < 4) continue;
        static int count;
        if (count++ < 20) logf("roads: a %s was flung, %.0f up, %.0f along, spin %.0f", il::text(il::get<Object*>(car, "vehicleCode", nullptr)).c_str(), v.y, along, spin);
        v.y = std::min(v.y, 1.f);
        if (along > 45) v.x *= 45 / along, v.z *= 45 / along;
        if (spin > 2) w = w * (2 / spin);
        il::call(body, "set_velocity", {&v}), il::call(body, "set_angularVelocity", {&w});
    }
}

void tidy() {
    std::erase_if(left, [](il::Held& h) {
        bool there = il::alive(h.object);
        if (there && (occupied(h.object) || watcher(spotOf(h.object)) < 70 || !hidden(spotOf(h.object)))) return false;
        if (there) {
            bool empty = false;
            if (il::value(il::call(h.object, "get_IsOccupied"), false)) il::call(h.object, "set_IsOccupied", {&empty});
            il::call(h.object, "DestroyVehicle");
        }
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
