#include "defence.hpp"
#include "gangs.hpp"
#include "npcs.hpp"
#include "raid_road.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace defence {
using heist::Phase;
using heist::Role;
using heist::Task;

struct Robber {
    npcs::Id id = 0;
    bool down = false, gone = false, armed = false, aboard = false, fighting = false, fresh = true;
    Task shown = Task::Ride;
    float began = 0, sent = -99, moved = 0, acted = -99, asked = -99;
    Vec3 goal, last;
    Object* foe = nullptr;
};
struct Ride { il::Held car; Vec3 goal; bool fast = false; float asked = -99, searched = -99; };
struct Raiders {
    int raid = 0, serial = 0, door = 0, guns = 1;
    std::string site;
    Door place;
    heist::Heist h;
    std::vector<Robber> men;
    std::vector<Ride> rides;
    std::vector<Rack> racks;
    unsigned seed = 1;
    float age = 0;
    bool sent = false, failed = false, rolling = false, warned = false;
};
struct Stray { npcs::Id id = 0; float left = 20; };

static Raiders& now = *new Raiders;
static std::vector<Stray> strays;
static std::vector<il::Held> officers;
static float clockNow, policeWait;
static int serials;

static Object* bodyOf(const Robber& r) { return r.down || r.gone ? nullptr : npcs::object(r.id); }
static bool yes(Object* o, const char* getter) { return il::value(il::call(o, getter), false); }
static Object* fightOf(Object* npc) {
    Object* all = il::alive(npc) ? il::call(npc, "get_Behaviour") : nullptr;
    Object* one = il::alive(all) ? il::get<Object*>(all, "CombatBehaviour", nullptr) : nullptr;
    return il::alive(one) ? one : nullptr;
}
static void hold(Object* body, const char* what) { il::call(body, "SetEquippable_Networked_Return", {nullptr, il::str(what)}); }
static void calmDown(Robber& r) {
    if (!std::exchange(r.fighting, false)) return;
    if (Object* fight = fightOf(bodyOf(r))) il::call(fight, "Disable_Server");
    r.foe = nullptr;
}
static void stepOut(Object* body) {
    if (body && yes(body, "get_IsInVehicle")) il::call(body, "ExitVehicle");
}

int rankNow() { return il::value(il::call(il::singleton(il::cls("ScheduleOne.Levelling", "LevelManager")), "get_Rank"), 0); }

bool raider(Object* npc) {
    return npc && std::any_of(now.men.begin(), now.men.end(), [&](const Robber& r) { return bodyOf(r) == npc; });
}
std::vector<Object*> raidersOut() {
    std::vector<Object*> out;
    for (auto& r : now.men)
        if (Object* body = bodyOf(r)) out.push_back(body);
    return out;
}

static bool spawnMan(int i, Vec3 at) {
    static const char* const names[] = {"Rook", "Dutch", "Spanner", "Moth", "Pike", "Wren", "Cobb", "Nails", "Fox", "Tully", "Brick", "Sable"};
    npcs::Spec s;
    unsigned pick = now.seed + (unsigned)i * 5;
    s.name = names[pick % 12], s.place = at, s.health = 100, s.look = npcs::Look((int)npcs::Look::Masked1 + (int)((now.seed + (unsigned)i) % 3));
    s.sex = pick % 4 == 3 ? npcs::Sex::Female : npcs::Sex::Male, s.seed = (now.seed * 31 + (unsigned)i * 7919) | 1;
    Robber r;
    r.id = npcs::spawn(s);
    if (!r.id) return false;
    now.men.push_back(r);
    npcs::whenOver(r.id, [serial = now.serial, id = r.id](npcs::End how) {
        if (now.serial != serial) return;
        for (auto& m : now.men)
            if (m.id == id) (how == npcs::End::Removed ? m.gone : m.down) = true;
    });
    return true;
}

