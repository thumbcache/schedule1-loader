#include "races_core.hpp"
#include "exhaust.hpp"
#include "gangs.hpp"
#include "garage.hpp"
#include "models.hpp"
#include "module.hpp"
#include "npcs.hpp"
#include "places_build.hpp"
#include "raid_road.hpp"
#include "servers.hpp"
#include "style.hpp"
#include "wire.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <utility>

namespace races {
struct Rival { il::Held car; npcs::Id man = 0; int aim = -1; float again = 0; bool seated = false; };
struct Flare { il::Held root, light; };
struct View { bool show = false; int place = 0, of = 0, lap = 0, laps = 0, count = 0; float time = 0; std::string note; };
static std::atomic<bool> on{true}, dirty{false};
static auto& wire = *new Wire("races");
static auto& now_ = *new Shared;
static Rival field[rivals];
static Flare flares[4];
static il::Held goal;
static npcs::Id boss;
static int stake, asked, told = -1, lit = -1, built;
static float beat, clock_, count, flicker, over, share, tell;
static bool paid, raced;
static Racer me;
static std::mutex viewLock;
static View& view = *new View;
struct Friend { uint64_t who; Racer racer; };
static auto& friends = *new std::vector<Friend>;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-races.ini"; }
static void load() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);)
        if (line.rfind("on=", 0) == 0) on = line != "on=0";
}
static void save() { std::ofstream(file()) << "on=" << on << '\n'; }

static const Course& course() { return courses()[(size_t)now_.course]; }
static Object* mine(const Frame& f) {
    Object* car = f.move ? il::get<Object*>(f.move, "<CurrentVehicle>k__BackingField", nullptr) : nullptr;
    return il::alive(car) && il::get<bool>(car, "<LocalPlayerIsDriver>k__BackingField", false) ? car : nullptr;
}

static Object* compass() { return il::singleton(il::cls("ScheduleOne.UI.Compass", "CompassManager")); }
static void noGoal() {
    if (!goal.object) return;
    Object* c = compass();
    bool also = true;
    if (il::alive(goal.object)) {
        if (c) il::call(c, "RemoveElement", {places::transformOf(goal.object), &also}, "Transform,Boolean");
        il::callStatic(unity("Object"), "Destroy", {goal.object}, "Object");
    }
    goal.set(nullptr);
}
static void pointAt(const Gate& g) {
    Vec3 at{g.x, g.y + 1, g.z};
    if (!il::alive(goal.object)) {
        goal.set(nullptr);
        Object *quests = nullptr, *icon = nullptr, *c = compass();
        il::getStatic(il::cls("ScheduleOne.Quests", "Quest"), "Quests", &quests);
        for (Object* q : il::list(quests))
            if (Object* one = il::alive(q) ? il::get<Object*>(q, "IconPrefab", nullptr) : nullptr; il::alive(one)) { icon = one; break; }
        if (!c || !icon) return;
        Object* o = il::create(unity("GameObject"));
        bool ok = false, seen = true;
        il::call(o, ".ctor", {il::str("leet race gate")}, "String", &ok);
        if (!ok) return;
        goal.set(o);
        il::call(places::transformOf(o), "set_position", {&at});
        il::call(c, "AddElement", {places::transformOf(o), icon, &seen}, nullptr, &ok);
        logf("races: gate on the compass %s", ok ? "ok" : "not possible");
    }
    il::call(places::transformOf(goal.object), "set_position", {&at});
}

