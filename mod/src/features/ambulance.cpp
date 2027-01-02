#include "ambulance_core.hpp"
#include "beacon.hpp"
#include "models.hpp"
#include "npcs.hpp"
#include "places_build.hpp"
#include "raid_road.hpp"
#include "townjobs.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <utility>

namespace ambulance {
struct Medic { npcs::Id id = 0; float asked = -99; };
struct Crew {
    std::vector<Medic> medics;
    il::Held van, patient;
    Vec3 goal;
    Run run;
};
struct Hurt { il::Held npc; Call call; bool served = false, seen = false; };
struct Bag { il::Held npc, made; bool shown = true; };
static auto& out = *new std::vector<std::unique_ptr<Crew>>;
static auto& hurt = *new std::vector<std::unique_ptr<Hurt>>;
static auto& bags = *new std::vector<std::unique_ptr<Bag>>;
static float clockNow, lookWait, dressWait, rest;
static unsigned serial;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static bool yes(Object* o, const char* getter) { return il::value(il::call(o, getter), false); }
static void drop(il::Held& h) {
    if (il::alive(h.object)) il::callStatic(unity("Object"), "Destroy", {h.object}, "Object");
    h.set(nullptr);
}
static Object* bodyOf(const Medic& m) {
    Object* body = npcs::object(m.id);
    return body && yes(body, "get_IsConscious") ? body : nullptr;
}
static Object* healthOf(Object* npc) {
    Object* h = il::alive(npc) ? il::get<Object*>(npc, "Health", nullptr) : nullptr;
    return il::alive(h) ? h : nullptr;
}
static bool down(Object* npc) { return healthOf(npc) && !yes(npc, "get_IsConscious"); }

static void listen(float dt) {
    std::erase_if(hurt, [&](auto& h) {
        h->call.age += dt;
        bool over = !il::alive(h->npc.object) || !down(h->npc.object) || h->call.age > 900;
        if (over) h->npc.set(nullptr);
        return over;
    });
    if ((lookWait += dt) < 2) return;
    lookWait = 0;
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.NPCs", "NPCManager"), "NPCRegistry", &all);
    for (Object* npc : il::list(all)) {
        if (!il::alive(npc) || !down(npc) || npcs::kindOf(npc) != npcs::Kind::Game) continue;
        if (std::any_of(hurt.begin(), hurt.end(), [&](auto& h) { return h->npc.object == npc; })) continue;
        auto& h = hurt.emplace_back(std::make_unique<Hurt>());
        h->npc.set(npc), h->call.delay = delayOf((unsigned)rand());
    }
    for (auto& h : hurt) {
        h->call.dead = yes(healthOf(h->npc.object), "get_IsDead"), h->call.inside = yes(h->npc.object, "get_isInBuilding");
        h->call.away = road::watcher(road::spotOf(h->npc.object));
    }
}

static Vec3 besides(Object* van, int seat) {
    Object* t = il::call(van, "get_transform");
    Vec3 right = il::value(il::call(t, "get_right"), Vec3{1, 0, 0}), ahead = il::value(il::call(t, "get_forward"), Vec3{0, 0, 1}), found;
    Vec3 at = road::spotOf(van) + right * (seat % 2 ? 2.2f : -2.2f) + ahead * 0.8f;
    return road::ground(at, 2.5f, found) ? found : at;
}

static bool send(Hurt& h) {
    Vec3 at = road::spotOf(h.npc.object);
    road::Spot from, to;
    if (!road::kerb(at, {}, to)) to.at = at;
    if (road::flat(to.at, at) > 55 || !road::entry(to.at, {to.at}, from)) return false;
    auto models = road::models();
    if (std::none_of(models.begin(), models.end(), [](const road::Model& m) { return m.code == "veeper"; })) return false;
    Object* van = road::make("veeper", from);
    if (!van) return false;
    auto c = std::make_unique<Crew>();
    c->van.set(van), c->patient.set(h.npc.object), c->goal = to.at;
    int white = 3;
    il::call(van, "SendOwnedColor", {&white});
    for (int i = 0; i < 2; i++) {
        npcs::Spec s;
        s.name = "Paramedic", s.look = npcs::Look::Medic, s.place = besides(van, i), s.seed = ++serial * 7919u + 113;
        if (npcs::Id id = npcs::spawn(s)) c->medics.push_back({id});
    }
    if (c->medics.empty()) return road::scrap(van), false;
    logf("ambulance: on its way, %.0f m, patient %s", road::flat(from.at, at), h.call.dead ? "dead" : "knocked out");
    h.served = true;
    out.push_back(std::move(c));
    return true;
}

static void board(Crew& c) {
    for (auto& m : c.medics) {
        Object* body = bodyOf(m);
        if (!body || yes(body, "get_IsInVehicle")) continue;
        Vec3 van = road::spotOf(c.van.object);
        if (c.run.phase == Phase::Load || road::flat(npcs::placeOf(m.id), van) < 4.8f) npcs::wait(m.id), il::call(body, "EnterVehicle", {nullptr, c.van.object});
        else if (clockNow - m.asked > 4) m.asked = clockNow, npcs::walk(m.id, besides(c.van.object, int(&m - c.medics.data())));
    }
}

static void kneel(Object* body, bool on) { il::call(body, "SetCrouched_Networked", {&on}); }

static void heal(Crew& c) {
    Object* health = healthOf(c.patient.object);
    npcs::Id lead = c.medics[0].id;
    if (!health) return;
    if (yes(health, "get_IsDead")) {
        npcs::say(lead, "We were too late. Call it in.", 5);
        return;
    }
    il::call(health, "Revive");
    npcs::say(lead, "There you are. Easy now, stay down a minute.", 5);
    logf("ambulance: %s is back on their feet", yes(c.patient.object, "get_IsConscious") ? "the patient" : "nobody");
}

static void end(Crew& c, const Eye& e) {
    for (auto& m : c.medics) {
        if (!npcs::exists(m.id)) continue;
        Object* body = bodyOf(m);
        if (e.hidden && body && yes(body, "get_IsInVehicle")) npcs::remove(m.id);
        else npcs::leave(m.id);
    }
    if (il::alive(c.van.object)) road::abandon(c.van.object);
    c.van.set(nullptr), c.patient.set(nullptr);
}

static bool fightNear(Vec3 at) {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.NPCs", "NPCManager"), "NPCRegistry", &all);
    for (Object* npc : il::list(all)) {
        if (!il::alive(npc) || road::flat(road::spotOf(npc), at) > 22 || !yes(npc, "get_IsConscious")) continue;
        Object* mind = il::call(npc, "get_Behaviour");
        Object* fight = il::alive(mind) ? il::get<Object*>(mind, "CombatBehaviour", nullptr) : nullptr;
        if (il::alive(fight) && il::get<bool>(fight, "<Enabled>k__BackingField", false)) return true;
    }
    return false;
}

static bool live(Crew& c, float dt) {
    Eye e;
    Object* van = il::alive(c.van.object) ? c.van.object : nullptr;
    e.van = van != nullptr, e.standing = false, e.aboard = van != nullptr;
    int up = 0;
    if (van && c.run.phase == Phase::Load) board(c);
    for (auto& m : c.medics) {
        Object* body = bodyOf(m);
        bool loading = npcs::exists(m.id) && !npcs::object(m.id);
        if (!body && !loading) continue;
        up++, e.standing = true, e.aboard &= body && yes(body, "get_IsInVehicle");
    }
    e.aboard &= up > 0;
    e.patient = il::alive(c.patient.object) && (down(c.patient.object) || c.run.healed);
    Vec3 sick = e.patient ? road::spotOf(c.patient.object) : c.goal;
    e.danger = c.run.phase >= Phase::Coming && c.run.phase <= Phase::Treat && fightNear(sick);
    for (auto& m : c.medics) e.there |= bodyOf(m) && road::flat(npcs::placeOf(m.id), sick) < 2.4f;
    if (van) {
        Object* agent = il::get<Object*>(van, "Agent", nullptr);
        Vec3 at = road::spotOf(van);
        e.driving = il::alive(agent) && (yes(agent, "get_AutoDriving") || yes(agent, "get_NavigationCalculationInProgress"));
        e.away = road::flat(at, c.goal), e.speed = road::speedOf(van), e.watcher = road::watcher(at), e.hidden = c.run.phase == Phase::Leaving && road::hidden(at);
    }
    Act act = step(c.run, e, dt);
    auto each = [&](auto what) {
        for (auto& m : c.medics)
            if (Object* body = bodyOf(m)) what(m, body, int(&m - c.medics.data()));
    };
    switch (act) {
        case Act::Drive: road::drive(van, c.goal, true, true), road::lights(van); break;
        case Act::GetOut:
            if (van) road::halt(van);
            each([&](Medic& m, Object* body, int i) {
                float turn = (float)i * 2.4f + 0.6f;
                Vec3 want = sick + Vec3{std::sin(turn) * 1.1f, 0, std::cos(turn) * 1.1f}, found;
                il::call(body, "ExitVehicle"), npcs::walk(m.id, road::ground(want, 2, found) ? found : want, true), m.asked = clockNow;
            });
            break;
        case Act::Kneel:
            npcs::say(c.medics[0].id, "Give them some room, please!", 4);
            each([&](Medic& m, Object* body, int) { npcs::wait(m.id), kneel(body, true); });
            break;
        case Act::Heal: heal(c); break;
        case Act::Return:
            each([&](Medic& m, Object* body, int) { kneel(body, false), m.asked = -99; });
            if (van) board(c);
            break;
        case Act::Board: if (van) board(c); break;
        case Act::DriveOff: {
            road::Spot to;
            if (van && road::away(road::spotOf(van), to)) road::drive(van, to.at, false, true);
            break;
        }
        case Act::End: return end(c, e), false;
        default: break;
    }
    return true;
}

void tick(const Frame&, bool on, float dt) {
    clockNow += dt, rest -= dt;
    std::erase_if(out, [&](auto& c) { return !live(*c, dt); });
    if (!on || !npcs::ready()) return;
    listen(dt);
    if (rest > 0 || out.size() >= 2) return;
    for (auto& h : hurt) {
        if (h->served || !due(h->call)) continue;
        rest = send(*h) ? 12.f : 6.f;
        return;
    }
}

static Object* layerOf(Object* npc, int& layer) {
    layer = il::value(il::call(il::call(npc, "get_gameObject"), "get_layer"), 0);
    Object* avatar = il::call(npc, "get_Avatar");
    return il::alive(avatar) ? il::call(avatar, "get_RightHandContainer") : nullptr;
}

static std::vector<Object*> looks(std::initializer_list<const char*> names) {
    std::vector<Object*> all;
    for (const char* n : names)
        if (Object* m = places::paint(n)) all.push_back(m);
    return all.size() == names.size() ? all : std::vector<Object*>{};
}

static void carry(const std::vector<Object*>& medics) {
    std::erase_if(bags, [&](auto& b) {
        if (il::alive(b->npc.object) && il::alive(b->made.object) && std::find(medics.begin(), medics.end(), b->npc.object) != medics.end()) return false;
        drop(b->made), b->npc.set(nullptr);
        return true;
    });
    for (Object* npc : medics) {
        if (std::any_of(bags.begin(), bags.end(), [&](auto& b) { return b->npc.object == npc; })) continue;
        int layer = 0;
        Object* hand = layerOf(npc, layer);
        auto paints = looks({"paint-a3160f", "bag_black", "paint-c9cdd0", "paint-f2f2f0"});
        Object* mesh = models::mesh("jobs/medic_bag.mesh");
        Object* made = il::alive(hand) && mesh && !paints.empty() ? models::attach(hand, "leet medic bag", mesh, paints, layer) : nullptr;
        if (!made) continue;
        bags.push_back(std::make_unique<Bag>()), bags.back()->npc.set(npc), bags.back()->made.set(made);
    }
    for (auto& b : bags) {
        bool show = !yes(b->npc.object, "get_IsInVehicle");
        if (std::exchange(b->shown, show) != show) il::call(b->made.object, "SetActive", {&show});
        Quat level = il::value(il::call(places::transformOf(b->npc.object), "get_rotation"), Quat{});
        il::call(places::transformOf(b->made.object), "set_rotation", {&level});
    }
}

void dress(float dt) {
    if ((dressWait += dt) < 0.4f) return;
    dressWait = 0;
    auto medics = npcs::wearing(npcs::Look::Medic);
    carry(medics);
    for (Object* npc : medics) {
        Object* van = il::call(npc, "get_CurrentVehicle");
        if (il::alive(van)) beacon::wear(van, beacon::Kind::Medic);
    }
}

void leave() {
    for (auto& c : out) c->van.set(nullptr), c->patient.set(nullptr);
    for (auto& h : hurt) h->npc.set(nullptr);
    for (auto& b : bags) drop(b->made), b->npc.set(nullptr);
    out.clear(), hurt.clear(), bags.clear(), lookWait = dressWait = rest = 0;
}
}