static std::vector<Object*> spawnCars(int wanted, int& seats) {
    auto all = road::models();
    std::vector<Object*> out;
    int most = 0;
    for (auto& m : all) most = std::max(most, m.seats);
    std::erase_if(all, [&](const road::Model& m) { return m.seats < std::min(most, 4); });
    if (all.empty()) return out;
    seats = 9;
    std::vector<road::Model> picked;
    for (int i = 0; i < heist::carsMost; i++) picked.push_back(all[(now.seed + (unsigned)i) % all.size()]), seats = std::min(seats, picked.back().seats);
    heist::Crew crew = heist::crewFor(wanted, seats, heist::crewMost);
    std::vector<Vec3> starts, ends;
    for (int c = 0; c < crew.cars; c++) {
        road::Spot from, to;
        if (!road::kerb(now.place.at, ends, to) || !road::entry(now.place.at, starts, from)) break;
        Object* car = road::make(picked[(size_t)c].code, from);
        if (!car) break;
        starts.push_back(from.at), ends.push_back(to.at);
        Ride& ride = now.rides.emplace_back();
        ride.car.set(car), ride.goal = to.at;
        out.push_back(car);
        logf("raids: a %s starts %.0f m away and stops %.0f m from the door", picked[(size_t)c].code.c_str(), road::flat(from.at, now.place.at), road::flat(to.at, now.place.at));
    }
    return out;
}

static Vec3 besides(Object* car, int seat) {
    Object* t = il::alive(car) ? il::call(car, "get_transform") : nullptr;
    Vec3 right = il::value(il::call(t, "get_right"), Vec3{1, 0, 0}), ahead = il::value(il::call(t, "get_forward"), Vec3{0, 0, 1}), found;
    Vec3 at = road::spotOf(car) + right * (seat % 2 ? 2.f : -2.f) + ahead * (seat < 2 ? 0.7f : -0.8f);
    return road::ground(at, 2.5f, found) ? found : at;
}

static void send(const State& s) {
    const Raid& r = s.raid;
    const Site* site = siteOf(s, r.site);
    auto& doors = doorsOf(r.site);
    int serial = ++serials;
    now = {};
    now.raid = r.id, now.serial = serial, now.site = r.site, now.sent = true, now.guns = r.strength;
    now.seed = s.seed ^ (unsigned)r.id * 2654435761u;
    if (doors.empty()) return void(now.failed = true);
    now.door = (int)((size_t)r.id % doors.size()), now.place = doors[(size_t)now.door];
    int room = heist::crewMost - gangs::peopleOut(), wanted = std::min(r.people, room), seats = 0;
    auto cars = spawnCars(wanted, seats);
    heist::Crew crew = heist::crewFor(wanted, cars.empty() ? 0 : seats, (int)cars.size() * seats > 0 ? std::min(room, (int)cars.size() * seats) : room);
    crew.cars = std::min(crew.cars, (int)cars.size());
    Vec3 foot;
    if (crew.people && cars.empty() && !road::unseen(now.place.at, 45, 120, foot)) crew = {};
    now.h = heist::begin(crew, breakIn(site ? *site : Site{}), site && site->alarm);
    for (int i = 0; i < crew.people; i++) {
        const heist::Man& m = now.h.men[(size_t)i];
        Vec3 at = m.car >= 0 ? besides(cars[(size_t)m.car], m.seat) : foot + Vec3{(float)(i % 3) * 1.2f, 0, (float)(i / 3) * 1.2f};
        if (!spawnMan(i, at)) break;
    }
    while (now.rides.size() > now.h.cars.size()) road::abandon(now.rides.back().car.object), now.rides.back().car.set(nullptr), now.rides.pop_back();
    now.failed = !crew.people || (int)now.men.size() < crew.people;
    now.rolling = cars.empty();
    if (!now.failed) bar(r.site, true);
    logf("raids: raid %d, %d people, %d cars, %s", r.id, (int)now.men.size(), (int)cars.size(), now.failed ? "nobody could be sent" : cars.empty() ? "on foot" : "by car");
}

static void board() {
    bool all = true;
    for (size_t i = 0; i < now.men.size(); i++) {
        Robber& r = now.men[i];
        if (r.down || r.gone) continue;
        Object* body = bodyOf(r);
        if (body && !r.aboard) npcs::wait(r.id), il::call(body, "EnterVehicle", {nullptr, now.rides[(size_t)now.h.men[i].car].car.object}), r.aboard = true;
        all &= r.aboard && body && yes(body, "get_IsInVehicle");
    }
    if (!all && now.age < 12) return;
    now.rolling = true;
    for (auto& r : now.men)
        if (Object* body = bodyOf(r); !body || !yes(body, "get_IsInVehicle")) npcs::remove(r.id), r.gone = true;
    logf("raids: %s", all ? "everybody is in, they drive off" : "not everybody got in, they drive off");
}

