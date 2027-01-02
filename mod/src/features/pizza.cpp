#include "townjobs.hpp"
#include "models.hpp"
#include "npcs.hpp"
#include "pizza_core.hpp"
#include "places_build.hpp"
#include "raid_road.hpp"
#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace pizza {
struct Courier {
    npcs::Id id = 0;
    il::Held car;
    Vec3 door, kerb;
    Round round;
    float asked = -99;
    bool sold = false;
};
struct Bag { il::Held npc, made; bool shown = true; };
static auto& out = *new std::vector<std::unique_ptr<Courier>>;
static auto& bags = *new std::vector<std::unique_ptr<Bag>>;
static float wait = 60, clockNow, dressWait;
static unsigned serial;

static bool yes(Object* o, const char* getter) { return il::value(il::call(o, getter), false); }
static Object* bodyOf(const Courier& c) {
    Object* body = npcs::object(c.id);
    return body && yes(body, "get_IsConscious") ? body : nullptr;
}

static void offer(Courier* c) {
    static const char* const lines[] = {"Got a hot one here. Three streets left and my knees hurt.", "Sorry, cannot chat. Thirty minutes or I pay for it.", "You did not order this, did you?"};
    std::vector<npcs::Choice> choices;
    if (!c->sold)
        choices.push_back({"Sell me a slice ($15)", [id = c->id] {
            auto it = std::find_if(out.begin(), out.end(), [&](auto& o) { return o->id == id; });
            Object* player = nullptr;
            il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "Local", &player);
            Object* health = il::alive(player) ? il::get<Object*>(player, "Health", nullptr) : nullptr;
            if (it == out.end() || (*it)->sold || !il::alive(health)) return;
            if (game::status().cash < 15) return void(npcs::talk(id, "Fifteen dollars. Come back when you have it."));
            float more = 30;
            game::addCash(-15), il::call(health, "RecoverHealth", {&more});
            (*it)->sold = true;
            npcs::talk(id, "There you go. Nobody counts the slices.");
        }});
    npcs::talk(c->id, lines[serial % 3], choices);
}

static bool send() {
    Vec3 me = [] {
        Object* player = nullptr;
        il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "Local", &player);
        return road::spotOf(player);
    }();
    Vec3 door;
    road::Spot from, to;
    if (!npcs::doorway(me, 25, 90, door) || !road::kerb(door, {}, to) || road::flat(to.at, door) > 35 || !road::entry(to.at, {to.at}, from)) return false;
    auto models = road::models();
    auto small_ = std::find_if(models.begin(), models.end(), [](const road::Model& m) { return m.code == "shitbox"; });
    if (models.empty()) return false;
    Object* car = road::make(small_ == models.end() ? models[0].code : small_->code, from);
    if (!car) return false;
    auto c = std::make_unique<Courier>();
    c->car.set(car), c->door = door, c->kerb = to.at;
    int red = 6;
    il::call(car, "SendOwnedColor", {&red});
    npcs::Spec s;
    Vec3 side = from.at + Vec3{std::cos(from.yaw) * -2.2f, 0, std::sin(from.yaw) * 2.2f};
    if (!road::ground(side, 4, s.place)) s.place = side;
    s.name = "Pizza Courier", s.look = npcs::Look::Courier, s.seed = ++serial * 7919u + 71;
    c->id = npcs::spawn(s);
    if (!c->id) return il::call(car, "DestroyVehicle"), false;
    offer(c.get());
    logf("pizza: a courier starts %.0f m from the door", road::flat(from.at, door));
    out.push_back(std::move(c));
    return true;
}

static void sit(Courier& c) {
    Object* body = bodyOf(c);
    if (!body || !il::alive(c.car.object) || yes(body, "get_IsInVehicle")) return;
    Vec3 car = road::spotOf(c.car.object);
    if (c.round.phase == Phase::Load || road::flat(npcs::placeOf(c.id), car) < 4.5f) npcs::wait(c.id), il::call(body, "EnterVehicle", {nullptr, c.car.object});
    else if (clockNow - c.asked > 4) {
        Vec3 found;
        c.asked = clockNow;
        npcs::walk(c.id, road::ground(car, 4, found) ? found : car);
    }
}

