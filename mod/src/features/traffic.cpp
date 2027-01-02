#include "traffic_core.hpp"
#include "cartheft.hpp"
#include "module.hpp"
#include "npcs.hpp"
#include "raid_road.hpp"
#include "style.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <utility>

namespace traffic {
struct Ride {
    il::Held car;
    npcs::Id driver = 0;
    Vec3 goal;
    Car state;
};
static std::atomic<int> level{(int)Level::Normal};
static std::atomic<bool> dirty{false};
static auto& rides = *new std::vector<std::unique_ptr<Ride>>;
static float beat, next;
static size_t turn;
static int serial, failed;

static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-traffic.ini"; }
static void load() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);)
        if (line.rfind("level=", 0) == 0) level = std::clamp(std::atoi(line.c_str() + 6), 0, (int)Level::Count - 1);
}
static void save() { std::ofstream(file()) << "level=" << level << '\n'; }

static int hourNow() {
    Object* time = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    return il::value(il::call(time, "get_CurrentTime"), 1200) / 100;
}

static bool carries(Object* car) { return il::value(il::call(car, "get_CurrentPlayerOccupancy"), 0) > 0; }

static void dropDriver(Ride& r) {
    if (r.driver) npcs::remove(r.driver);
    r.driver = 0;
}

static void remove(Ride& r) {
    road::scrap(r.car.object);
    dropDriver(r);
}

static void release(Ride& r) {
    if (r.driver && npcs::object(r.driver)) npcs::leave(r.driver);
    r.driver = 0;
    road::abandon(r.car.object);
}

static bool spawn(Vec3 me) {
    std::vector<Vec3> taken;
    for (auto& r : rides)
        if (il::alive(r->car.object)) taken.push_back(road::spotOf(r->car.object));
    road::Spot from;
    if (taken.empty() ? !road::entry(me, {}, from) : !road::passing(me, 100, 260, true, from)) return false;
    auto models = road::models();
    std::vector<int> weights;
    for (auto& m : models) weights.push_back(weightOf(m.code));
    int which = pick(weights, (unsigned)rand());
    if (which < 0) return false;
    Object* car = road::make(models[(size_t)which].code, from);
    if (!car) return false;
    auto r = std::make_unique<Ride>();
    r->car.set(car), r->state.legs = 1 + rand() % 3;
    int colour = rand() % 16;
    il::call(car, "SendOwnedColor", {&colour});
    npcs::Spec s;
    Vec3 side{std::cos(from.yaw) * -2.2f, 0, std::sin(from.yaw) * 2.2f};
    if (!road::ground(from.at + side, 4, s.place)) s.place = from.at + side;
    s.name = "Driver", s.look = rand() % 3 ? npcs::Look::Casual : npcs::Look::Office, s.seed = (unsigned)++serial * 7919u + 13, s.yaw = from.yaw * 57.29578f;
    r->driver = npcs::spawn(s);
    if (!r->driver) return il::call(car, "DestroyVehicle"), false;
    static bool told;
    if (!std::exchange(told, true)) logf("traffic: first car, a %s, %.0f m away", models[(size_t)which].code.c_str(), road::flat(from.at, me));
    rides.push_back(std::move(r));
    return true;
}

static bool seat(Ride& r) {
    Object* body = npcs::object(r.driver);
    if (!body) return false;
    if (il::value(il::call(body, "get_IsInVehicle"), false)) return true;
    npcs::wait(r.driver);
    il::call(body, "EnterVehicle", {nullptr, r.car.object});
    return il::value(il::call(body, "get_IsInVehicle"), false);
}

static void route(Ride& r, Vec3 me, bool leaving) {
    road::Spot to;
    Vec3 here = road::spotOf(r.car.object);
    if (leaving ? !road::away(here, to) : !road::passing(me, 12, 95, false, to) || road::flat(to.at, here) < 25) {
        if (!road::away(here, to)) return;
    }
    r.goal = to.at;
    bool ok = road::drive(r.car.object, r.goal, false, true);
    road::lights(r.car.object);
    static bool told;
    if (!std::exchange(told, true)) logf("traffic: first drive %s", ok ? "ok" : "failed");
}

