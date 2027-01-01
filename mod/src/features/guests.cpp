#include "guests.hpp"
#include "backroom.hpp"
#include "club_door.hpp"
#include "fights_vault.hpp"
#include "roulette.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>

namespace guests {
Options options;
static constexpr float cameNear = 42, wentAway = 52;
static constexpr Vec3 middle{19, 0.9f, 91.5f};
static Evening& evening = *new Evening;
static std::atomic<bool> dirty{false};
static bool inWorld, nearby;
static float since, inWorldFor;

static std::filesystem::path optionFile() { return std::filesystem::path(gameDir()) / L"leet-guests.ini"; }
static void load() {
    std::ifstream f(optionFile());
    for (std::string line; std::getline(f, line);)
        if (line == "on=0") options.on = false;
        else if (line.rfind("amount=", 0) == 0) options.amount = std::clamp(std::atoi(line.c_str() + 7), 0, 2);
}
static void save() { std::ofstream(optionFile()) << "on=" << options.on << "\namount=" << options.amount << '\n'; }

static Object* clock() { return il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager")); }
static bool flag(Object* o, const char* field) { return il::get<bool>(o, field, false); }

static bool wellAndAwake(const Frame& f) {
    Object* health = il::get<Object*>(f.player, "Health", nullptr);
    if (il::alive(health) && !il::value(il::call(health, "get_IsAlive"), true)) return false;
    return !flag(f.player, "<IsArrested>k__BackingField") && !flag(f.player, "<IsSleeping>k__BackingField") && !flag(f.player, "<IsUnconscious>k__BackingField");
}

static void enter(const Frame&) { inWorld = true, nearby = false, since = inWorldFor = 0, evening = {}; }

static void leave() {
    inWorld = nearby = false;
    if (peopleHere()) wheelLeave(evening);
    clearPeople(), wheelReset();
    evening = {};
}

static Now nowOf(const Frame& f, Vec3 me) {
    Now n;
    Object* time = clock();
    n.clock = il::value(il::call(time, "get_CurrentTime"), 1200);
    n.open = options.on && roulette::openAt(n.clock);
    n.amount = (Amount)options.amount.load();
    n.x = me.x, n.z = me.z;
    n.bodies = n.open && nearby && npcs::ready() && inWorldFor > 4 && !nights::saving() && wellAndAwake(f);
    n.heard = n.bodies && std::hypot(me.x - middle.x, me.z - middle.z) < 13;
    n.highSeen = backroom::within(me);
    n.highUp = n.bodies && backroom::roomUp() && backroom::openAt(n.clock);
    return n;
}

static void tick(const Frame& f) {
    if (dirty.exchange(false)) save();
    if (!inWorld || !f.host || !il::alive(f.player)) return;
    inWorldFor += f.dt;
    peopleFrame(f, evening);
    since += f.dt;
    if (since < 0.1f) return;
    Vec3 me = nights::feet(f);
    float away = std::hypot(me.x - middle.x, me.z - middle.z);
    nearby = away < (nearby ? wentAway : cameNear);
    if (f.paused || (!nearby && !evening.on)) return void(since = 0);
    Now n = nowOf(f, me);
    if (!n.bodies && peopleHere()) logf("guests: the hall is cleared"), wheelLeave(evening), clearPeople();
    if (!n.bodies && n.open && since < 0.5f) return;
    float dt = std::min(since, 0.5f);
    since = 0;
    if (!n.open) {
        if (evening.on) finish(evening, n);
        return;
    }
    int day = eveningOf(il::value(il::call(clock(), "get_ElapsedDays"), 0), n.clock);
    if (n.bodies) wheelNow(n), look(f, evening, me, n);
    if (!evening.on || evening.day != day) begin(evening, day, (uint64_t)day * 977 + 31, n);
    step(evening, n, dt);
    if (!n.bodies) return;
    wheelWatch(evening, f, me);
    peopleTick(f, evening, n, me);
}

static void settings() {
    bool on = options.on;
    if (ui::gameTick("Casino guests", on)) options.on = on, dirty = true;
    if (!on) return;
    int amount = options.amount;
    if (ui::gameDropdown("Guests in the casino", {"Few", "Normal", "Many"}, amount) && amount >= 0 && amount < 3) options.amount = amount, dirty = true;
    ui::hintText("People who come for the evening, 4 pm to 5 am. They bet their own money, drink, win and lose, and take it well or badly. Talk to them. The host decides.");
}
}

extern const Module guestsModule;
const Module guestsModule = {.name = "Casino guests", .load = guests::load, .save = guests::save, .enter = guests::enter, .tick = guests::tick, .leave = guests::leave, .settings = guests::settings};
