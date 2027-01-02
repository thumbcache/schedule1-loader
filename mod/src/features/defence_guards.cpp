#include "defence_gear.hpp"
#include "defence_arms.hpp"
#include "defence_watch.hpp"
#include "npcs.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <random>
#include <utility>

namespace defence {
struct Guard {
    npcs::Id id = 0;
    std::string code;
    int post = 0, grade = 1;
    bool fighting = false, readied = false, settled = false;
    Object* target = nullptr;
    watch::Round round;
    float holdWait = 0;
};
struct Stop {
    npcs::Id guard = 0;
    il::Held who;
    std::string code;
    bool game = true, met = false;
    float time = 0;
};
struct Beat { std::vector<Vec3> points; bool tried = false; };

static std::vector<Guard> guards;
static std::vector<Stop> stops;
static std::vector<std::string> fallen;
static std::map<std::string, Beat> beats;
static std::map<std::string, watch::Gate> gates;

static Class* cNpc() { return il::cls("ScheduleOne.NPCs", "NPCManager"); }
static Vec3 spot(Object* o) { return il::value(il::call(transformOf(o), "get_position"), Vec3{}); }
static float flat(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
static bool yes(Object* o, const char* getter) { return il::value(il::call(o, getter), false); }
static watch::P p(Vec3 v) { return {v.x, v.y, v.z}; }
static Vec3 v(watch::P a) { return {a.x, a.y, a.z}; }
static unsigned luck() {
    static std::mt19937 dice{std::random_device{}()};
    return dice();
}

static bool outside(const Door& door, Vec3 at) { return (at.x - door.at.x) * door.out.x + (at.z - door.at.z) * door.out.z > 0.95f && std::fabs(at.y - door.at.y) < 1.2f; }
static Vec3 level(const Door& door) {
    for (float ahead : {1.5f, 2.2f, 3.f, 1.1f}) {
        Vec3 wanted = door.at + door.out * ahead, found;
        if (walkable(wanted, found) && flat(found, wanted) < 2 && outside(door, found)) return found;
    }
    return door.at + door.out * 1.5f;
}

static bool reached(Vec3 from, Vec3 to) {
    static il::Held path;
    if (!path.object) path.set(il::create(il::cls("UnityEngine.AI", "NavMeshPath"))), il::call(path.object, ".ctor");
    int all = -1;
    if (!il::value(il::callStatic(il::cls("UnityEngine.AI", "NavMesh"), "CalculatePath", {&from, &to, &all, path.object}, "Vector3,Vector3,Int32,NavMeshPath"), false)) return false;
    return il::value(il::call(path.object, "get_status"), 2) == 0;
}

static void overSteps(const Door& door, std::vector<Vec3>& points) {
    Vec3 start = level(door);
    for (float ahead : {1.5f, 4.f, 7.f, 10.f})
        for (float side : {-9.f, -6.f, -3.f, 0.f, 3.f, 6.f, 9.f})
            for (float drop : {0.f, -2.f, 2.f}) {
                Vec3 found, wanted = door.at + door.out * ahead + Vec3{door.out.z * side, drop, -door.out.x * side};
                if (points.size() >= 8 || !walkable(wanted, found) || flat(found, wanted) > 1.6f || std::fabs(found.y - door.at.y) > 3) continue;
                if ((found.x - door.at.x) * door.out.x + (found.z - door.at.z) * door.out.z < 0.95f) continue;
                if (std::any_of(points.begin(), points.end(), [&](Vec3 o) { return flat(o, found) < 2; }) || !reached(start, found)) continue;
                points.push_back(found);
            }
}

static bool usable(Vec3 wanted, float height, Vec3& found) {
    wanted.y = height;
    return walkable(wanted, found) && flat(found, wanted) < 1.6f && std::fabs(found.y - height) < 1.6f;
}

static bool bounds(const std::string& code, std::vector<std::pair<Vec3, Vec3>>& out) {
    struct Box { Vec3 center, extents; };
    for (Object* box : il::array(il::get<Object*>(propertyOf(code), "propertyBoundsColliders", nullptr))) {
        Box b = il::alive(box) ? il::value(il::call(box, "get_bounds"), Box{}) : Box{};
        if (b.extents.x > 1 && b.extents.z > 1) out.push_back({b.center - b.extents, b.center + b.extents});
    }
    return !out.empty();
}

static const std::vector<Vec3>& beatOf(const std::string& code) {
    Beat& beat = beats[code];
    auto& all = doorsOf(code);
    if (beat.tried || all.empty()) return beat.points;
    beat.tried = true;
    float height = level(all[0]).y;
    std::vector<std::pair<Vec3, Vec3>> boxes;
    if (bounds(code, boxes)) {
        Vec3 low = boxes[0].first, high = boxes[0].second;
        for (auto& [a, b] : boxes) low = {std::min(low.x, a.x), low.y, std::min(low.z, a.z)}, high = {std::max(high.x, b.x), high.y, std::max(high.z, b.z)};
        for (auto& q : watch::ring(p(low), p(high), 1.8f, 5)) {
            Vec3 found;
            if (!usable(v(q), height, found) || std::any_of(beat.points.begin(), beat.points.end(), [&](Vec3 o) { return flat(o, found) < 2; })) continue;
            if (std::any_of(boxes.begin(), boxes.end(), [&](auto& b) { return found.x > b.first.x + 0.3f && found.x < b.second.x - 0.3f && found.z > b.first.z + 0.3f && found.z < b.second.z - 0.3f; })) continue;
            beat.points.push_back(found);
        }
    }
    bool whole = beat.points.size() >= 4;
    if (!whole) {
        beat.points.clear();
        for (auto& door : all)
            for (float side : {-4.f, 0.f, 4.f}) {
                Vec3 found;
                if (usable(door.at + door.out * (side == 0 ? 4.f : 2.f) + Vec3{door.out.z, 0, -door.out.x} * side, height, found) && outside(door, found)) beat.points.push_back(found);
            }
        if (beat.points.size() < 2) overSteps(all[0], beat.points);
    }
    logf("defence: guards at %s walk %d points %s", code.c_str(), (int)beat.points.size(), whole ? "around the building" : "at the doors");
    return beat.points;
}

static Vec3 atDoor(const Guard& g, int side) {
    auto& all = doorsOf(g.code);
    if (all.empty()) return {};
    const Door& door = all[0];
    Vec3 wanted = door.at + door.out * 1.4f + Vec3{door.out.z, 0, -door.out.x} * (side % 2 ? 1.5f : -1.5f), found;
    return walkable(wanted, found) && flat(found, wanted) < 2 && outside(door, found) ? found : level(door);
}

static int guardsAt(const std::string& code) {
    return (int)std::count_if(guards.begin(), guards.end(), [&](const Guard& g) { return g.code == code; });
}
static bool standsStill(const Guard& g) { return beatOf(g.code).size() < 2 || watch::staysPut(g.post, guardsAt(g.code)); }

static Vec3 goalOf(const Guard& g) {
    auto& points = beatOf(g.code);
    return standsStill(g) ? atDoor(g, g.round.at) : points[(size_t)std::clamp(g.round.at, 0, (int)points.size() - 1)];
}

static Object* movementOf(Object* npc) { return il::call(npc, "get_Movement"); }
static void face(Object* npc, Vec3 at) {
    float time = 0.5f;
    il::call(movementOf(npc), "FacePoint", {&at, &time});
}

static void hire(const Site& site, int post) {
    auto& all = doorsOf(site.code);
    if (all.empty()) return;
    Guard g;
    g.code = site.code, g.post = post, g.grade = site.grade;
    g.round.at = watch::startAt(post, site.standing(), (int)beatOf(site.code).size());
    bool still = watch::staysPut(post, site.standing()) || beatOf(site.code).size() < 2;
    if (still) g.round.at = post;
    npcs::Spec spec;
    spec.name = "Guard", spec.look = (npcs::Look)((int)npcs::Look::Guard1 + std::clamp(site.grade, 1, gradeMost) - 1), spec.health = healthOf(site.grade);
    spec.place = still ? atDoor(g, post) : beatOf(site.code)[(size_t)g.round.at], spec.yaw = std::atan2(all[0].out.x, all[0].out.z) * 57.29578f;
    for (unsigned char c : site.code) spec.seed = spec.seed * 31 + c;
    spec.seed = spec.seed * 8 + (unsigned)post + 1;
    g.id = npcs::spawn(spec);
    if (!g.id) return;
    static const char* lines[] = {"Nobody gets past me.", "All quiet so far.", "I keep walking, I keep looking."};
    npcs::talk(g.id, lines[post % 3]);
    npcs::whenOver(g.id, [code = site.code](npcs::End how) {
        if (how != npcs::End::Removed) fallen.push_back(code);
    });
    guards.push_back(g);
}

std::vector<std::string> guardsDown() { return std::exchange(fallen, {}); }

static bool mine(Object* npc) {
    return std::any_of(guards.begin(), guards.end(), [&](const Guard& g) { return npcs::object(g.id) == npc; });
}

static std::vector<Object*> people() {
    Object* all = nullptr;
    il::getStatic(cNpc(), "NPCRegistry", &all);
    std::vector<Object*> out;
    for (Object* n : il::list(all))
        if (il::alive(n)) out.push_back(n);
    return out;
}
static Object* fightOf(Object* npc) {
    Object* behaviour = il::call(npc, "get_Behaviour");
    Object* fight = il::alive(behaviour) ? il::get<Object*>(behaviour, "CombatBehaviour", nullptr) : nullptr;
    return il::alive(fight) ? fight : nullptr;
}
static bool inFight(Object* npc) {
    Object* fight = fightOf(npc);
    return fight && il::get<bool>(fight, "<Enabled>k__BackingField", false);
}

static std::vector<Object*> raiders(const std::string& code) {
    std::vector<Object*> out;
    if (code.empty()) return out;
    Vec3 middle = middleOf(code);
    for (Object* n : people()) {
        if (il::isA(n, il::cls("ScheduleOne.Police", "PoliceOfficer")) || flat(spot(n), middle) > 45 || mine(n) || !yes(n, "get_IsConscious")) continue;
        if (raider(n) || inFight(n)) out.push_back(n);
    }
    return out;
}

static bool seated(Object* npc) {
    Object* avatar = il::call(npc, "get_Avatar");
    Object* animation = il::alive(avatar) ? il::get<Object*>(avatar, "Animation", nullptr) : nullptr;
    return il::alive(animation) && yes(animation, "get_IsSeated");
}

static bool working(Object* npc) {
    for (const char* name : {"Employee", "Dealer", "Supplier"})
        if (il::isA(npc, il::cls(name[0] == 'E' ? "ScheduleOne.Employees" : "ScheduleOne.Economy", name))) return true;
    Object* customer = il::call(npc, "GetComponent", {il::typeOf(il::cls("ScheduleOne.Economy", "Customer"))}, "Type");
    return il::alive(customer) && il::alive(il::call(customer, "get_CurrentContract"));
}

static bool strange(Object* npc) {
    if (il::isA(npc, il::cls("ScheduleOne.Police", "PoliceOfficer")) || mine(npc) || raider(npc) || npcs::kindOf(npc) == npcs::Kind::Busy) return false;
    if (!yes(npc, "get_IsConscious") || yes(npc, "get_isInBuilding") || yes(npc, "get_IsInVehicle") || inFight(npc) || seated(npc)) return false;
    return !working(npc);
}

static bool busy(const Guard& g) {
    return g.fighting || std::any_of(stops.begin(), stops.end(), [&](const Stop& s) { return s.guard == g.id; });
}

static const Door* nearDoor(const std::string& code, Vec3 at, float& away) {
    const Door* best = nullptr;
    away = 1e9f;
    for (auto& d : doorsOf(code))
        if (float far_ = flat(d.at, at); far_ < away && std::fabs(d.at.y - at.y) < 2.5f) away = far_, best = &d;
    return best;
}

static void lookOut(const std::string& code, const std::vector<Object*>& all, float dt) {
    std::vector<watch::Passer> close;
    std::map<uint64_t, Object*> known;
    Vec3 middle = middleOf(code);
    for (Object* n : all) {
        Vec3 at = spot(n);
        float away = 0;
        if (flat(at, middle) > 40 || !nearDoor(code, at, away) || away > watch::Gate::reach || !strange(n)) continue;
        uint64_t key = (uint64_t)il::value(il::call(n, "get_ObjectId"), -1) + 1;
        close.push_back({key, away}), known[key] = n;
    }
    Guard* best = nullptr;
    auto closest = [&](Vec3 at) {
        float least = 16;
        best = nullptr;
        for (auto& g : guards)
            if (float d = flat(npcs::placeOf(g.id), at); g.code == code && npcs::object(g.id) && !busy(g) && d < least) least = d, best = &g;
        return best != nullptr;
    };
    bool any = std::any_of(known.begin(), known.end(), [&](auto& k) { return closest(spot(k.second)); });
    uint64_t picked = gates[code].step(close, any, dt);
    if (!picked || !closest(spot(known[picked]))) return;
    Stop& s = stops.emplace_back();
    s.guard = best->id, s.code = code, s.game = npcs::kindOf(known[picked]) == npcs::Kind::Game;
    s.who.set(known[picked]);
    logf("defence: a guard stops somebody at %s", code.c_str());
}

static void freeze(Stop& s, Vec3 at) {
    if (s.game) il::call(movementOf(s.who.object), "Stop");
    else npcs::holdUp(s.who.object, 3);
    face(s.who.object, at);
}

static bool stopStep(Stop& s, float dt) {
    Object* guard = npcs::object(s.guard);
    if (!guard || !il::alive(s.who.object) || !yes(s.who.object, "get_IsConscious") || inFight(guard) || inFight(s.who.object)) return false;
    Vec3 at = spot(s.who.object), me = npcs::placeOf(s.guard);
    float away = 0;
    const Door* door = nearDoor(s.code, at, away);
    if (!door || away > 14) return false;
    bool first = s.time == 0;
    s.time += dt;
    if (!s.met) {
        freeze(s, me);
        if (first) {
            Vec3 want = v(watch::between(p(door->at), p(at), 1.5f)), found;
            npcs::walk(s.guard, walkable(want, found) ? found : want, flat(me, at) > 6);
        }
        if (flat(me, at) > 3 && s.time < 7) return true;
        static const char* lines[] = {"Keep moving, nothing to see here.", "This is private. Walk on.", "Wrong door. Off you go.", "You do not want to stand here."};
        s.met = true, s.time = 0.01f;
        npcs::wait(s.guard), face(guard, at + Vec3{0, 1.4f, 0});
        npcs::say(s.guard, lines[luck() % 4], 3.5f);
        return true;
    }
    if (s.time < 2) return freeze(s, me), true;
    Vec3 want = v(watch::awayFrom(p(door->at), p(at), p(door->out), 12)), found;
    if (!walkable(want, found)) return false;
    if (!s.game) npcs::sendOff(s.who.object, found);
    else il::call(movementOf(s.who.object), "SetDestination", {&found}, "Vector3");
    return false;
}

static void stopsTick(float dt) {
    std::erase_if(stops, [&](Stop& s) {
        if (stopStep(s, dt)) return false;
        s.who.set(nullptr);
        for (auto& g : guards)
            if (g.id == s.guard && !g.fighting) npcs::walk(g.id, goalOf(g));
        return true;
    });
}

static void command(Guard& g, const std::vector<Object*>& foes, float dt) {
    Object* body = npcs::object(g.id);
    if (!body) return;
    if (!g.readied) g.readied = true, arms::ready(body, g.grade), npcs::walk(g.id, goalOf(g));
    if (foes.empty()) {
        if (g.fighting) g.fighting = false, g.target = nullptr, npcs::walk(g.id, goalOf(g));
        if (inFight(body) || busy(g)) return;
        if ((g.holdWait -= dt) <= 0) g.holdWait = 3, arms::hold(body, g.grade);
        bool there = npcs::arrived(g.id);
        if (there && !std::exchange(g.settled, there)) {
            float away = 0;
            const Door* door = nearDoor(g.code, npcs::placeOf(g.id), away);
            Vec3 me = npcs::placeOf(g.id), out = me - middleOf(g.code);
            if (door && away < 4) out = door->out;
            face(body, me + Vec3{out.x, 1.4f, out.z});
        }
        g.settled = there;
        bool still = standsStill(g);
        if (still && there && g.round.pause <= 0) g.round.pause = 20 + (float)(luck() % 25);
        if (g.round.step(still ? 2 : (int)beatOf(g.code).size(), there, dt, luck())) npcs::walk(g.id, goalOf(g));
        return;
    }
    if (g.fighting && std::find(foes.begin(), foes.end(), g.target) != foes.end()) return;
    if (!g.fighting) arms::ready(body, g.grade);
    Vec3 at = npcs::placeOf(g.id);
    g.target = *std::min_element(foes.begin(), foes.end(), [&](Object* a, Object* b) { return flat(spot(a), at) < flat(spot(b), at); });
    g.fighting = npcs::fight(g.id, g.target);
}

void guardsTick(const State& s, float dt) {
    static float wait;
    if ((wait += dt) < 0.5f) return;
    dt = std::exchange(wait, 0.f);
    std::erase_if(guards, [&](const Guard& g) {
        const Site* site = siteOf(s, g.code);
        bool stays = npcs::exists(g.id) && site && g.post < site->guards && g.grade == site->grade && someoneNear(g.code, 100);
        if (!stays) npcs::remove(g.id);
        return !stays;
    });
    if (!npcs::ready()) return;
    for (auto& site : s.sites) {
        if (!site.standing() || !someoneNear(site.code, 75)) continue;
        int here = guardsAt(site.code);
        for (int post = 0; post < guardsMost && here < site.standing(); post++) {
            bool taken = std::any_of(guards.begin(), guards.end(), [&](const Guard& g) { return g.code == site.code && g.post == post; });
            if (!taken) hire(site, post), here++;
        }
    }
    bool fight = s.raid.stage == Stage::Fight && s.raid.live;
    auto foes = fight ? raiders(s.raid.site) : std::vector<Object*>{};
    if (!foes.empty())
        std::erase_if(stops, [&](Stop& stop) { return stop.code == s.raid.site && (stop.who.set(nullptr), true); });
    for (auto& g : guards) command(g, g.code == s.raid.site ? foes : std::vector<Object*>{}, dt);
    stopsTick(dt);
    static float look;
    if (guards.empty() || (look += dt) < 1) return;
    float passed = std::exchange(look, 0.f);
    auto all = people();
    for (auto& site : s.sites)
        if (guardsAt(site.code) && !(s.raid.active() && s.raid.stage == Stage::Fight && s.raid.site == site.code)) lookOut(site.code, all, passed);
}

std::vector<Object*> guardBodies() {
    std::vector<Object*> out;
    for (auto& g : guards)
        if (Object* body = npcs::object(g.id); body && yes(body, "get_IsConscious")) out.push_back(body);
    return out;
}

void guardsForget() {
    for (auto& s : stops) s.who.set(nullptr);
    guards.clear(), stops.clear(), fallen.clear(), beats.clear(), gates.clear();
}
}
