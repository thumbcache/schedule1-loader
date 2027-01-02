#include "cashtruck.hpp"
#include "beacon.hpp"
#include "cardoors.hpp"
#include "cashtruck_core.hpp"
#include "club_door.hpp"
#include "crime.hpp"
#include "defence_arms.hpp"
#include "gangs.hpp"
#include "garage.hpp"
#include "models.hpp"
#include "module.hpp"
#include "npcs.hpp"
#include "places_build.hpp"
#include "police.hpp"
#include "raid_road.hpp"
#include "robbery.hpp"
#include "style.hpp"
#include "wire.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <utility>

namespace cashtruck {
struct Stop { const char* name; Vec3 at; };
static const Stop stops[] = {{"the bank", {80, 0, 36.6f}}, {"the casino", {8.1f, 0.1f, 93}}, {"the dealership", {39.8f, 0, -42.2f}}, {"the corporate plaza", {57.2f, 0.1f, 79.6f}}};
struct Man { npcs::Id id = 0; float asked = -99; bool armed = false; };
static std::atomic<bool> on{true}, dirty{false};
static auto& wire = *new Wire("cashtruck");
static Shared now_, sent;
static Run run;
static il::Held truck;
static auto& men = *new std::vector<Man>;
static Vec3 goal;
static int stop_, left, last = -1, had;
static unsigned luck;
static float beat, clockNow, dressWait, struckAt = -99, opened;
static bool hit, known;
static nights::Prompt doors;
static nights::Prompt sacks[bags];
static il::Held models_[bags];

static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-cashtruck.ini"; }
static void load() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);)
        if (line.rfind("on=", 0) == 0) on = line != "on=0";
}
static void save() { std::ofstream(file()) << "on=" << on << '\n'; }

static bool yes(Object* o, const char* getter) { return il::value(il::call(o, getter), false); }
static Object* bodyOf(const Man& m) {
    Object* body = npcs::object(m.id);
    return body && yes(body, "get_IsConscious") ? body : nullptr;
}
static Object* vehicleOf(int number) {
    if (number < 0) return nullptr;
    for (Object* v : garage::vehicles())
        if (garage::numberOf(v) == number) return v;
    return nullptr;
}
static Vec3 inside(Object* car, Vec3 spot) { return il::value(il::call(places::transformOf(car), "TransformPoint", {&spot}, "Vector3"), road::spotOf(car)); }

static Vec3 besides(Object* car, int i) {
    Vec3 found, at = inside(car, {i % 2 ? 2.2f : -2.2f, 0.4f, i < 2 ? 0.8f : -1.6f});
    return road::ground(at, 2.5f, found) ? found : at;
}

static Object* nearest(Vec3 at, float reach) {
    Object* best = nullptr;
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &all);
    for (Object* p : il::list(all))
        if (float d = il::alive(p) ? road::flat(road::spotOf(p), at) : 1e9f; d < reach) reach = d, best = p;
    return best;
}

static bool towards(int where) {
    road::Spot kerb;
    if (!road::kerb(stops[where].at, {}, kerb)) return false;
    stop_ = where, goal = kerb.at;
    return true;
}

static bool send() {
    int first = rand() % (int)std::size(stops);
    road::Spot from;
    if (!towards(first) || !road::entry(goal, {goal}, from)) return false;
    Object* made = road::make("veeper", from);
    if (!made) return false;
    truck.set(made), run = {}, men.clear(), left = 3, struckAt = -99, hit = false, luck = (unsigned)rand() % 9973;
    int dark = 1;
    il::call(made, "SendOwnedColor", {&dark});
    for (int i = 0; i < crew; i++) {
        npcs::Spec s;
        s.name = "Cash Guard", s.look = npcs::Look::Cash, s.health = 130, s.place = besides(made, i), s.seed = luck * 31 + (unsigned)i * 7919 + 17;
        if (npcs::Id id = npcs::spawn(s)) men.push_back({id});
    }
    if (men.empty()) return road::scrap(made), truck.set(nullptr), false;
    now_ = {garage::numberOf(made), Phase::Load, 0, luck, {}};
    logf("cashtruck: on its way to %s with %d guards", stops[first].name, (int)men.size());
    return true;
}

static void board() {
    for (auto& m : men) {
        Object* body = bodyOf(m);
        if (body && !yes(body, "get_IsInVehicle")) npcs::wait(m.id), il::call(body, "EnterVehicle", {nullptr, truck.object});
    }
}

static void fight() {
    Object* who = nearest(road::spotOf(truck.object), 70);
    for (auto& m : men) {
        Object* body = bodyOf(m);
        if (!body || yes(body, "get_IsInVehicle")) continue;
        if (!std::exchange(m.armed, true)) defence::arms::ready(body, 3);
        if (clockNow - m.asked < 2.5f) continue;
        m.asked = clockNow, defence::arms::hold(body, 3);
        if (who && crime::sees(body, road::spotOf(who))) npcs::fight(m.id, who);
        else npcs::walk(m.id, besides(truck.object, int(&m - men.data())), true);
    }
}