static Look look(Ride& r) {
    Look l;
    Object* car = r.car.object;
    if (!il::alive(car)) return l.alive = false, l;
    Vec3 at = road::spotOf(car);
    Object* agent = il::get<Object*>(car, "Agent", nullptr);
    l.player = carries(car), l.driver = npcs::exists(r.driver) && npcs::object(r.driver);
    l.seated = l.player || (r.state.aboard ? l.driver && il::value(il::call(npcs::object(r.driver), "get_IsInVehicle"), false) : seat(r));
    if (r.state.aboard) l.driver = l.driver && l.seated;
    l.going = il::alive(agent) && (il::value(il::call(agent, "get_AutoDriving"), false) || il::value(il::call(agent, "get_NavigationCalculationInProgress"), false));
    l.room = r.state.still > backMost - 2 && road::roomBehind(car);
    l.speed = road::speedOf(car), l.left = road::flat(at, r.goal), l.watcher = road::watcher(at), l.hidden = road::hidden(at);
    return l;
}

static void clear() {
    for (auto& r : rides) remove(*r);
    rides.clear();
}

static void tick(const Frame& f) {
    if (dirty.exchange(false)) save();
    if (!f.host || !il::alive(f.player) || f.paused) return;
    road::steady(f.dt);
    if (f.seconds < 20 || !npcs::ready()) return;
    if ((beat += f.dt) < 0.25f) return;
    float passed = beat;
    beat = 0, next -= passed;
    Vec3 me = road::spotOf(f.player);
    int want = wanted((Level)level.load(), hourNow());
    if (!level && !rides.empty()) return clear();
    if (next <= 0) {
        next = 4 + (float)(rand() % 50) / 10;
        if ((int)rides.size() < want && failed < 40) failed = spawn(me) ? 0 : failed + 1;
        road::tidy();
    }
    if (rides.empty()) return;
    turn %= rides.size();
    Ride& r = *rides[turn];
    Do what = step(r.state, look(r), passed * (float)rides.size());
    if (what == Do::Route || what == Do::Leave) route(r, me, what == Do::Leave);
    if (what == Do::Back) {
        bool ok = road::back(r.car.object);
        if (r.state.backs < 3) logf("traffic: a wedged car backs up %s", ok ? "ok" : "failed");
    }
    if (what == Do::Release) release(r);
    if (what == Do::Remove) remove(r);
    if (what == Do::Release || what == Do::Remove) rides.erase(rides.begin() + (ptrdiff_t)turn);
    else turn++;
}

bool dragOut(Object* car) {
    auto it = std::find_if(rides.begin(), rides.end(), [&](auto& r) { return r->car.object == car; });
    if (it == rides.end()) return false;
    npcs::Id driver = (*it)->driver;
    if (Object* body = npcs::object(driver)) il::call(body, "ExitVehicle"), npcs::flee(driver);
    road::halt(car);
    (*it)->car.set(nullptr);
    rides.erase(it);
    return true;
}

static void leave() {
    for (auto& r : rides) r->car.set(nullptr);
    rides.clear();
    beat = next = 0, turn = 0, failed = 0;
}

static void settings() {
    int now = level;
    if (ui::gameDropdown("Traffic", levelNames(), now)) level = std::clamp(now, 0, (int)Level::Count - 1), dirty = true;
    ui::hintText("More cars with drivers on the roads, most of them in the morning and late afternoon. In a shared game the host decides.");
}
}

extern const Module trafficModule;
const Module trafficModule{.name = "Traffic", .load = traffic::load, .save = traffic::save, .tick = traffic::tick, .leave = traffic::leave, .settings = traffic::settings};