static std::vector<Object*> foes() {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &all);
    std::vector<Object*> out = guardBodies();
    for (Object* p : il::list(all))
        if (il::alive(p) && !yes(p, "get_IsUnconscious") && !yes(p, "get_IsArrested") && !yes(p, "get_IsSleeping")) out.push_back(p);
    for (auto& o : officers)
        if (il::alive(o.object) && yes(o.object, "get_IsConscious")) out.push_back(o.object);
    return out;
}

static Object* foeNear(Vec3 at, const std::vector<std::pair<Object*, Vec3>>& all, float reach) {
    Object* best = nullptr;
    for (auto& [who, spot] : all) {
        float d = road::flat(spot, at);
        if (d >= reach || std::fabs(spot.y - at.y) > 6 || road::blocked(at + Vec3{0, 1.4f, 0}, spot + Vec3{0, 0.9f, 0})) continue;
        reach = d, best = who;
    }
    return best;
}

static Vec3 besideDoor(float out, float side) {
    const Door& d = now.place;
    return d.at + d.out * out + Vec3{d.out.z, 0, -d.out.x} * side;
}

static Vec3 goalOf(size_t i) {
    const heist::Man& m = now.h.men[i];
    float lane = ((int)i % 3 - 1) * 0.8f;
    Vec3 want, found;
    switch (m.task) {
        case Task::ToDoor: want = besideDoor(1.f + (float)(i / 3) * 0.9f, lane); break;
        case Task::Watch: want = besideDoor(3.4f, 2.6f); break;
        case Task::Cover: want = besideDoor(-2.2f - (float)(i / 3), lane * 1.6f); break;
        case Task::ToRack:
            if (m.lot >= 0 && m.lot < (int)now.racks.size()) return now.racks[(size_t)m.lot].stand;
            return npcs::placeOf(now.men[i].id);
        case Task::ToCar:
            if (m.car >= 0 && m.car < (int)now.rides.size()) return besides(now.rides[(size_t)m.car].car.object, m.seat);
            want = besideDoor(4, lane);
            break;
        case Task::RunOff: return road::unseen(npcs::placeOf(now.men[i].id), 45, 110, found) ? found : besideDoor(60, lane * 10);
        default: return npcs::placeOf(now.men[i].id);
    }
    return road::ground(want, 1.6f, found) ? found : want;
}

static float closeEnough(Task t) { return t == Task::ToCar ? 2.6f : t == Task::ToDoor ? 1.8f : 2.f; }
static bool walks(Task t) { return t == Task::ToDoor || t == Task::Watch || t == Task::Cover || t == Task::ToRack || t == Task::ToCar || t == Task::RunOff; }

static void face(Object* body, Vec3 at) {
    float time = 0.4f;
    il::call(il::call(body, "get_Movement"), "FacePoint", {&at, &time});
}

static void strike(Robber& r, Object* body) {
    if (clockNow - r.acted < 1.2f) return;
    bool first = r.acted < r.began;
    r.acted = clockNow;
    face(body, now.place.at + Vec3{0, 1.2f, 0});
    if (first) hold(body, "Avatar/Equippables/Hammer");
    Object* avatar = il::call(body, "get_Avatar");
    Object* tool = il::alive(avatar) ? il::call(avatar, "get_CurrentEquippable") : nullptr;
    Class* melee = il::cls("ScheduleOne.AvatarFramework.Equipping", "AvatarMeleeWeapon");
    if (!il::alive(tool) || !il::isA(tool, melee)) tool = fightOf(body) ? il::get<Object*>(fightOf(body), "VirtualPunchWeapon", nullptr) : nullptr;
    if (!il::alive(tool)) return;
    il::call(tool, "Attack");
    Object* thump = il::get<Object*>(tool, "HitSound", nullptr);
    if (il::alive(thump)) il::call(thump, "Play");
}

static void reach(Robber& r, Object* body, int lot) {
    if (clockNow - r.acted < 1.6f) return;
    r.acted = clockNow;
    if (lot >= 0 && lot < (int)now.racks.size()) face(body, now.racks[(size_t)lot].face + Vec3{0, 0.8f, 0});
    il::call(body, "SetAnimationTrigger_Networked", {nullptr, il::str("GrabItem")});
}