static void finish() {
    for (auto& m : men) {
        Object* body = bodyOf(m);
        if (body && yes(body, "get_IsInVehicle")) npcs::remove(m.id);
        else if (npcs::exists(m.id)) npcs::leave(m.id);
    }
    if (il::alive(truck.object)) road::abandon(truck.object);
    truck.set(nullptr), men.clear(), now_ = {};
    logf("cashtruck: over");
}

static void live(float dt) {
    Object* car = il::alive(truck.object) ? truck.object : nullptr;
    Eye e;
    e.truck = car != nullptr, e.standing = 0, e.aboard = true, e.stops = left > 0;
    if (car && run.phase == Phase::Load) board();
    for (auto& m : men) {
        Object* body = bodyOf(m);
        bool coming = npcs::exists(m.id) && !npcs::object(m.id);
        if (!body && !coming) continue;
        e.standing++, e.aboard &= body && yes(body, "get_IsInVehicle");
        Object* health = body ? il::get<Object*>(body, "Health", nullptr) : nullptr;
        if (il::alive(health) && il::value(il::call(health, "get_Health"), 130.f) < 128) hit = true;
    }
    if (car) {
        Object* agent = il::get<Object*>(car, "Agent", nullptr);
        Vec3 at = road::spotOf(car);
        e.driving = il::alive(agent) && (yes(agent, "get_AutoDriving") || yes(agent, "get_NavigationCalculationInProgress"));
        e.speed = road::speedOf(car), e.away = road::flat(at, goal), e.watcher = road::watcher(at), e.hidden = run.phase == Phase::Leaving && road::hidden(at);
    }
    e.struck = std::exchange(hit, false);
    Phase before = run.phase;
    switch (step(run, e, dt)) {
        case Act::Go:
            if (left-- > 0 && !towards((stop_ + 1 + rand() % ((int)std::size(stops) - 1)) % (int)std::size(stops))) break;
            road::drive(car, goal, false, true), road::lights(car);
            break;
        case Act::Stop: road::halt(car); break;
        case Act::GetOut:
            road::halt(car);
            for (auto& m : men)
                if (Object* body = bodyOf(m)) il::call(body, "ExitVehicle"), m.asked = -99;
            npcs::say(men[0].id, "We are being hit! Shots fired!", 4);
            crime::reportAll({crime::Kind::Heist, road::spotOf(car), 3, 6, true, 0}, 80);
            break;
        case Act::Won:
            road::halt(car);
            logf("cashtruck: nobody left to guard it");
            break;
        case Act::DriveOff: {
            road::Spot to;
            if (road::away(road::spotOf(car), to)) road::drive(car, to.at, false, true);
            break;
        }
        case Act::End: return finish();
        default: break;
    }
    if (run.phase == Phase::Fight) fight();
    if (before != run.phase) now_.phase = run.phase;
}

void shot(use::V from, use::V way, float range) {
    Object* car = vehicleOf(now_.truck);
    if (!car || (now_.phase != Phase::Drive && now_.phase != Phase::Wait && now_.phase != Phase::Leaving)) return;
    Vec3 at = inside(car, {0, 1, 0});
    use::V to = use::V{at.x, at.y, at.z} - from, line = use::unit(way);
    float along = use::dot(to, line);
    if (along < 0 || along > range || use::length(to - line * along) > 1.8f) return;
    if (clockNow - struckAt < 1) return;
    struckAt = clockNow, hit = true, wire.ask("hit");
}

static void opening() {
    if (now_.phase != Phase::Down) return;
    run.phase = now_.phase = Phase::Open, run.clock = 0, now_.left = (1 << bags) - 1;
    logf("cashtruck: the back is open");
}

static void grab(int bag, const Frame& f) {
    int worth = bagWorth(bag, now_.luck);
    if (!robbery::pocket(worth)) return;
    Vec3 me = road::spotOf(f.player);
    robbery::noise(robbery::Noise::Cloth, {me.x, me.y, me.z}, 1), robbery::noise(robbery::Noise::Notes, {me.x, me.y, me.z}, 0.8f);
    gangs::News n;
    n.title = "Cash sack", n.line = "$" + std::to_string(worth) + " taken";
    gangs::notify(n);
}

static void tidyBack() {
    doors.remove();
    for (int i = 0; i < bags; i++) {
        sacks[i].remove();
        if (il::alive(models_[i].object)) il::callStatic(il::cls("UnityEngine", "Object"), "Destroy", {models_[i].object}, "Object");
        models_[i].set(nullptr);
    }
}

static Vec3 seat(int bag) { return {bag % 2 ? 0.3f : -0.3f, 0.62f, -1.75f + 0.42f * (float)(bag / 2)}; }

