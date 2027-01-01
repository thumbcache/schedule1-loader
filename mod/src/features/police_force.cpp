#include "police.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace crime {
struct Sent { il::Held officer; Vec3 to; float left = 75; };
struct Block { int where = 0; float left = 0; };
struct Party {
    Search search;
    il::Held holder, group;
    std::vector<il::Held> officers;
    bool hurried = false;
};
static std::vector<Sent> sent;
static std::vector<Block> blocked;
static std::vector<Party> parties;
static float holding;
static Vec3 heldAt;

static Class* cPolice() { return il::cls("ScheduleOne.Police", "PoliceOfficer"); }
static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static float apart(Vec3 a, Vec3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
static bool yes(Object* o, const char* getter) { return il::value(il::call(o, getter), false); }

Vec3 placeOf(Object* component) {
    Object* t = il::alive(component) ? il::call(component, "get_transform") : nullptr;
    return t ? il::value(il::call(t, "get_position"), Vec3{}) : Vec3{};
}
std::string codeOf(Object* player) { return il::text(il::call(player, "get_PlayerCode")); }
static Object* crimesOf(Object* player) {
    Object* c = il::alive(player) ? il::get<Object*>(player, "CrimeData", nullptr) : nullptr;
    return il::alive(c) ? c : nullptr;
}

std::vector<Suspect> suspects() {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &all);
    std::vector<Suspect> out;
    for (Object* p : il::list(all)) {
        Object* crimes = crimesOf(p);
        if (!crimes) continue;
        Suspect s;
        s.player = p, s.code = codeOf(p), s.at = placeOf(p);
        s.level = il::value(il::call(crimes, "get_CurrentPursuitLevel"), 0);
        s.arrested = yes(p, "get_IsArrested"), s.inCar = yes(p, "get_IsInVehicle");
        s.away = s.arrested || yes(p, "get_IsSleeping") || yes(p, "get_IsUnconscious");
        Object* home = il::call(p, "get_CurrentProperty");
        s.home = il::alive(home) && yes(home, "get_IsOwned");
        if (!s.code.empty()) out.push_back(s);
    }
    return out;
}

const Suspect* suspectOf(const std::vector<Suspect>& all, const std::string& code) {
    for (auto& s : all)
        if (s.code == code) return &s;
    return nullptr;
}

bool sees(Object* person, Vec3 point) {
    if (!il::alive(person) || !yes(person, "get_IsConscious")) return false;
    Object* mind = il::call(person, "get_Awareness");
    Object* cone = il::alive(mind) ? il::get<Object*>(mind, "VisionCone", nullptr) : nullptr;
    bool through = false;
    point.y += 0.6f;
    return il::alive(cone) && il::value(il::call(cone, "IsPointWithinSight", {&point, &through, nullptr}), false);
}

bool notices(Object* officer, const Suspect& s) {
    if (!il::alive(officer) || s.away || yes(officer, "get_IgnorePlayers")) return false;
    return il::value(il::call(officer, "ShouldNoticeGeneralCrime", {s.player}), false) && sees(officer, s.at);
}

static void charge(Object* crimes, const char* name) {
    Object* crime = il::create(il::cls("ScheduleOne.Law", name));
    int quantity = 1;
    if (crime) il::call(crime, ".ctor"), il::call(crimes, "AddCrime", {crime, &quantity});
}

void wanted(Object* player, int level, Deed deed, Vec3 at) {
    static const char* const charges[(int)Deed::Count] = {"Theft", "Theft", "Theft", "Assault", "DischargeFirearm", "AttemptingToSell"};
    Object* crimes = crimesOf(player);
    if (!crimes) return;
    bool ok = true;
    if (il::value(il::call(crimes, "get_CurrentPursuitLevel"), 0) < level) il::call(crimes, "SetPursuitLevel", {&level}, nullptr, &ok);
    il::call(crimes, "set_LastKnownPosition", {&at});
    charge(crimes, charges[(int)deed]);
    if (deed == Deed::Heist) charge(crimes, "BrandishingWeapon");
    holding = 75, heldAt = at;
    logf("police: wanted level %d for a %s %s", level, deedNames[(int)deed], ok ? "ok" : "failed");
}

static std::vector<Object*> force() {
    Object* all = nullptr;
    il::getStatic(cPolice(), "Officers", &all);
    std::vector<Object*> out;
    for (Object* o : il::list(all))
        if (il::alive(o)) out.push_back(o);
    return out;
}

static bool arrived(Vec3 at) {
    for (Object* o : force())
        if (apart(placeOf(o), at) < 35 && yes(o, "get_IsConscious") && !yes(o, "get_isInBuilding")) return true;
    return false;
}