static void snuff() {
    for (auto& f : flares) {
        if (il::alive(f.root.object)) il::callStatic(unity("Object"), "Destroy", {f.root.object}, "Object");
        f.root.set(nullptr), f.light.set(nullptr);
    }
    lit = -1;
}
static Vec3 beside(const Gate& g, float side, float along) {
    float a = g.yaw * 0.0174533f;
    Vec3 at{g.x + std::cos(a) * side + std::sin(a) * along, g.y, g.z - std::sin(a) * side + std::cos(a) * along}, found;
    return road::ground(at, 2, found) ? found : at;
}
static void burn(int which) {
    if (lit == which) return;
    snuff();
    lit = which;
    const Gate& g = course().gates[(size_t)which];
    Object *mesh = models::mesh("street/road_flare.mesh"), *red = places::paint("paint-b01a14"), *dark = places::paint("bag_black"), *steel = places::paint("farm_steel"), *hot = places::paint("neon-ff5a3c");
    if (!mesh || !red || !dark || !steel || !hot) return void(lit = -1);
    for (int i = 0; i < 4; i++) {
        Object* o = il::create(unity("GameObject"));
        bool ok = false;
        il::call(o, ".ctor", {il::str("leet road flare")}, "String", &ok);
        if (!ok) continue;
        flares[i].root.set(o);
        Vec3 at = beside(g, i % 2 ? 2.6f : -5.6f, i < 2 ? 0.f : 3.f);
        float half = (g.yaw + 40 * (float)i) * 0.0087266f, power = 2.2f, range = 11, color[4] = {1, 0.24f, 0.14f, 1};
        Quat turn{0, std::sin(half), 0, std::cos(half)};
        Object* t = places::transformOf(o);
        il::call(t, "SetPositionAndRotation", {&at, &turn});
        models::attach(t, "flare", mesh, {red, dark, steel, hot}, 0);
        if (i > 1) continue;
        Object* lamp = il::create(unity("GameObject"));
        il::call(lamp, ".ctor", {il::str("glow")}, "String", &ok);
        bool keep = false;
        Vec3 up{0.24f, 0.4f, 0};
        il::call(places::transformOf(lamp), "SetParent", {t, &keep}, "Transform,Boolean"), il::call(places::transformOf(lamp), "set_localPosition", {&up});
        Object* light = il::call(lamp, "AddComponent", {il::typeOf(unity("Light"))}, "Type");
        if (!il::alive(light)) continue;
        il::call(light, "set_color", {color}), il::call(light, "set_range", {&range}), il::call(light, "set_intensity", {&power});
        flares[i].light.set(light);
    }
}
static void flame(float dt) {
    if ((flicker += dt) < 0.06f) return;
    flicker = 0;
    for (auto& f : flares) {
        if (!il::alive(f.root.object)) continue;
        Vec3 tip{0.24f, 0.14f, 0}, at = il::value(il::call(places::transformOf(f.root.object), "TransformPoint", {&tip}, "Vector3"), Vec3{});
        if (rand() % 2) exhaust::dust(at.x, at.y, at.z, 0.2f, 1, 0.1f, 0.16f);
        float power = 1.7f + (float)(rand() % 100) / 90;
        if (il::alive(f.light.object)) il::call(f.light.object, "set_intensity", {&power});
    }
}

static void clearRival(Rival& r) {
    if (r.man) { if (r.seated) npcs::remove(r.man); else npcs::leave(r.man); }
    if (il::alive(r.car.object)) road::abandon(r.car.object);
    r.car.set(nullptr), r = {};
}
static void sendHome() {
    for (auto& r : field) clearRival(r);
    if (boss) npcs::leave(boss);
    boss = 0, built = 0, stake = 0, now_ = {};
}

static bool raise(int i) {
    static constexpr const char* cars[] = {"hounddog", "bruiser", "cheetah"};
    static constexpr int colours[] = {0, 6, 5};
    const Gate& line = course().gates[0];
    Side s = grid(line, i + 1);
    road::Spot at{beside({s.x, line.y, s.z, line.yaw, false}, 0, 0), line.yaw * 0.0174533f};
    for (Object* v : garage::vehicles())
        if (road::flat(road::spotOf(v), at.at) < 4.5f) return false;
    Object* car = road::make(cars[i], at);
    if (!car) car = road::make("shitbox", at);
    if (!car) return false;
    field[i].car.set(car);
    int colour = colours[i];
    il::call(car, "SendOwnedColor", {&colour});
    npcs::Spec spec;
    spec.name = i == 0 ? "Mikey" : i == 1 ? "Tasha" : "Kingpin", spec.look = npcs::Look::Street, spec.place = beside({s.x, line.y, s.z, line.yaw, false}, 3, 0), spec.yaw = line.yaw, spec.seed = 9100u + (unsigned)i * 37;
    field[i].man = npcs::spawn(spec);
    return true;
}