static void back(const Frame& f, float dt) {
    Object* car = vehicleOf(now_.truck);
    Vec3 me = road::spotOf(f.player);
    bool close = car && road::flat(road::spotOf(car), me) < 14 && road::speedOf(car) < 1;
    if (!close || (now_.phase != Phase::Down && now_.phase != Phase::Open)) return tidyBack(), void(opened = 0);
    Vec3 tail = inside(car, {0, 1.0f, -2.35f});
    if (now_.phase == Phase::Down) {
        if (!doors.root.object) doors.make("cash truck doors", tail, {1.5f, 1.2f, 0.9f}, 2.6f), doors.say("Open the back with the guard's keys");
        if (doors.used(f)) {
            robbery::noise(robbery::Noise::Turn, {tail.x, tail.y, tail.z}, 1);
            if (f.host) opening();
            else wire.ask("open");
        }
        return;
    }
    doors.remove();
    opened = std::min(1.f, opened + dt * 1.6f);
    cardoor::Stash show;
    show.open = opened, show.boot = true;
    cardoor::stash(car, show);
    Object *mesh = models::mesh("jobs/cash_bag.mesh"), *cloth = places::paint("fine-fabric-c9b48a"), *rope = places::paint("paint-7a6242"), *ink = places::paint("paint-1f3a26");
    for (int i = 0; i < bags; i++) {
        bool here = there(now_, i);
        if (!here) {
            sacks[i].remove();
            if (il::alive(models_[i].object)) il::callStatic(il::cls("UnityEngine", "Object"), "Destroy", {models_[i].object}, "Object");
            models_[i].set(nullptr);
            continue;
        }
        Vec3 spot = seat(i);
        if (!models_[i].object && mesh && cloth && rope && ink) {
            models_[i].set(models::attach(places::transformOf(car), "leet cash sack", mesh, {cloth, rope, ink}, 0));
            if (models_[i].object) {
                float half = 1.57f + (float)i * 0.35f;
                Quat turn{0, std::sin(half), 0, std::cos(half)};
                il::call(places::transformOf(models_[i].object), "set_localPosition", {&spot}), il::call(places::transformOf(models_[i].object), "set_localRotation", {&turn});
            }
        }
        if (opened < 0.9f) continue;
        Vec3 at = inside(car, spot + Vec3{0, 0.18f, 0});
        if (!sacks[i].root.object) sacks[i].make(("cash sack " + std::to_string(i)).c_str(), at, {0.42f, 0.42f, 0.42f}, 3), sacks[i].say("Take the cash sack");
        if (sacks[i].used(f)) {
            if (f.host) { if (takeBag(now_, i)) grab(i, f); }
            else wire.ask("bag " + std::to_string(i));
        }
    }
}

static void friends(const Frame& f) {
    if (f.host) {
        for (auto& [who, line] : wire.asked()) {
            if (line == "hit") hit = true;
            else if (line == "open") opening();
            else if (line.rfind("bag ", 0) == 0) takeBag(now_, std::atoi(line.c_str() + 4), who);
        }
        if (!(sent == now_)) sent = now_, wire.publish(pack(now_));
        return;
    }
    std::string text;
    if (!wire.receive(text)) return;
    int before = now_.truck;
    now_ = read(text);
    uint64_t me = il::value(il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID"), uint64_t(0));
    if (now_.truck != before) had = 0;
    if (!std::exchange(known, true)) had = mine(now_, me, 0);
    int got = mine(now_, me, had);
    had |= got;
    for (int i = 0; i < bags; i++)
        if (got >> i & 1) grab(i, f);
}

static void tick(const Frame& f) {
    if (dirty.exchange(false)) save();
    if (!il::alive(f.player) || f.paused) return;
    clockNow += f.dt;
    back(f, f.dt);
    if ((dressWait += f.dt) > 0.5f) {
        dressWait = 0;
        for (Object* npc : npcs::wearing(npcs::Look::Cash))
            if (Object* car = il::call(npc, "get_CurrentVehicle"); il::alive(car)) beacon::wear(car, beacon::Kind::Cash);
    }
    if ((beat += f.dt) < 0.25f) return;
    float dt = std::exchange(beat, 0.f);
    friends(f);
    if (!f.host) return;
    if (truck.object || !men.empty()) return live(dt);
    Object* time = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    int day = time ? il::value(il::call(time, "get_ElapsedDays"), 0) : 0, clock = time ? il::value(il::call(time, "get_CurrentTime"), 0) : 0;
    static float again;
    if (!on || !npcs::ready() || !comes(day, clock, last) || (again -= dt) > 0) return;
    again = 20;
    if (send()) last = day;
}

static void leave() {
    tidyBack();
    truck.set(nullptr), men.clear(), now_ = {}, run = {}, last = -1, hit = false, had = 0, known = false, sent = {};
    wire.clear();
}

static void settings() {
    bool now = on;
    if (ui::gameTick("Cash truck", now)) on = now, dirty = true;
    ui::hintText("Every second day an armoured van drives between the bank, the casino, the dealership and the plaza. Shoot at it and the guards get out. The host decides.");
}
}

extern const Module cashTruckModule;
const Module cashTruckModule{.name = "Cash truck", .load = cashtruck::load, .save = cashtruck::save, .tick = cashtruck::tick, .leave = cashtruck::leave, .settings = cashtruck::settings};
