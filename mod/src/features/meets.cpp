#include "meets_core.hpp"
#include "car_seats.hpp"
#include "cars.hpp"
#include "carsound.hpp"
#include "club_door.hpp"
#include "gangs.hpp"
#include "garage.hpp"
#include "module.hpp"
#include "npcs.hpp"
#include "places_build.hpp"
#include "raid_road.hpp"
#include "showroom_core.hpp"
#include "style.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <utility>

namespace meets {
struct Shown { il::Held renderer; int level; };
struct Car { il::Held root; std::vector<std::unique_ptr<Shown>> parts; std::string id; int level = -1; bool tried = false; };
struct Guest { npcs::Id id = 0; float chat = 0; };
static std::atomic<bool> on{true}, dirty{false};
static auto& cars_ = *new std::vector<std::unique_ptr<Car>>;
static auto& guests = *new std::vector<Guest>;
static npcs::Id judge;
static nights::Music music;
static Show show_;
static float beat, pause_, scoreIn;
static int builtDay = -1, told = -1, entered = -1, asked;
static Entry entry;
static size_t called;


static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-meets.ini"; }
static void load() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);)
        if (line.rfind("on=", 0) == 0) on = line != "on=0";
}
static void save() { std::ofstream(file()) << "on=" << on << '\n'; }