static void offer() {
    std::vector<npcs::Choice> all;
    for (int money : {500, 5000, 50000}) all.push_back({"Race for $" + std::to_string(money), [money] { asked = money; }});
    npcs::talk(boss, std::string("Tonight it is the ") + course().name + ", " + std::to_string(course().laps) + " laps, flares mark the way. First takes three times the stake.", all);
}

static void gather(float dt) {
    static float wait;
    if (built > rivals || (wait -= dt) > 0) return;
    wait = 0.6f;
    if (built == rivals) {
        npcs::Spec s;
        s.name = "Dex", s.look = npcs::Look::Street, s.sex = npcs::Sex::Male, s.place = beside(course().gates[0], 7, -2), s.yaw = course().gates[0].yaw - 90, s.seed = 5512;
        if ((boss = npcs::spawn(s))) offer();
    } else if (!raise(built)) return void(wait = 3);
    built++;
}

static bool seat() {
    bool all = true;
    for (auto& r : field) {
        Object* body = npcs::object(r.man);
        if (r.seated || !body || !il::alive(r.car.object)) { all &= r.seated || !npcs::exists(r.man); continue; }
        if (il::value(il::call(body, "get_IsInVehicle"), false)) { r.seated = true, road::lights(r.car.object); continue; }
        npcs::wait(r.man), il::call(body, "EnterVehicle", {nullptr, r.car.object}), all = false;
    }
    return all;
}

static void steer(Rival& r, Racer& state, int i, float leader, float dt) {
    Object* car = il::alive(r.car.object) ? r.car.object : nullptr;
    if (!car || !r.seated) return void(state.out = true);
    Vec3 at = road::spotOf(car);
    if (advance(state, course(), at.x, at.z, road::speedOf(car), dt) && state.home) logf("races: rival %d home after %.0f s", i, state.time);
    if (state.still > 25) state.out = true, logf("races: rival %d is stuck and out", i);
    if (state.home || state.out) return road::halt(car);
    int aim = target(course(), state.passed);
    if (aim != r.aim || (r.again += dt) > 4) {
        const Gate& g = course().gates[(size_t)aim % course().gates.size()];
        road::drive(car, {g.x, g.y, g.z}, true, aim != r.aim);
        r.aim = aim, r.again = 0;
    }
    float ahead = (done(state, course()) - leader) * 0.6f;
    Object *agent = il::get<Object*>(car, "Agent", nullptr), *flags = il::alive(agent) ? il::get<Object*>(agent, "Flags", nullptr) : nullptr;
    if (flags) il::write(flags, "OverriddenSpeed", paceOf(i, ahead));
}

static void finish() {
    int place = placeOf(now_.field, rivals, course()), prize = me.home ? winnings(stake, place) : 0;
    if (prize) game::addCash((float)prize);
    if (me.home) game::addXp(place == 1 ? 60 : 20);
    gangs::News n;
    n.title = me.home ? ordinal(place) + " place" : "Out of the race", n.line = prize ? "You take home $" + std::to_string(prize) : "Your stake is gone";
    gangs::notify(n);
    if (boss) npcs::say(boss, place == 1 && me.home ? "Now that is how you drive!" : "Better luck next time.", 5);
    logf("races: place %d, prize %d", place, prize);
}