static void attack(size_t i, Object* body, const std::vector<std::pair<Object*, Vec3>>& all) {
    Robber& r = now.men[i];
    Object* foe = foeNear(npcs::placeOf(r.id), all, 24);
    if (!foe || (r.fighting && foe == r.foe && clockNow - r.asked < 6) || clockNow - r.asked < 1.5f) return;
    if (!r.armed) gangs::arm(body, (int)(now.men.size() - i) <= now.guns ? 3 : 1), r.armed = true;
    r.foe = foe, r.asked = clockNow, r.fighting = npcs::fight(r.id, foe);
}

static void perform(size_t i, const std::vector<std::pair<Object*, Vec3>>& all) {
    Robber& r = now.men[i];
    heist::Man& m = now.h.men[i];
    Object* body = bodyOf(r);
    if (!body) return;
    if (m.task != r.shown || r.fresh) {
        r.fresh = false, r.shown = m.task, r.began = clockNow, r.sent = r.moved = -99, r.acted = -99;
        if (m.task != Task::Fight) calmDown(r);
        if (m.task == Task::GetOut || m.task == Task::RunOff) stepOut(body);
        if (m.task == Task::Grab || m.task == Task::Breach) npcs::wait(r.id);
        if (m.task == Task::ToRack || m.task == Task::Cover) hold(body, "");
        if (m.task == Task::Watch) gangs::raiseGun(body);
        if (walks(m.task)) r.goal = goalOf(i);
    }
    if (m.task == Task::Fight) return attack(i, body, all);
    if (m.task == Task::Breach) return strike(r, body);
    if (m.task == Task::Grab) return reach(r, body, m.lot);
    if (m.task == Task::GetIn) {
        if (!yes(body, "get_IsInVehicle") && clockNow - r.acted > 2 && m.car >= 0) r.acted = clockNow, npcs::wait(r.id), il::call(body, "EnterVehicle", {nullptr, now.rides[(size_t)m.car].car.object});
        return;
    }
    if (!walks(m.task)) return;
    if (m.task == Task::ToRack && m.lot < 0) return;
    if (m.task == Task::ToRack) r.goal = goalOf(i);
    Vec3 at = npcs::placeOf(r.id);
    if (road::flat(at, r.last) > 0.6f) r.last = at, r.moved = clockNow;
    bool there = road::flat(at, r.goal) < closeEnough(m.task);
    if (there && m.task == Task::Watch && clockNow - r.acted > 3) r.acted = clockNow, face(body, now.place.at + now.place.out * 20 + Vec3{0, 1.4f, 0});
    bool sent = r.sent > 0;
    if (there || (sent && (clockNow - r.sent < 5 || clockNow - r.moved < 3))) return;
    if (sent && m.task != Task::ToRack) r.goal = goalOf(i);
    r.sent = r.moved = clockNow;
    npcs::walk(r.id, r.goal, true);
}

static void driveAll() {
    for (size_t c = 0; c < now.rides.size(); c++) {
        Ride& ride = now.rides[c];
        const heist::Car& car = now.h.cars[c];
        if (!il::alive(ride.car.object) || car.away) continue;
        if (car.lost || (car.parked && !car.going)) {
            if (ride.asked > 0) ride.asked = -99, road::halt(ride.car.object);
            road::lights(ride.car.object);
            continue;
        }
        bool fast = car.going, turn = fast != ride.fast;
        Vec3 at = road::spotOf(ride.car.object);
        road::Spot out;
        if (turn || (fast && road::flat(at, ride.goal) < 12 && clockNow - ride.searched > 2)) {
            bool found = road::away(at, out);
            if (found) ride.goal = out.at;
            if (found || turn) ride.asked = -99;
            ride.fast = fast, ride.searched = clockNow;
        }
        if (clockNow - ride.asked < 3) continue;
        bool first = ride.asked < 0;
        ride.asked = clockNow;
        road::lights(ride.car.object);
        if (!road::drive(ride.car.object, ride.goal, fast, first) && first) logf("raids: the car could not be sent off");
    }
}