static Object* clock() { return il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager")); }
static Vec3 middle(const Site& s) {
    Vec3 all;
    for (auto& one : s.slots) all = all + Vec3{one.x, one.y, one.z};
    Vec3 m = all * (1.f / (float)s.slots.size());
    float a = s.slots[0].yaw * 0.0174533f;
    return m + Vec3{std::sin(a) * 6, 0, std::cos(a) * 6};
}

static void clearCars() {
    for (auto& c : cars_) {
        if (il::alive(c->root.object)) il::callStatic(unity("Object"), "Destroy", {c->root.object}, "Object");
        c->root.set(nullptr);
        for (auto& p : c->parts) p->renderer.set(nullptr);
    }
    cars_.clear(), builtDay = -1;
}

static bool taken(const Slot& s) {
    Object* m = il::singleton(il::cls("ScheduleOne.Vehicles", "VehicleManager"));
    for (Object* car : il::list(m ? il::get<Object*>(m, "AllVehicles", nullptr) : nullptr))
        if (il::alive(car) && road::flat(road::spotOf(car), {s.x, s.y, s.z}) < 2.6f && std::fabs(road::spotOf(car).y - s.y) < 3) return true;
    return false;
}

static void build(Car& c, const Slot& s, int slot, int day) {
    const cars::Design* design = cars::find(c.id);
    if (!design || cars::parts(*design).empty() || taken(s)) return void(c.tried = true);
    if (!cars::prepare(*design)) return;
    c.tried = true;
    Object* root = il::create(unity("GameObject"));
    bool ok = false;
    il::call(root, ".ctor", {il::str("leet meet")}, "String", &ok);
    if (!ok) return;
    c.root.set(root);
    Object* t = places::transformOf(root);
    cars::Frame4 f = cars::frameOf(*design);
    Vec3 floor{s.x, s.y + 1, s.z}, found;
    float ground = road::ground(floor, 2, found) ? found.y : s.y, half = s.yaw * 0.0087266f;
    Vec3 at{s.x, ground + f.radius - f.axle + 0.005f, s.z};
    Quat q{0, std::sin(half), 0, std::cos(half)};
    il::call(t, "SetPositionAndRotation", {&at, &q});
    std::vector<cars::Shown> made;
    if (!cars::stand(*design, t, showroom::paints[paintAt(slot, day, showroom::paintCount)], made)) {
        il::callStatic(unity("Object"), "Destroy", {root}, "Object"), c.root.set(nullptr);
        return;
    }
    for (auto& one : made) {
        auto& part = c.parts.emplace_back(std::make_unique<Shown>());
        part->renderer.set(one.renderer), part->level = one.level;
    }
    float low = f.axle - f.radius;
    for (bool cabin : {false, true}) {
        Object* box = il::call(root, "AddComponent", {il::typeOf(unity("BoxCollider"))}, "Type");
        Vec3 in = cabin ? Vec3{0, low + 1.04f, -0.25f} : Vec3{0, low + 0.49f, 0.06f}, size = cabin ? Vec3{1.35f, 0.5f, 1.9f} : Vec3{1.9f, 0.62f, 4.3f};
        if (il::alive(box)) il::call(box, "set_center", {&in}), il::call(box, "set_size", {&size});
    }
}

static void look(Car& c, float away) {
    int level = showroom::levelAt(away);
    if (std::exchange(c.level, level) == level) return;
    for (auto& p : c.parts) {
        bool seen = showroom::visible(p->level, level);
        if (il::alive(p->renderer.object)) il::call(p->renderer.object, "set_enabled", {&seen});
    }
}

static Object* entrant(const Frame& f, Vec3 at) {
    Object* best = nullptr;
    float least = 1e9f;
    for (Object* v : garage::vehicles()) {
        if (!il::alive(v) || !garage::ownedCar(v) || road::flat(road::spotOf(v), at) > 32 || road::speedOf(v) > 3) continue;
        if (float d = road::flat(road::spotOf(v), road::spotOf(f.player)); d < least) least = d, best = v;
    }
    return best;
}

static void invite() {
    std::vector<npcs::Choice> choices;
    if (entered < 0) choices.push_back({"Enter my car ($250)", [] { asked = 1; }});
    choices.push_back({"What do you look for?", [] { asked = 2; }});
    npcs::talk(judge, entered < 0 ? "Six cars, one trophy. Park yours with the others and I take a look." : "You had your turn tonight. Enjoy the cars.", choices);
}

static void enter(const Frame& f, Vec3 at, int day) {
    Object* car = entrant(f, at);
    if (!car) return void(npcs::talk(judge, "I do not see your car. Park it here with the others first.", {{"Enter my car ($250)", [] { asked = 1; }}}));
    if (game::status().cash < fee) return void(npcs::talk(judge, "Two fifty to enter, cash. Come back when you have it.", {{"Enter my car ($250)", [] { asked = 1; }}}));
    game::addCash(-(float)fee);
    garage::Car work = garage::carOf(car);
    using garage::Work;
    entry = {garage::worthOf(car), work.damage, work.at(Work::Engine) * 2 + work.at(Work::Ecu) * 2 + work.at(Work::Stash), work.at(Work::Paint) > 0 || work.at(Work::Finish) > 0, work.at(Work::Wheels) > 0};
    entered = day, scoreIn = 9;
    logf("meets: entered, worth %.0f, damage %.2f, tuned %d, score %.1f", entry.worth, entry.damage, entry.tuned, scoreOf(entry));
    npcs::walk(judge, road::spotOf(car));
    npcs::say(judge, "All right, let me walk round it.", 4);
}

static void result(int day) {
    int place = placeOf(scoreOf(entry), day), prize = prizeOf(place);
    if (prize) game::addCash((float)prize);
    game::addXp(place == 1 ? 60 : place <= 3 ? 30 : 10);
    std::string line = verdict(place, entry);
    npcs::say(judge, line, 7), npcs::talk(judge, line);
    for (auto& g : guests)
        if (place == 1 && rand() % 2) npcs::say(g.id, rand() % 2 ? "That thing is clean!" : "Knew it!", 4);
    logf("meets: place %d, prize %d", place, prize);
}

static void fill(const Site& site, int day) {
    static auto& places_ = *new std::vector<Spot>;
    if (called == 0) places_ = crowd(site, day);
    if (called > places_.size()) return;
    npcs::Spec s;
    Vec3 found;
    if (called == places_.size()) {
        Vec3 m = middle(site);
        s.name = "Rico", s.look = npcs::Look::Street, s.sex = npcs::Sex::Male, s.place = road::ground(m, 3, found) ? found : m, s.yaw = site.slots[0].yaw + 180, s.seed = 4471;
        judge = npcs::spawn(s);
        if (judge) invite();
    } else {
        Spot p = places_[called];
        Vec3 at{p.x, site.slots[0].y, p.z};
        s.look = called % 3 ? npcs::Look::Street : npcs::Look::Party, s.place = road::ground(at, 3, found) ? found : at, s.yaw = p.yaw, s.seed = (unsigned)(day * 131 + (int)called * 17 + 7);
        if (npcs::Id id = npcs::spawn(s)) guests.push_back({id, 6 + (float)(rand() % 30)});
    }
    called++;
}

static void sendHome() {
    for (auto& g : guests) npcs::leave(g.id);
    if (judge) npcs::leave(judge);
    guests.clear(), judge = 0, called = 0, entered = -1, scoreIn = 0;
}

static void chatter(float dt) {
    static const char* const lines[] = {"Listen to that engine.", "What did you pay for the rims?", "I would never park that on the street.", "Mine is at Marco's for a new map.", "Who lets a car like that get dirty?", "Pop the bonnet, let us see.", "Best night of the week."};
    for (auto& g : guests)
        if ((g.chat -= dt) <= 0) g.chat = 25 + (float)(rand() % 40), npcs::say(g.id, lines[rand() % 7], 4);
}

static void tick(const Frame& f) {
    if (dirty.exchange(false)) save();
    if (!il::alive(f.player) || f.paused) return;
    if (show_.car >= 0 && show_.car < (int)cars_.size()) {
        Car& c = *cars_[(size_t)show_.car];
        if (il::alive(c.root.object)) carsound::perform(c.root.object, c.id, show_.foot);
    }
    if ((beat += f.dt) < 0.1f) return;
    float dt = std::exchange(beat, 0.f);
    Object* time = clock();
    int day = time ? il::value(il::call(time, "get_ElapsedDays"), 0) : 0, now = time ? il::value(il::call(time, "get_CurrentTime"), 0) : 0;
    bool open_ = on && open(day, now);
    const Site& site = sites()[(size_t)siteOf(day)];
    Vec3 at = middle(site);
    float away = road::flat(road::spotOf(f.player), at), anyone = road::watcher(at);
    if (open_ && told != day) {
        told = day;
        gangs::News n;
        n.title = "Car meet tonight", n.line = std::string("At ") + site.title + " until midnight";
        gangs::notify(n);
    }
    if (!open_ && !cars_.empty() && (away > 90 || builtDay != day)) clearCars();
    music.play(open_ && away < 120, "PartyBus_Muffled_Full_Track", at + Vec3{0, 0.6f, 0}, 0.5f, 5, 55);
    if (open_ && away < 170) {
        if (builtDay != day) {
            clearCars(), builtDay = day;
            for (int i = 0; i < (int)site.slots.size(); i++) cars_.push_back(std::make_unique<Car>()), cars_.back()->id = carAt(i, day);
        }
        for (size_t i = 0; i < cars_.size(); i++)
            if (!cars_[i]->tried) { build(*cars_[i], site.slots[i], (int)i, day); break; }
    } else if (open_ && away > 220 && !cars_.empty()) clearCars();
    for (size_t i = 0; i < cars_.size() && i < site.slots.size() && builtDay == day; i++)
        if (cars_[i]->root.object) look(*cars_[i], road::flat(road::spotOf(f.player), {site.slots[i].x, 0, site.slots[i].z}));
    if (open_ && away < 80) step(show_, (int)cars_.size(), dt);
    else show_ = {};
    if (!f.host) return;
    if (open_ && anyone < 120 && npcs::ready()) {
        if ((pause_ -= dt) <= 0) pause_ = 0.5f, fill(site, day);
        chatter(dt);
    } else if (!guests.empty() && (!open_ || anyone > 200)) sendHome();
    if (int what = std::exchange(asked, 0); what && judge) {
        if (what == 1) enter(f, at, day);
        else { std::vector<npcs::Choice> more; if (entered < 0) more.push_back({"Enter my car ($250)", [] { asked = 1; }}); npcs::talk(judge, "Money helps, but work wins. Paint, rims, an engine job. And no dents, please.", more); }
    }
    if (scoreIn > 0 && (scoreIn -= dt) <= 0) result(day);
}

static void leave() {
    clearCars(), music.remove();
    guests.clear(), judge = 0, called = 0, show_ = {}, told = entered = -1, asked = 0, scoreIn = beat = pause_ = 0;
}

static void settings() {
    bool now = on;
    if (ui::gameTick("Car meets", now)) on = now, dirty = true;
    ui::hintText("Every third evening from seven until midnight, in one of three car parks. Bring your own car and let Rico judge it.");
    ui::hintText("In a shared game the host's car can be entered.");
}
}

extern const Module meetsModule;
const Module meetsModule{.name = "Car meets", .load = meets::load, .save = meets::save, .tick = meets::tick, .leave = meets::leave, .settings = meets::settings};
