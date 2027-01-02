#include "bankjob_core.hpp"
#include "bankjob.hpp"
#include "club_door.hpp"
#include "crime.hpp"
#include "defence_arms.hpp"
#include "fights_vault.hpp"
#include "gangs.hpp"
#include "insides_core.hpp"
#include "locks_core.hpp"
#include "models.hpp"
#include "module.hpp"
#include "notes.hpp"
#include "npcs.hpp"
#include "places_build.hpp"
#include "police.hpp"
#include "raid_road.hpp"
#include "robbery.hpp"
#include "servers.hpp"
#include "style.hpp"
#include "wire.hpp"
#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>
#include <utility>

namespace bankjob {
static nights::Vault vault{L"leet-bank.ini", "bank"};
static auto& wire = *new Wire("bank");
static State now_, sent;
static bool inWorld, sent_, here;
static float beat, clockNow, share, notice;

struct Part { il::Held root, block; float turn = 0; };
static Part door, wheel, gate;
static bool built;
struct Loot { il::Held shown; nights::Prompt prompt; };
static auto& loot = *new std::vector<std::unique_ptr<Loot>>;
static unsigned lootLuck;
static nights::Prompt pad, dial;
static uint64_t had;
static bool known;
static Phase was;
static int takings;

struct Work { std::string verb; float left = 0, whole = 1; Vec3 at; };
static Work work;
static bool cracking, pressed;
static float aiming, lastTick, crackTime;
static locks::Play play;

struct Staff { npcs::Id id = 0; int job = 0; float asked = -99; bool scared = false; };
static auto& staff = *new std::vector<Staff>;
static size_t placed;
static npcs::Id planner, brick, gloves, wheels;
static il::Held car;
static int asked = -1, wheelState;
static float hireWait, staffWait, brickWait;

static std::mutex viewLock;
static std::string& line_ = *new std::string;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Vec3 vec(P p) { return {p.x, p.y, p.z}; }
static Vec3 at(P in) { return vec(world(in)); }
static robbery::Spot spot(Vec3 v) { return {v.x, v.y, v.z}; }
static uint64_t self() { return il::value(il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID"), uint64_t(0)); }
static bool roomThere() {
    for (auto& r : insides::rooms())
        if (r.place.id == "bank") return true;
    return false;
}
static void destroy(il::Held& h) {
    if (il::alive(h.object)) il::callStatic(unity("Object"), "Destroy", {h.object}, "Object");
    h.set(nullptr);
}
static Object* fresh(const char* name, Vec3 where) {
    Object* o = il::create(unity("GameObject"));
    bool ok = false;
    il::call(o, ".ctor", {il::str(name)}, "String", &ok);
    if (ok) il::call(places::transformOf(o), "set_position", {&where});
    return ok ? o : nullptr;
}
static std::vector<Object*> looks(std::initializer_list<const char*> names) {
    std::vector<Object*> out;
    for (auto n : names)
        if (Object* m = places::paint(n)) out.push_back(m);
    return out.size() == names.size() ? out : std::vector<Object*>{};
}

static void tear() {
    for (Part* p : {&wheel, &door, &gate}) destroy(p->root), destroy(p->block), p->turn = 0;
    for (auto& l : loot) destroy(l->shown), l->prompt.remove();
    loot.clear(), pad.remove(), dial.remove();
    built = false;
}
static void wall(Part& p, const char* name, P middle, Vec3 size) {
    Object* o = fresh(name, at(middle));
    Object* box = o ? il::call(o, "AddComponent", {il::typeOf(unity("BoxCollider"))}, "Type") : nullptr;
    if (il::alive(box)) il::call(box, "set_size", {&size});
    p.block.set(o);
}
static void build() {
    Object *d = models::mesh("bank/vault_door.mesh"), *w = models::mesh("bank/vault_wheel.mesh"), *g = models::mesh("bank/vault_gate.mesh");
    auto steel = looks({"in-paint", "fine-metal-c4c7ca", "fine-metal-9ea2a5", "fine-metal-5b6063"}), grip = looks({"in-paint", "fine-metal-c4c7ca"}), bars = looks({"in-paint", "fine-metal-33373a", "fine-metal-5b6063"});
    if (!d || !w || !g || steel.empty() || grip.empty() || bars.empty()) return;
    door.root.set(fresh("leet vault door", at({-1.2f, 0, 5})));
    gate.root.set(fresh("leet vault gate", at({0.45f, 0, 2.25f})));
    Object* hub = fresh("leet vault wheel", {});
    if (!door.root.object || !gate.root.object || !hub) return tear();
    bool keep = false;
    Vec3 in{-0.10f, 1.14f, -1.15f};
    wheel.root.set(hub);
    il::call(places::transformOf(hub), "SetParent", {places::transformOf(door.root.object), &keep}, "Transform,Boolean"), il::call(places::transformOf(hub), "set_localPosition", {&in});
    models::attach(places::transformOf(door.root.object), "door", d, steel, 0), models::attach(places::transformOf(hub), "wheel", w, grip, 0), models::attach(places::transformOf(gate.root.object), "gate", g, bars, 0);
    wall(door, "leet vault block", {-1.5f, 1.14f, 3.85f}, {0.4f, 2, 1.44f}), wall(gate, "leet gate block", {1, 1.08f, 2.25f}, {1.1f, 2.16f, 0.1f});
    built = true;
    logf("bankjob: vault door, wheel and gate are in place");
}
static void swing(Part& p, float goal, float speed, float dt) {
    if (!il::alive(p.root.object)) return;
    if (p.turn != goal) {
        p.turn = p.turn < goal ? std::min(goal, p.turn + speed * dt) : std::max(goal, p.turn - speed * dt);
        float half = p.turn * 0.0087266f;
        Quat q{0, std::sin(half), 0, std::cos(half)};
        il::call(places::transformOf(p.root.object), "set_localRotation", {&q});
    }
    bool shut = goal == 0;
    if (il::alive(p.block.object)) il::call(p.block.object, "SetActive", {&shut});
}

static bool there(int i) { return i < piles ? now_.piles >> i & 1 : now_.boxes >> (i - piles) & 1; }
static bool reachable(int i) { return i < 2 ? now_.gate : now_.vault; }
static bool running() { return now_.phase == Phase::Live || now_.phase == Phase::Hot; }

static void ask(const Frame& f, const std::string& line);

static void showLoot(const Frame& f, int day) {
    bool full = now_.phase == Phase::Idle && rested(now_, day);
    if (lootLuck != now_.luck) {
        for (auto& l : loot) destroy(l->shown), l->prompt.remove();
        loot.clear(), lootLuck = now_.luck;
    }
    while (loot.size() < (size_t)(piles + boxes)) loot.push_back(std::make_unique<Loot>());
    int made = 0;
    for (int i = 0; i < piles + boxes; i++) {
        Loot& l = *loot[(size_t)i];
        bool lies = there(i) || (full && i < piles);
        if (!lies) {
            if (l.shown.object || l.prompt.root.object) destroy(l.shown), l.prompt.remove();
            continue;
        }
        P in = i < piles ? pileAt(i) : boxAt(now_, i - piles);
        if (i < piles && !l.shown.object && made++ < 1)
            if (Object* o = fresh("leet bank cash", at(in))) {
                l.shown.set(o);
                bool shelf = i >= 5;
                for (int k = 0; k < (shelf ? 4 : 6); k++) notes::stack(places::transformOf(o), {shelf ? -0.3f + 0.2f * (float)k : k % 2 ? 0.11f : -0.11f, 0.005f, shelf ? 0 : -0.22f + 0.22f * (float)(k / 2)}, (float)((k * 7 + i * 3) % 5 - 2) * 3.4f, 1000);
            }
        bool can = running() && reachable(i) && !cracking;
        if (!can) { if (l.prompt.root.object) l.prompt.remove(); continue; }
        if (!l.prompt.root.object) {
            Vec3 where = at({in.x, in.y + (i < piles ? 0.07f : 0), in.z}), size = i < 5 ? Vec3{0.5f, 0.2f, 0.8f} : i < piles ? Vec3{0.85f, 0.25f, 0.36f} : (i - piles) % 2 == 0 ? Vec3{0.12f, 0.3f, 0.3f} : Vec3{0.3f, 0.3f, 0.12f};
            l.prompt.make(("bank loot " + std::to_string(i)).c_str(), where, size, 2.4f);
            l.prompt.say(i < piles ? "Take the cash" : "Force the deposit box");
        }
        if (l.prompt.used(f) && work.verb.empty()) {
            if (i < piles) ask(f, "pile " + std::to_string(i));
            else work = {"box " + std::to_string(i - piles), 3.2f, 3.2f, road::spotOf(f.player)}, robbery::noise(robbery::Noise::Scratch, spot(at(in)), 1);
        }
    }
}

static Seen seen_(int day, int time) { return {day, time >= 900 && time < 1700, road::watcher(vec(base)) < 45}; }
static int dayNow, timeNow;

static void ask(const Frame& f, const std::string& line) {
    if (f.host) act(now_, self() ? self() : 1, line, seen_(dayNow, timeNow));
    else wire.ask(line);
}

static void collect() {
    uint64_t me = self() ? self() : 1, got = running() ? mine(now_, me, had) : 0;
    if (!got) return;
    int sum = 0;
    for (int i = 0; i < piles + boxes; i++) {
        if (!(got >> i & 1)) continue;
        int w = worth(now_, i);
        if (!robbery::pocket(w)) continue;
        had |= uint64_t(1) << i, sum += w;
    }
    if (!sum) return;
    takings += sum;
    robbery::Spot near_ = spot(at({0, 1, 4}));
    robbery::noise(robbery::Noise::Notes, near_, 1), robbery::noise(robbery::Noise::Cloth, near_, 0.8f);
    gangs::News n;
    n.title = "$" + std::to_string(sum) + " taken", n.line = "$" + std::to_string(takings) + " from the bank so far";
    gangs::notify(n);
}

static void letGo(const Frame& f) {
    if (!std::exchange(cracking, false) || !il::alive(f.camera)) return;
    bool can = true;
    il::call(f.camera, "SetCanLook", {&can});
}
static void startCrack(const Frame& f) {
    bool can = false;
    cracking = true, pressed = true, crackTime = 0, lastTick = 0;
    if (play.game != locks::Game::Dial || play.broken() || play.open()) play = {locks::Game::Dial, false, (unsigned)rand()};
    il::call(f.camera, "SetCanLook", {&can});
}
static void crack(const Frame& f) {
    if (!cracking) return;
    crackTime += f.dt;
    Vec3 me = road::spotOf(f.player);
    bool away = road::flat(me, at({-1, 0, 3.85f})) > 2.6f, out = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) || (crackTime > 0.6f && (GetAsyncKeyState('E') & 0x8000));
    if (away || out || f.paused || !f.focused || now_.vault || !running()) return letGo(f);
    Vec2 mouse = il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_MouseDelta"), Vec2{});
    bool down = GetAsyncKeyState(VK_LBUTTON) & 0x8000, press = down && !pressed;
    pressed = down;
    int set = play.set, misses = play.misses;
    float before = play.at;
    play.dial(f.dt, std::clamp(mouse.x * 0.09f, -1.f, 1.f), press && crackTime > 0.3f);
    wheel.turn = play.at * 3.6f;
    float half = wheel.turn * 0.0087266f;
    Quat q{std::sin(half), 0, 0, std::cos(half)};
    if (il::alive(wheel.root.object)) il::call(places::transformOf(wheel.root.object), "set_localRotation", {&q});
    robbery::Spot ear = spot(at({-1.2f, 1.4f, 3.85f}));
    if ((int)before != (int)play.at && std::fabs(play.turn) > 0.5f) robbery::noise(robbery::Noise::Turn, ear, 0.12f + 0.88f * play.heat() * play.heat());
    if (play.set > set) robbery::noise(robbery::Noise::Thud, ear, 0.8f);
    if (play.misses > misses) robbery::noise(robbery::Noise::Rattle, ear, 0.8f);
    if (play.broken()) ask(f, "slip"), play = {locks::Game::Dial, false, (unsigned)rand()};
    if (play.open()) ask(f, "vault"), letGo(f);
}

static void labour(const Frame& f) {
    if (work.verb.empty()) return;
    Vec3 me = road::spotOf(f.player);
    if (road::flat(me, work.at) > 1.1f || f.paused) return void(work = {});
    float before = work.left;
    work.left -= f.dt;
    if ((int)(before * 2.5f) != (int)(work.left * 2.5f)) robbery::noise(work.verb == "gate" ? robbery::Noise::Turn : robbery::Noise::Scratch, {me.x, me.y + 1.2f, me.z}, 0.6f);
    if (work.left > 0) return;
    robbery::noise(robbery::Noise::Thud, {me.x, me.y + 1.2f, me.z}, 0.7f);
    ask(f, std::exchange(work, {}).verb);
}

static void points(const Frame& f, int day) {
    bool can = rested(now_, day) || running();
    if (can && !now_.gate) {
        if (!pad.root.object) pad.make("bank keypad", at({1.9f, 1.27f, 2.18f}), {0.3f, 0.35f, 0.25f}, 2.4f), pad.say("Bypass the keypad");
        if (pad.used(f) && work.verb.empty()) {
            float time = now_.crew & Hacker ? 5.f : 10.f;
            work = {"gate", time, time, road::spotOf(f.player)};
        }
    } else if (pad.root.object) pad.remove();
    if (running() && now_.gate && !now_.vault && now_.crack < 0 && !cracking) {
        bool help = now_.crew & Cracker;
        if (!dial.root.object) dial.make("bank vault dial", at({-1.2f, 1.3f, 3.85f}), {0.35f, 1.1f, 1.1f}, 2.6f);
        dial.say(help ? "Let Gloves open the vault" : "Turn the vault wheel");
        if (dial.used(f)) { if (help) ask(f, "crack"); else startCrack(f); }
    } else if (dial.root.object) dial.remove();
}

static void holdUp(const Frame& f, float dt) {
    Vec3 me = road::spotOf(f.player);
    bool armed = il::alive(f.gun) && f.focused && !f.paused && !f.covered && (GetAsyncKeyState(VK_RBUTTON) & 0x8000) && indoors(room({me.x, me.y, me.z}));
    aiming = armed ? aiming + dt : 0;
    if (aiming < 0.7f || running() || !rested(now_, dayNow) || staff.empty()) return;
    aiming = -5, ask(f, "start");
}

struct Job { const char* name; P in; float yaw; npcs::Look look; int kind; };
static const Job jobs[] = {{"Bank Guard", {1.35f, 0, -3.6f}, 180, npcs::Look::Guard2, 0}, {"Bank Guard", {1.9f, 0, 3.9f}, -90, npcs::Look::Guard2, 0}, {"Bank Guard", {-3.7f, 0, -1.2f}, 90, npcs::Look::Guard2, 1}, {"Bank Guard", {3.6f, 2.95f, 1.1f}, 180, npcs::Look::Guard3, 1}, {"Bank Clerk", {-4.17f, 0, 1.1f}, 180, npcs::Look::Office, 2}, {"Bank Clerk", {-2.11f, 0, 1.1f}, 180, npcs::Look::Office, 2}, {"Bank Clerk", {-0.05f, 0, 1.1f}, 180, npcs::Look::Office, 2}, {"Bank Manager", {-3.3f, 2.95f, 4.68f}, 180, npcs::Look::Office, 2}, {"", {-0.8f, 0, -1.2f}, 0, npcs::Look::Casual, 3}, {"", {-2.6f, 0, -2.4f}, 20, npcs::Look::Casual, 3}};

static void drop(npcs::Id& id) {
    if (id) npcs::leave(id);
    id = 0;
}
static void clearStaff() {
    for (auto& s : staff) npcs::remove(s.id);
    staff.clear(), placed = 0;
}
static Object* awake(npcs::Id id) {
    Object* body = npcs::object(id);
    return body && il::value(il::call(body, "get_IsConscious"), false) ? body : nullptr;
}
static Object* robber(Vec3 from, float reach) {
    Object *all = nullptr, *best = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &all);
    for (Object* p : il::list(all))
        if (float d = il::alive(p) ? road::flat(road::spotOf(p), from) : 1e9f; d < reach) reach = d, best = p;
    return best;
}

static void fillStaff(bool open, float dt) {
    if (running() || now_.phase == Phase::Spent || placed >= std::size(jobs) || (staffWait -= dt) > 0) return;
    staffWait = 0.5f;
    const Job& j = jobs[placed++];
    if (!open && j.kind) return void(staffWait = 0);
    npcs::Spec s;
    s.name = j.name, s.look = j.look, s.place = at(j.in), s.yaw = j.yaw, s.health = j.kind < 2 ? 130.f : 0, s.seed = (unsigned)(placed * 911 + (j.kind == 3 ? dayNow * 37 : 0));
    if (npcs::Id id = npcs::spawn(s)) staff.push_back({id, j.kind});
}
static void react(float dt) {
    for (auto& s : staff) {
        Object* body = awake(s.id);
        if (!body) continue;
        if (s.job < 2) {
            if (!std::exchange(s.scared, true)) defence::arms::ready(body, s.job + 2), npcs::say(s.id, "Drop it! Hands where I can see them!", 4);
            if (clockNow - s.asked < 2.5f) continue;
            s.asked = clockNow, defence::arms::hold(body, s.job + 2);
            if (Object* who = robber(npcs::placeOf(s.id), 30); who && crime::sees(body, road::spotOf(who))) npcs::fight(s.id, who);
        } else if (!std::exchange(s.scared, true)) {
            bool low = true;
            if (s.job == 2) npcs::wait(s.id), il::call(body, "SetCrouched_Networked", {&low}), npcs::say(s.id, rand() % 2 ? "Please, just take it!" : "I am not moving, I am not moving!", 4);
            else npcs::flee(s.id);
        }
    }
    if (brick && (brickWait -= dt) <= 0) {
        brickWait = 2.5f;
        if (Object* body = awake(brick)) {
            Object* foe = nullptr;
            for (auto& s : staff)
                if (s.job < 2 && !foe) foe = awake(s.id);
            defence::arms::ready(body, 3), defence::arms::hold(body, 3);
            if (foe) npcs::fight(brick, foe);
            else npcs::walk(brick, at({0.6f, 0, -2.6f}), true);
        }
    }
}

static npcs::Id bring(const char* name, npcs::Look look, Vec3 where, float yaw) {
    npcs::Spec s;
    Vec3 found;
    s.name = name, s.look = look, s.place = road::ground(where, 3, found) ? found : where, s.yaw = yaw, s.health = 180, s.seed = (unsigned)(name[0] * 977 + 3);
    return npcs::spawn(s);
}
static void crewIn() {
    if (now_.crew & Muscle) brick = bring("Brick", npcs::Look::Masked1, at({0.6f, 0, -4}), 0);
    if (now_.crew & Cracker) gloves = bring("Gloves", npcs::Look::Masked2, at({-0.8f, 0, -4}), 0);
    road::Spot kerb;
    if ((now_.crew & Driver) && road::kerb(at({0, 0, -9}), {}, kerb))
        if (Object* made = road::make("hounddog", kerb)) {
            car.set(made), wheelState = 0;
            wheels = bring("Wheels", npcs::Look::Masked3, kerb.at + Vec3{2, 0, 0}, 0);
        }
}
static void crewLive() {
    if (gloves && now_.crack >= 0) npcs::walk(gloves, at({-0.55f, 0, 3.85f}), true);
    if (!wheels || !il::alive(car.object)) return;
    Object* body = npcs::object(wheels);
    if (!body) return;
    if (wheelState == 0) {
        if (il::value(il::call(body, "get_IsInVehicle"), false)) wheelState = 1, road::lights(car.object);
        else npcs::wait(wheels), il::call(body, "EnterVehicle", {nullptr, car.object});
    } else if (wheelState == 1 && il::value(il::call(car.object, "get_CurrentPlayerOccupancy"), 0) > 0) {
        road::Spot to;
        if (road::away(road::spotOf(car.object), to)) road::drive(car.object, to.at, true, true), wheelState = 2, npcs::say(wheels, "Hold on!", 3), logf("bankjob: the driver pulls away");
    }
}
static void crewOut() {
    drop(brick), drop(gloves);
    if (wheels) { if (wheelState) npcs::remove(wheels); else npcs::leave(wheels); }
    wheels = 0;
    if (il::alive(car.object)) road::abandon(car.object);
    car.set(nullptr), wheelState = 0;
}

static void plan() {
    std::vector<npcs::Choice> all;
    for (int i = 0; i < 4; i++)
        if (!(now_.crew & hands[i].who)) all.push_back({std::string(hands[i].name) + " $" + std::to_string(hands[i].price), [i] { asked = i; }});
    std::string say = all.empty() ? "That is the whole crew. They come when you start." : "The bank keeps its money behind a barred gate and a wheel lock. Everybody you take along gets a tenth.";
    npcs::talk(planner, say, all);
}
static void planning(float away, bool can, float dt) {
    bool now = can && !running() && timeNow >= 1000 && timeNow < 2200 && away < 90;
    if (!now) {
        if (planner && (running() || away > 120 || !can)) drop(planner);
        return;
    }
    if (!planner && npcs::ready() && (hireWait -= dt) <= 0) {
        hireWait = 3, planner = bring("Vera", npcs::Look::Street, at({8.5f, 0, 11}), 200);
        if (planner) plan();
    }
    if (int i = std::exchange(asked, -1); i >= 0 && planner) {
        if (game::status().cash < (float)hands[i].price) npcs::say(planner, "Not without the money up front.", 4);
        else if (hire(now_, i, dayNow)) game::addCash(-(float)hands[i].price), npcs::say(planner, std::string(hands[i].name) + " " + hands[i].job + ".", 5);
        plan();
    }
}

static void hosting(const Frame& f, float away, float dt) {
    Seen e = seen_(dayNow, timeNow);
    Phase before = now_.phase;
    for (auto& [who, line] : wire.asked()) act(now_, who, line, e);
    switch (step(now_, e, dt)) {
        case Happened::Called: crime::reportAll({crime::Kind::Heist, at({0, 0, 0}), 4, 0, true, 0}, 45), logf("bankjob: the alarm went off"); break;
        case Happened::VaultOpen: robbery::noise(robbery::Noise::Thud, spot(at({-1.2f, 1, 4})), 1); break;
        case Happened::Over: crewOut(), clearStaff(), logf("bankjob: over"); break;
        default: break;
    }
    (void)f;
    float anyone = road::watcher(vec(base));
    if (anyone < 60 && npcs::ready()) fillStaff(e.open, dt);
    static bool wasOpen;
    if (!running() && (anyone > 100 || std::exchange(wasOpen, e.open) != e.open)) clearStaff();
    planning(away, rested(now_, dayNow), dt);
    if (running() && before != Phase::Live && before != Phase::Hot) crewIn(), logf("bankjob: it starts, crew %u, %s", now_.crew, e.open ? "by day" : "at night");
    if (running()) react(dt), crewLive();
}

static void picture() {
    std::string text;
    if (cracking) text = play.set == 0 && play.misses == 0 ? "Turn with the mouse, click where the ticking is loudest" : std::to_string(play.set) + " of " + std::to_string(play.steps()) + " numbers found";
    else if (!work.verb.empty()) text = std::string(work.verb == "gate" ? "Keypad " : "Deposit box ") + std::to_string((int)(100 * (1 - std::max(0.f, work.left) / work.whole))) + "%";
    else if (here && now_.crack >= 0) text = "Gloves needs " + std::to_string((int)std::ceil(now_.crack)) + " more seconds";
    else if (here && now_.phase == Phase::Live) text = "Alarm in " + std::to_string((int)std::ceil(now_.alarm)) + " seconds";
    else if (here && now_.phase == Phase::Hot && notice > 0) text = "The police are on their way";
    std::lock_guard g(viewLock);
    line_ = text;
}

static void tick(const Frame& f) {
    if (!inWorld || !il::alive(f.player)) return;
    crack(f), labour(f);
    if (f.paused) return;
    Vec3 me = road::spotOf(f.player);
    float away = road::flat(me, vec(base));
    bool close = away < 55 && std::fabs(me.y - base.y) < 25 && roomThere();
    if (close && !built) {
        static float again;
        if ((again -= f.dt) <= 0) again = 2, build();
    } else if (!close && built && away > 65) letGo(f), tear();
    if (built) {
        float open = now_.vault ? -88.f : 0, ajar = now_.gate ? 90.f : 0;
        swing(door, open, 32, f.dt), swing(gate, ajar, 110, f.dt);
        if (away < 14) points(f, dayNow), showLoot(f, dayNow);
        else if (!loot.empty() && away > 30) { for (auto& l : loot) destroy(l->shown), l->prompt.remove(); loot.clear(); }
    }
    here = away < 30;
    if ((beat += f.dt) < 0.1f) return;
    float dt = std::exchange(beat, 0.f);
    clockNow += dt;
    Object* clock = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    dayNow = clock ? il::value(il::call(clock, "get_ElapsedDays"), 0) : 0, timeNow = clock ? il::value(il::call(clock, "get_CurrentTime"), 0) : 0;
    if (!roomThere()) return;
    if (close) holdUp(f, dt);
    if (f.host) hosting(f, away, dt);
    else if (std::string text; wire.receive(text)) { State told; if (read(text, told)) now_ = told; else now_ = {}; }
    if (!known && (f.host || now_.day > -999)) known = true, was = now_.phase, had = mine(now_, self() ? self() : 1, 0);
    if (known && std::exchange(was, now_.phase) != now_.phase) {
        notice = 12;
        if (now_.phase == Phase::Live) had = 0, takings = 0;
        if (now_.phase != Phase::Live && now_.phase != Phase::Hot) letGo(f), work = {};
    }
    notice -= dt;
    collect(), picture();
    if (f.host && (share += dt) > 0.5f) {
        share = 0;
        if (!sent_ || !(sent == now_)) sent = now_, sent_ = true, wire.publish(pack(now_));
    }
}

static void draw() {
    std::string text;
    {
        std::lock_guard g(viewLock);
        text = line_;
    }
    if (text.empty()) return;
    ui::G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    ui::tip("bank", text, 1, 70);
}

static void enter(const Frame& f) {
    inWorld = true;
    if (!f.host) now_ = {};
    if (running()) now_.phase = Phase::Spent, now_.crew = 0;
}
static void leave() {
    inWorld = false, cracking = false, built = false;
    for (Part* p : {&wheel, &door, &gate}) p->root.set(nullptr), p->block.set(nullptr), p->turn = 0;
    for (auto& l : loot) l->shown.set(nullptr), l->prompt.remove();
    loot.clear(), pad.remove(), dial.remove(), staff.clear(), car.set(nullptr), wire.clear(), vault.close();
    placed = 0, planner = brick = gloves = wheels = 0, asked = -1, now_ = {}, sent_ = known = false, was = Phase::Idle, work = {}, had = 0, takings = 0;
    std::lock_guard g(viewLock);
    line_.clear();
}

void worldOpened(const std::string& key, unsigned long long worldTime) {
    now_ = {};
    vault.open(key, worldTime, [](const std::string& text) { return read(text, now_); });
    if (running()) now_.phase = Phase::Spent, now_.crew = 0;
}
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime) { vault.before(key, stamp, worldTime, pack(now_)); }
void afterSave(const std::string& key, unsigned long long worldTime) { vault.after(key, worldTime); }

static void settings() {
    ui::hintText("The savings bank downtown can be robbed once a week. Aim at somebody inside by day, or break in at night and go for the keypad.");
    ui::hintText("Vera waits on the plaza behind the bank from ten to ten and finds you a crew.");
}
}

extern const Module bankjobModule;
const Module bankjobModule{.name = "Bank job", .enter = bankjob::enter, .tick = bankjob::tick, .leave = bankjob::leave, .draw = bankjob::draw, .settings = bankjob::settings};