static void hosting(const Frame& f, int day, int time, float dt) {
    for (auto& [who, line] : wire.asked()) {
        Racer r;
        int home = 0;
        if (sscanf(line.c_str(), "%d %f %f %d", &r.passed, &r.left, &r.time, &home) != 4 || now_.phase != Phase::Race) continue;
        r.passed = std::clamp(r.passed, 0, whole(course())), r.home = home == 1 && r.passed == whole(course());
        auto it = std::find_if(friends.begin(), friends.end(), [&, w = who](auto& one) { return one.who == w; });
        if (it == friends.end()) friends.push_back({who, r});
        else it->racer = r;
    }
    bool now = on && open(day, time);
    if (now_.phase == Phase::Off) {
        if (!now) return;
        now_ = {}, now_.course = courseOf(day), now_.phase = Phase::Meet;
    }
    const Gate& line = course().gates[0];
    Vec3 start{line.x, line.y, line.z};
    float anyone = road::watcher(start);
    Object* car = mine(f);
    Vec3 at = road::spotOf(car ? car : f.player);
    switch (now_.phase) {
        case Phase::Meet:
            if (!now || (built && anyone > 260)) return sendHome();
            if (anyone < 130 && npcs::ready()) gather(dt);
            if (int money = std::exchange(asked, 0); money && boss) {
                if (game::status().cash < (float)money) { npcs::say(boss, "Cash first, my friend.", 4), offer(); break; }
                game::addCash(-(float)money), stake = money, now_.phase = Phase::Line, clock_ = 0;
                npcs::talk(boss, "Bring your car to the front of the line and stop there.");
            }
            break;
        case Phase::Line: {
            clock_ += dt;
            bool ready = seat();
            if (clock_ > 180) {
                game::addCash((float)stake), stake = 0, now_.phase = Phase::Meet;
                if (boss) npcs::say(boss, "We cannot wait all night. Here is your money.", 5), offer();
            } else if (ready && car && inBox(line, at.x, at.z) && road::speedOf(car) < 3) now_.phase = Phase::Count, count = 4, friends.clear();
            break;
        }
        case Phase::Count:
            if (!car || !inBox(line, at.x, at.z)) { now_.phase = Phase::Line, now_.count = 0; break; }
            count -= dt, now_.count = std::max(0, (int)std::ceil(count));
            if (count > 0) break;
            now_.phase = Phase::Race, now_.field.assign(rivals, {}), me = {}, clock_ = 0, paid = false;
            for (auto& r : field) r.aim = -1, r.again = 0;
            break;
        case Phase::Race: {
            clock_ += dt;
            now_.field.resize((size_t)rivals);
            float leader = done(me, course());
            for (int i = 0; i < rivals; i++) steer(field[i], now_.field[(size_t)i], i, leader, dt);
            now_.field.push_back(me);
            for (auto& one : friends) now_.field.push_back(one.racer);
            if ((me.home || me.out) && !std::exchange(paid, true)) finish();
            bool waiting = std::any_of(now_.field.begin(), now_.field.end(), [](auto& r) { return !r.home && !r.out; });
            if ((paid && !waiting) || clock_ > 420) now_.phase = Phase::Over, over = 0;
            break;
        }
        default:
            if ((over += dt) > 12) sendHome(), told = day, now_.phase = open(day, time) ? Phase::Over : Phase::Off, over = -1e6f;
            if (!open(day, time)) now_ = {}, over = 0;
    }
}

static void driving(const Frame& f, float dt) {
    static Phase before = Phase::Off;
    Phase was = std::exchange(before, now_.phase);
    Object* car = mine(f);
    if (now_.phase == Phase::Race && was != Phase::Race) {
        Vec3 at = road::spotOf(car ? car : f.player);
        me = {}, raced = f.host || (car && road::flat(at, {course().gates[0].x, 0, course().gates[0].z}) < 45);
    }
    if (now_.phase != Phase::Race) {
        if (now_.phase == Phase::Line && f.host) pointAt(course().gates[0]), burn(0);
        else if (now_.phase != Phase::Count) noGoal(), snuff();
        if (now_.phase == Phase::Off || now_.phase == Phase::Over) raced = false;
        return;
    }
    if (!raced) return;
    Vec3 at = road::spotOf(car ? car : f.player);
    static float outside;
    outside = car ? 0 : outside + dt;
    if (!me.home && !me.out) {
        if (car) advance(me, course(), at.x, at.z, road::speedOf(car), dt);
        else me.time += dt;
        if (outside > 20 || me.time > 400) me.out = true;
    }
    if (me.home || me.out) return noGoal(), snuff();
    int next = (me.passed + 1) % (int)course().gates.size();
    pointAt(course().gates[(size_t)next]), burn(next);
    if (!f.host && (tell += dt) > 1) {
        tell = 0;
        char line[64];
        snprintf(line, sizeof line, "%d %.0f %.1f %d", me.passed, me.left, me.time, me.home ? 1 : 0);
        wire.ask(line);
    }
}