void hold(Object* player, float dt) {
    if (holding <= 0) return;
    Object* crimes = crimesOf(player);
    if ((holding -= dt) <= 0 || !crimes || !il::value(il::call(crimes, "get_CurrentPursuitLevel"), 0) || arrived(heldAt)) return void(holding = 0);
    if (il::value(il::call(crimes, "get_TimeSinceSighted"), 0.f) > 2) il::write(crimes, "<TimeSinceSighted>k__BackingField", 2.f);
}

static Object* station() {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.Map", "PoliceStation"), "PoliceStations", &all);
    for (Object* s : il::list(all))
        if (il::alive(s)) return s;
    return nullptr;
}
static std::vector<Object*> pool() {
    Object* s = station();
    return s ? il::list(il::call(s, "get_OfficerPool")) : std::vector<Object*>{};
}

static void aim(Object* officer, Vec3 at) {
    Object* chase = il::get<Object*>(officer, "PursuitBehaviour", nullptr);
    if (!il::alive(chase) || il::value(il::call(chase, "get_IsTargetImmediatelyVisible"), false)) return;
    il::write(chase, "lastKnownTargetPosition", at);
    il::write(chase, "timeSinceLastSighting", 4.5f);
    il::write(chase, "visionEventReceived", false);
}

bool dispatch(Object* player, int officers, Vec3 at) {
    auto before = pool();
    if (before.empty()) return logf("police: nobody left at the station"), false;
    int kind = 0;
    bool sighted = false, ok = false;
    il::call(station(), "Dispatch", {&officers, player, &kind, &sighted}, nullptr, &ok);
    auto after = pool();
    int count = 0;
    for (Object* o : before) {
        if (std::find(after.begin(), after.end(), o) != after.end()) continue;
        sent.push_back({{}, at, 75});
        sent.back().officer.set(o);
        aim(o, at), count++;
    }
    logf("police: sent %d of %d officers, %s", count, officers, ok ? "ok" : "failed");
    return count > 0;
}

void guide(float dt) {
    std::erase_if(sent, [&](Sent& s) {
        bool there = il::alive(s.officer.object);
        Object* chase = there ? il::get<Object*>(s.officer.object, "PursuitBehaviour", nullptr) : nullptr;
        bool chasing = il::alive(chase) && yes(chase, "get_Enabled");
        if (there && chasing && (s.left -= dt) > 0 && apart(placeOf(s.officer.object), s.to) > 12 && !yes(chase, "get_IsTargetImmediatelyVisible")) return aim(s.officer.object, s.to), false;
        s.officer.set(nullptr);
        return true;
    });
}

static Object* emptyObject(const char* name) {
    Object* made = il::create(unity("GameObject"));
    if (made) il::call(made, ".ctor", {il::str(name)}, "String");
    return il::alive(made) ? made : nullptr;
}

static Object* routeRound(Object* holder, Vec3 at) {
    static const float round[][2] = {{0, 0}, {9, 4}, {-5, 10}, {-10, -6}, {6, -9}};
    Object* route = il::call(holder, "AddComponent", {il::typeOf(il::cls("ScheduleOne.NPCs.Behaviour", "FootPatrolRoute"))}, "Type");
    Object* points = il::newArray(unity("Transform"), 5);
    if (!il::alive(route) || !points) return nullptr;
    il::setRef(route, "Waypoints", points);
    il::setRef(route, "RouteName", il::str("search"));
    Object* parent = il::call(holder, "get_transform");
    for (int i = 0; i < 5; i++) {
        Object* point = emptyObject("leet search point");
        if (!point) return nullptr;
        Object* t = il::call(point, "get_transform");
        Vec3 to{at.x + round[i][0], at.y, at.z + round[i][1]};
        il::call(t, "SetParent", {parent}, "Transform");
        il::call(t, "set_position", {&to});
        int index = i;
        il::call(points, "SetValue", {t, &index}, "Object,Int32");
    }
    return route;
}

static bool complete(Object* route) {
    auto points = il::array(il::get<Object*>(route, "Waypoints", nullptr));
    return points.size() == 5 && std::all_of(points.begin(), points.end(), [](Object* t) { return il::alive(t); });
}

static void destroy(Object* o) {
    if (il::alive(o)) il::callStatic(unity("Object"), "Destroy", {o}, "Object");
}

static void hurry(Object* officer, bool run) {
    Object* move = il::alive(officer) ? il::call(officer, "get_Movement") : nullptr;
    Object* control = il::alive(move) ? il::call(move, "get_SpeedController") : nullptr;
    if (!control) return;
    float speed = 0.5f;
    int priority = 5, share = 0;
    if (run) il::call(control, "AddSpeedControl", {il::str("leet_search"), &speed, &priority, &share});
    else if (il::value(il::call(control, "DoesSpeedControlExist", {il::str("leet_search")}), false)) il::call(control, "RemoveSpeedControl", {il::str("leet_search")});
}

static void slow(Party& p) {
    if (std::exchange(p.hurried, false))
        for (auto& o : p.officers) hurry(o.object, false);
}