static heist::Eye look(const std::vector<std::pair<Object*, Vec3>>& all) {
    heist::Eye e;
    bool fleeing = now.h.phase == Phase::Fleeing;
    for (size_t i = 0; i < now.men.size(); i++) {
        const Robber& r = now.men[i];
        const heist::Man& m = now.h.men[i];
        heist::Body b;
        b.down = r.down, b.gone = r.gone;
        if (Object* body = bodyOf(r)) {
            Vec3 at = npcs::placeOf(r.id);
            b.seated = yes(body, "get_IsInVehicle");
            b.arrived = m.task == r.shown && walks(m.task) && (m.task != Task::ToRack || m.lot >= 0) && road::flat(at, r.goal) < closeEnough(m.task) && std::fabs(at.y - r.goal.y) < 2.5f;
            b.threatened = !b.seated && now.h.phase >= Phase::Door && foeNear(at, all, 16);
            b.hidden = fleeing && m.bag && !b.seated && road::hidden(at);
        }
        e.men.push_back(b);
    }
    for (size_t c = 0; c < now.rides.size(); c++) {
        heist::Wheels& w = e.cars[c];
        Object* car = now.rides[c].car.object;
        w.alive = il::alive(car);
        if (!w.alive) continue;
        Vec3 at = road::spotOf(car);
        w.speed = road::speedOf(car), w.left = road::flat(at, now.rides[c].goal), w.watcher = road::watcher(at);
        if (fleeing || now.h.phase == Phase::Coming) w.hidden = road::hidden(at);
    }
    return e;
}

static void shout(const char* line) {
    for (size_t i = 0; i < now.men.size(); i++)
        if (bodyOf(now.men[i]) && !now.h.men[i].seated) return void(npcs::say(now.men[i].id, line, 3));
}

static void happen(State& s, const heist::Event& e) {
    Object* body = e.man >= 0 ? bodyOf(now.men[(size_t)e.man]) : nullptr;
    switch (e.what) {
        case heist::What::Open:
            breakOpen(now.site, now.door);
            {
                int fetch = 0;
                for (auto& m : now.h.men) fetch += m.up() && m.role == Role::Carrier;
                now.racks = racksFor(now.site, std::min(fetch, lotsMost), now.seed);
                heist::lots(now.h, (int)now.racks.size());
            }
            shout("We're in. Move!");
            logf("raids: the door is open, %d racks to empty", (int)now.racks.size());
            break;
        case heist::What::Take: {
            int lot = now.h.men[(size_t)e.man].lot;
            Goods g = lot >= 0 && lot < (int)now.racks.size() ? grab(now.racks[(size_t)lot]) : Goods{};
            g.site = now.site, g.holder = e.man;
            if (g.count < 1) heist::nothing(now.h, e.man);
            else if (carry(s, g); body) hold(body, "Avatar/Equippables/TrashBag");
            break;
        }
        case heist::What::Drop:
            if (dropped(s, e.man)) logf("raids: a bag was dropped");
            if (body) hold(body, "");
            break;
        case heist::What::Lose:
            if (lostTo(s, e.man)) logf("raids: a bag is gone");
            break;
        case heist::What::Broken: shout("Forget it, run!"); break;
        case heist::What::Hurry: shout("Cops are coming, hurry!"); break;
    }
}

static void police(float dt) {
    if (!now.h.alarm || now.h.sinceDoor < 30 || now.h.phase > Phase::Leaving || (policeWait += dt) < 2) return;
    policeWait = 0;
    std::erase_if(officers, [](il::Held& o) {
        if (il::alive(o.object) && yes(o.object, "get_IsConscious")) return false;
        o.set(nullptr);
        return true;
    });
    if (officers.empty()) {
        Object* all = nullptr;
        il::getStatic(il::cls("ScheduleOne.Police", "PoliceOfficer"), "Officers", &all);
        std::vector<std::pair<float, Object*>> found;
        for (Object* o : il::list(all)) {
            if (!il::alive(o) || !yes(o, "get_IsConscious") || yes(o, "get_isInBuilding") || yes(o, "get_IsInVehicle")) continue;
            Object* chase = il::get<Object*>(o, "PursuitBehaviour", nullptr);
            if (il::alive(chase) && yes(chase, "get_Enabled")) continue;
            if (float d = road::flat(road::spotOf(o), now.place.at); d < 160) found.push_back({d, o});
        }
        std::sort(found.begin(), found.end(), [](auto& a, auto& b) { return a.first < b.first; });
        for (size_t i = 0; i < found.size() && i < 2; i++) officers.emplace_back().set(found[i].second);
        if (!officers.empty()) logf("raids: %d officers answer the alarm", (int)officers.size());
    }
    auto targets = raidersOut();
    for (auto& o : officers) {
        Vec3 at = road::spotOf(o.object), to = besideDoor(4, -2);
        Object* foe = nullptr;
        float least = 25;
        for (Object* t : targets)
            if (float d = road::flat(road::spotOf(t), at); d < least && !yes(t, "get_IsInVehicle")) least = d, foe = t;
        Object* fight = fightOf(o.object);
        if (!foe) il::call(il::call(o.object, "get_Movement"), "SetDestination", {&to}, "Vector3");
        else if (fight && !yes(fight, "get_Enabled")) il::call(fight, "SetTargetAndEnable_Server", {il::call(foe, "get_NetworkObject")});
    }
}