static bool live(Courier& c, float dt) {
    Object *body = bodyOf(c), *car = il::alive(c.car.object) ? c.car.object : nullptr;
    if (c.round.phase == Phase::Load && body) sit(c);
    Eye e;
    e.car = car != nullptr, e.standing = npcs::exists(c.id) && (body || !npcs::object(c.id));
    e.aboard = body && yes(body, "get_IsInVehicle"), e.there = npcs::arrived(c.id);
    if (car) {
        Object* agent = il::get<Object*>(car, "Agent", nullptr);
        Vec3 at = road::spotOf(car);
        e.driving = il::alive(agent) && (yes(agent, "get_AutoDriving") || yes(agent, "get_NavigationCalculationInProgress"));
        e.away = road::flat(at, c.kerb), e.speed = road::speedOf(car), e.watcher = road::watcher(at), e.hidden = c.round.phase == Phase::Leaving && road::hidden(at);
    }
    switch (step(c.round, e, dt)) {
        case Act::Drive: road::drive(car, c.kerb, false, true), road::lights(car); break;
        case Act::GetOut: road::halt(car), il::call(body, "ExitVehicle"), npcs::walk(c.id, c.door); break;
        case Act::Knock: npcs::say(c.id, "Pizza! Still hot!", 4); break;
        case Act::Return: c.asked = -99, sit(c); break;
        case Act::Board: sit(c); break;
        case Act::DriveOff: {
            road::Spot to;
            if (road::away(road::spotOf(car), to)) road::drive(car, to.at, false, true);
            break;
        }
        case Act::End:
            if (e.aboard && e.hidden) road::scrap(car), car = nullptr, npcs::remove(c.id);
            else if (npcs::exists(c.id)) npcs::leave(c.id);
            if (car) road::abandon(car);
            c.car.set(nullptr);
            return false;
        default: break;
    }
    return true;
}

void tick(const Frame&, bool on, float dt) {
    clockNow += dt;
    std::erase_if(out, [&](auto& c) { return !live(*c, dt); });
    if (!on || !npcs::ready() || (wait -= dt) > 0) return;
    int clock = il::value(il::call(il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager")), "get_CurrentTime"), 1200);
    wait = pause(clock, (unsigned)rand());
    if (open(clock) && out.size() < 2 && !send()) wait = 30;
}

static Object* make(Object* npc) {
    Object* avatar = il::call(npc, "get_Avatar");
    Object* hand = il::alive(avatar) ? il::call(avatar, "get_RightHandContainer") : nullptr;
    Object *red = places::paint("bag_red"), *black = places::paint("bag_black"), *white = places::paint("bag_print"), *steel = places::paint("farm_steel");
    if (!il::alive(hand) || !red || !black || !white || !steel) return nullptr;
    return models::attach(hand, "leet pizza", models::mesh("jobs/pizza_bag.mesh"), {red, black, white, steel}, il::value(il::call(il::call(npc, "get_gameObject"), "get_layer"), 0));
}

void dress(float dt) {
    if ((dressWait += dt) < 0.5f) return;
    dressWait = 0;
    std::erase_if(bags, [](auto& b) {
        if (il::alive(b->npc.object) && il::alive(b->made.object)) return false;
        b->npc.set(nullptr), b->made.set(nullptr);
        return true;
    });
    auto all = npcs::wearing(npcs::Look::Courier);
    for (Object* npc : all) {
        if (std::any_of(bags.begin(), bags.end(), [&](auto& b) { return b->npc.object == npc; })) continue;
        if (Object* made = make(npc)) bags.push_back(std::make_unique<Bag>()), bags.back()->npc.set(npc), bags.back()->made.set(made);
    }
    for (auto& b : bags) {
        bool here = std::find(all.begin(), all.end(), b->npc.object) != all.end();
        if (!here) {
            il::callStatic(il::cls("UnityEngine", "Object"), "Destroy", {b->made.object}, "Object");
            b->made.set(nullptr);
            continue;
        }
        bool show = !yes(b->npc.object, "get_IsInVehicle");
        if (std::exchange(b->shown, show) != show) il::call(b->made.object, "SetActive", {&show});
        Quat level{};
        Object* t = places::transformOf(b->made.object);
        Object* body = places::transformOf(b->npc.object);
        level = il::value(il::call(body, "get_rotation"), Quat{});
        il::call(t, "set_rotation", {&level});
    }
}

void leave() {
    for (auto& c : out) c->car.set(nullptr);
    for (auto& b : bags) b->npc.set(nullptr), b->made.set(nullptr);
    out.clear(), bags.clear();
    wait = 60;
}
}