static void close(Party& p) {
    slow(p);
    if (p.group.object) il::call(p.group.object, "DisbandGroup");
    for (auto& o : p.officers) o.set(nullptr);
    destroy(p.holder.object);
    p.group.set(nullptr), p.holder.set(nullptr);
}

bool startSearch(const Search& search, int officers) {
    if (parties.size() >= 2 || pool().empty()) return logf("police: nobody free to search"), false;
    Object* law = il::singleton(il::cls("ScheduleOne.Law", "LawManager"));
    Party p;
    p.search = search;
    p.holder.set(emptyObject("leet search"));
    Object* route = p.holder.object ? routeRound(p.holder.object, vec(search.at)) : nullptr;
    Object* group = route && complete(route) && law ? il::call(law, "StartFootpatrol", {route, &officers}) : nullptr;
    p.group.set(group);
    if (group)
        for (Object* o : il::list(il::get<Object*>(group, "Members", nullptr))) p.officers.push_back({}), p.officers.back().set(o), hurry(o, true);
    p.hurried = true;
    logf("police: search party of %d %s", (int)p.officers.size(), group ? "ok" : "failed");
    if (p.officers.empty()) return close(p), false;
    parties.push_back(std::move(p));
    return true;
}

static bool question(Party& p, const std::vector<Suspect>& all, bool busy, float dt) {
    const Suspect* s = suspectOf(all, p.search.who);
    if (!s || s->away || s->level) return false;
    Object* by = nullptr;
    for (auto& o : p.officers)
        if (il::alive(o.object) && apart(placeOf(o.object), s->at) < 15 && notices(o.object, *s)) by = o.object;
    if ((busy && il::value(il::call(s->player, "get_IsLocalPlayer"), true)) || s->inCar || !suspicious(p.search, spot(s->at), by, dt)) return false;
    il::call(by, "BeginBodySearch_Networked", {il::str(s->code)});
    logf("police: an officer searches somebody close to the scene");
    return true;
}

void searchTick(const std::vector<Suspect>& all, bool busy, float dt) {
    std::erase_if(parties, [&](Party& p) {
        bool any = false;
        for (auto& o : p.officers)
            if (il::alive(o.object) && apart(placeOf(o.object), vec(p.search.at)) < 20) any = true;
        if (any) slow(p), p.search.left -= dt;
        else p.search.left -= dt * 0.3f;
        const Suspect* s = suspectOf(all, p.search.who);
        if (p.search.left > 0 && !(s && s->level > 1) && !question(p, all, busy, dt)) return false;
        close(p);
        return true;
    });
}

static Object* checkpoints() { return il::singleton(il::cls("ScheduleOne.Law", "CheckpointManager")); }
static Object* checkpoint(int where) {
    Object* c = checkpoints() ? il::call(checkpoints(), "GetCheckpoint", {&where}) : nullptr;
    return il::alive(c) ? c : nullptr;
}
static bool clear(Vec3 at, const std::vector<Suspect>& all) {
    return std::none_of(all.begin(), all.end(), [&](const Suspect& s) { return !s.away && apart(s.at, at) < 50; });
}
static void setBlock(int where, bool on) {
    int officers = 2;
    il::call(checkpoints(), "SetCheckpointEnabled", {&where, &on, &officers});
}

int roadblock(Vec3 at, int count, const std::vector<Suspect>& all) {
    std::vector<std::pair<float, int>> order;
    for (int i = 0; i < 4; i++) {
        Object* c = checkpoint(i);
        if (c && il::value(il::call(c, "get_ActivationState"), 1) == 0 && clear(placeOf(c), all)) order.push_back({apart(placeOf(c), at), i});
    }
    std::sort(order.begin(), order.end());
    int made = (int)blocked.size();
    for (auto& [away, where] : order) {
        if (made >= count || away > 400 || (int)pool().size() < 2) break;
        setBlock(where, true);
        bool ok = il::value(il::call(checkpoint(where), "get_ActivationState"), 0) == 1;
        logf("police: roadblock %d, %.0f m away, %s", where, away, ok ? "ok" : "failed");
        if (ok) blocked.push_back({where, 300}), made++;
    }
    return made;
}

void blocksTick(const std::vector<Suspect>& all, float dt) {
    std::erase_if(blocked, [&](Block& b) {
        if ((b.left -= dt) > 0) return false;
        Object* c = checkpoint(b.where);
        if (c && !clear(placeOf(c), all)) return false;
        if (c) setBlock(b.where, false), logf("police: roadblock %d is over", b.where);
        return true;
    });
}

void sendHome() {
    for (auto& s : sent) s.officer.set(nullptr);
    for (auto& p : parties) {
        for (auto& o : p.officers) o.set(nullptr);
        p.group.set(nullptr), p.holder.set(nullptr);
    }
    sent.clear(), parties.clear(), blocked.clear();
    holding = 0;
}
}