static void policeHome() {
    for (auto& o : officers) {
        Object* fight = fightOf(o.object);
        if (fight && yes(fight, "get_Enabled")) il::call(fight, "Disable_Server");
        o.set(nullptr);
    }
    officers.clear();
}

static Vec3 whereNow() {
    for (size_t c = 0; c < now.rides.size(); c++)
        if (il::alive(now.rides[c].car.object) && (now.h.phase <= Phase::Coming || (now.h.phase == Phase::Fleeing && now.h.cars[c].going))) return road::spotOf(now.rides[c].car.object);
    Vec3 any = now.place.at;
    for (size_t i = 0; i < now.men.size(); i++) {
        if (now.h.phase != Phase::Fleeing || !bodyOf(now.men[i])) continue;
        any = npcs::placeOf(now.men[i].id);
        if (now.h.men[i].bag) break;
    }
    return any;
}

Report crewStep(State& s, bool calm, float dt) {
    Report r;
    if (s.raid.stage != Stage::Fight || !s.raid.live) return r;
    if (now.raid != s.raid.id) {
        if (!calm) return r;
        raidOver(), send(s);
    }
    r.failed = now.failed, r.at = now.place.at, r.phase = Phase::Coming;
    if (now.failed) return r;
    if (calm) {
        now.age += dt;
        std::vector<std::pair<Object*, Vec3>> all;
        for (Object* o : foes()) all.push_back({o, road::spotOf(o)});
        if (!now.rolling) board();
        else {
            for (auto& e : heist::step(now.h, look(all), dt)) happen(s, e);
            for (size_t i = 0; i < now.men.size(); i++) perform(i, all);
            for (size_t i = 0; i < now.men.size(); i++)
                if (now.h.men[i].task == Task::Gone && !now.men[i].gone) now.men[i].gone = true, npcs::remove(now.men[i].id);
            if (now.h.phase == Phase::Arrived && !std::exchange(now.warned, true)) shout("Go, go, go!");
            driveAll(), police(dt);
        }
    }
    r.phase = now.h.phase, r.how = now.h.how, r.standing = now.h.standing(), r.door = std::max(0.f, now.h.door - now.h.breach), r.at = whereNow();
    r.planned = std::max(0, now.h.lots);
    return r;
}

void raidOver() {
    if (!now.raid) return;
    bar(now.site, false);
    policeHome();
    for (size_t i = 0; i < now.men.size(); i++) {
        Robber& r = now.men[i];
        Object* body = bodyOf(r);
        if (!body) {
            if (!r.down && !r.gone) npcs::remove(r.id);
            continue;
        }
        if (road::hidden(npcs::placeOf(r.id))) {
            npcs::remove(r.id);
            continue;
        }
        calmDown(r), stepOut(body), hold(body, "");
        Vec3 to;
        if (road::unseen(npcs::placeOf(r.id), 45, 110, to)) npcs::walk(r.id, to, true), strays.push_back({r.id, 30});
        else npcs::leave(r.id);
    }
    for (auto& ride : now.rides) road::abandon(ride.car.object), ride.car.set(nullptr);
    for (auto& k : now.racks) k.storage.set(nullptr), k.slot.set(nullptr);
    now = {};
}

void crewTick(float dt) {
    static float wait;
    clockNow += dt;
    if ((wait += dt) < 1) return;
    std::erase_if(strays, [](Stray& s) {
        if (!npcs::object(s.id)) return true;
        if (road::hidden(npcs::placeOf(s.id))) return npcs::remove(s.id), true;
        return (s.left -= wait) < 0 ? npcs::leave(s.id), true : false;
    });
    wait = 0;
    road::tidy();
}

void crewForget() {
    for (auto& ride : now.rides) ride.car.set(nullptr);
    for (auto& k : now.racks) k.storage.set(nullptr), k.slot.set(nullptr);
    for (auto& o : officers) o.set(nullptr);
    officers.clear(), strays.clear();
    now = {};
    road::forget();
}
}