static void picture(const Frame& f) {
    View v;
    if (now_.phase == Phase::Line && f.host) v.show = true, v.note = "Stop at the flares to start the race";
    if (now_.phase == Phase::Count) v.show = f.host || mine(f), v.count = now_.count;
    if (now_.phase == Phase::Race && raced && !me.out) {
        auto all = now_.field;
        size_t self = (size_t)rivals;
        if (!f.host) all.push_back(me), self = all.size() - 1;
        else if (all.size() <= self) all.resize(self + 1), all[self] = me;
        v.show = true, v.place = placeOf(all, self, course()), v.of = (int)all.size(), v.laps = course().laps, v.lap = std::min(course().laps, me.passed / (int)course().gates.size() + 1), v.time = me.time;
        if (me.time < 1.5f) v.note = "Go!";
        if (me.home) v.note = "Finished";
    }
    std::lock_guard g(viewLock);
    view = v;
}

static void tick(const Frame& f) {
    if (dirty.exchange(false)) save();
    if (!il::alive(f.player) || f.paused) return;
    flame(f.dt);
    if ((beat += f.dt) < 0.1f) return;
    float dt = std::exchange(beat, 0.f);
    Object* clock = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    int day = clock ? il::value(il::call(clock, "get_ElapsedDays"), 0) : 0, time = clock ? il::value(il::call(clock, "get_CurrentTime"), 0) : 0;
    if (on && open(day, time) && told != day) {
        told = day;
        gangs::News n;
        const Course& c = courses()[(size_t)courseOf(day)];
        n.title = "Street race tonight", n.line = std::string(c.name) + ", find Dex at the start before midnight";
        gangs::notify(n);
    }
    if (f.host) hosting(f, day, time, dt);
    else if (std::string text; wire.receive(text) && !read(text, now_)) now_ = {};
    driving(f, dt), picture(f);
    if (f.host && (share += dt) > 0.5f) share = 0, wire.publish(pack(now_));
}

static void draw() {
    using namespace ui;
    View v;
    {
        std::lock_guard g(viewLock);
        v = view;
    }
    if (!v.show) return;
    G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    if (v.count > 0) return message(std::to_string(v.count), "", 1, 60);
    if (!v.place) return tip("race", v.note, 1, 60);
    char time[16];
    snprintf(time, sizeof time, "%d:%04.1f", (int)v.time / 60, std::fmod(v.time, 60.f));
    std::string place = ordinal(v.place), lap = "Lap " + std::to_string(v.lap) + " of " + std::to_string(v.laps);
    Slot s = slot("race place", ui::Place::Top, {330 * G, 46 * G}, 52);
    if (!s) return;
    ImDrawList* d = hudBox(s);
    float y = s.at.y + s.size.y / 2;
    hudText(d, {s.at.x + 18 * G, y}, place, 22, 0xFFFFFF);
    hudText(d, {s.at.x + 72 * G, y}, "of " + std::to_string(v.of), 15, 0xC8C8C8);
    hudText(d, {s.at.x + 180 * G, y}, v.note.empty() ? lap : v.note, 16, 0xFFFFFF, 0.5f);
    hudText(d, {s.at.x + s.size.x - 18 * G, y}, time, 16, 0xFFFFFF, 1);
    endHudBox();
}

static void leave() {
    noGoal(), snuff();
    for (auto& r : field) r.car.set(nullptr), r = {};
    boss = 0, built = stake = asked = 0, told = -1, now_ = {}, me = {}, raced = false, over = 0, friends.clear(), wire.clear();
    std::lock_guard g(viewLock);
    view = {};
}

static void demo() {
    if (!GetEnvironmentVariableA("LEET_RACE", nullptr, 0)) return;
    std::lock_guard g(viewLock);
    view = {true, 2, 4, 1, 2, 0, 47.3f, ""};
}

static void settings() {
    bool now = on;
    if (ui::gameTick("Street races", now)) on = now, dirty = true;
    ui::hintText("Every third night from nine until midnight. Dex waits at the start, the next gate burns red and shows on the compass.");
    ui::hintText("Friends who sit in a car at the start race along without a stake.");
}
}

extern const Module racesModule;
const Module racesModule{.name = "Street races", .load = races::load, .save = races::save, .tick = races::tick, .leave = races::leave, .draw = races::draw, .settings = races::settings, .demo = races::demo};
