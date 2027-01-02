#include "events_core.hpp"
#include "defence_arms.hpp"
#include "exhaust.hpp"
#include "gangs.hpp"
#include "module.hpp"
#include "npcs.hpp"
#include "police.hpp"
#include "raid_road.hpp"
#include "robbery.hpp"
#include "style.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <utility>

namespace events {
struct Now {
    bool on = false, started = false, settled = false;
    Kind kind = Kind::Brawl;
    Vec3 at;
    std::vector<npcs::Id> who;
    il::Held car;
    float age = 0, turn = 0, puff = 0;
    unsigned luck = 0;
};
static auto& now_ = *new Now;
static Clock clock_;
static std::atomic<bool> on{true}, dirty{false};
static float beat;
static bool helped;

static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-events.ini"; }
static void load() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);)
        if (line.rfind("on=", 0) == 0) on = line != "on=0";
}
static void save() { std::ofstream(file()) << "on=" << on << '\n'; }

static Object* awake(npcs::Id id) {
    Object* body = npcs::object(id);
    return body && il::value(il::call(body, "get_IsConscious"), false) ? body : nullptr;
}
static npcs::Id bring(const char* name, npcs::Look look, Vec3 off, int i) {
    npcs::Spec s;
    Vec3 found, want = now_.at + off;
    s.name = name, s.look = look, s.place = road::ground(want, 3, found) ? found : now_.at, s.seed = now_.luck + (unsigned)i * 1013;
    s.yaw = std::atan2(-off.x, -off.z) * 57.3f;
    npcs::Id id = npcs::spawn(s);
    if (id) now_.who.push_back(id);
    return id;
}

static void over() {
    for (auto id : now_.who) npcs::leave(id);
    if (il::alive(now_.car.object)) road::abandon(now_.car.object);
    now_.car.set(nullptr), now_ = {}, helped = false;
}

static bool begin(const Frame& f, Kind kind) {
    Vec3 me = road::spotOf(f.player);
    now_ = {}, now_.luck = (unsigned)rand(), now_.kind = kind;
    size_t want = kind == Kind::Deal ? 4 : kind == Kind::Breakdown ? 1 : 2;
    if (kind == Kind::Breakdown) {
        road::Spot lane, kerb;
        if (!road::passing(me, 60, 150, true, lane) || !road::kerb(lane.at + Vec3{8, 0, 8}, {}, kerb) || !road::hidden(kerb.at)) return false;
        Object* car = road::make(now_.luck % 2 ? "shitbox" : "dinkler", kerb);
        if (!car) return false;
        now_.at = kerb.at, now_.car.set(car);
        npcs::Id id = bring("Stranded driver", npcs::Look::Casual, {std::sin(kerb.yaw) * 3.2f, 0, std::cos(kerb.yaw) * 3.2f}, 0);
        if (id) npcs::talk(id, "It just died on me. Do you know anything about engines?", {{"Let me have a look", [] { helped = true; }}});
    } else {
        if (!road::unseen(me, 45, 110, now_.at)) return false;
        if (kind == Kind::Brawl) bring("Brawler", npcs::Look::Tough, {1, 0, 0}, 0), bring("Brawler", npcs::Look::Street, {-1, 0, 0}, 1);
        if (kind == Kind::Snatch) bring("Bag snatcher", npcs::Look::Street, {1, 0, 0}, 0), bring("Passer-by", npcs::Look::Office, {-1, 0, 0}, 1);
        if (kind == Kind::Deal)
            for (int i = 0; i < 4; i++) bring("Dealer", i < 2 ? npcs::Look::Crew1 : npcs::Look::Crew2, {i < 2 ? 3.f : -3.f, 0, i % 2 ? 1.2f : -1.2f}, i);
    }
    now_.on = true;
    if (now_.who.size() < want) return over(), false;
    logf("events: %d begins %.0f m away", (int)kind, road::flat(now_.at, me));
    return true;
}

static void tell(const char* title, const std::string& line) {
    gangs::News n;
    n.title = title, n.line = line;
    gangs::notify(n);
}

static void live(const Frame& f, float dt) {
    now_.age += dt, now_.turn -= dt;
    Vec3 me = road::spotOf(f.player);
    if (now_.age > longest || road::watcher(now_.at) > lost) return over();
    bool all = true;
    for (auto id : now_.who) all &= npcs::object(id) != nullptr || !npcs::exists(id);
    if (!all && !now_.started) return;
    bool close = road::watcher(now_.at) < 38;
    if (now_.kind == Kind::Breakdown) {
        Object* car = now_.car.object;
        if (!il::alive(car)) return over();
        if (!now_.settled && (now_.puff -= dt) <= 0) {
            Vec3 hood{0, 0.9f, 1.7f}, at = il::value(il::call(il::call(car, "get_transform"), "TransformPoint", {&hood}, "Vector3"), now_.at);
            now_.puff = 0.3f, exhaust::dust(at.x, at.y, at.z, 0.1f, 1, 0.1f, 0.3f);
        }
        if (helped && !now_.started) now_.started = true, now_.turn = 6, npcs::say(now_.who[0], "Careful, it is hot!", 4);
        if (now_.started && !now_.settled) {
            if (road::flat(me, now_.at) > 6) return void(now_.started = helped = false);
            if (now_.turn > 0) { robbery::noise(robbery::Noise::Scratch, {now_.at.x, now_.at.y + 1, now_.at.z}, 0.35f); return; }
            int pay = reward(now_.kind, now_.luck);
            now_.settled = true, game::addCash((float)pay), game::addXp(10);
            npcs::talk(now_.who[0], "You are a lifesaver!"), npcs::say(now_.who[0], "It runs! Here, take this.", 4);
            tell("Good deed", "The driver gives you $" + std::to_string(pay));
            now_.age = longest - 25;
        }
        return;
    }
    if (!now_.started) {
        if (!close) return;
        now_.started = true, now_.turn = 0;
        if (now_.kind == Kind::Brawl) npcs::say(now_.who[0], "Say that again!", 3);
        if (now_.kind == Kind::Snatch) npcs::say(now_.who[1], "My bag! Stop him!", 5), npcs::flee(now_.who[0]);
        if (now_.kind == Kind::Deal) npcs::say(now_.who[0], "This is short. Where is the rest?", 4), now_.turn = 4;
        return;
    }
    if (now_.kind == Kind::Snatch) {
        Object* thief = awake(now_.who[0]);
        if (thief && !now_.settled) now_.at = npcs::placeOf(now_.who[0]);
        if (thief || now_.settled || !npcs::object(now_.who[0])) return;
        now_.settled = true, now_.age = longest - 25;
        if (road::flat(me, now_.at) > 25) return;
        int pay = reward(now_.kind, now_.luck);
        game::addCash((float)pay), game::addXp(15);
        npcs::say(now_.who[1], "Thank you! Thank you so much!", 5);
        tell("Bag returned", "The owner rewards you with $" + std::to_string(pay));
        return;
    }
    if (now_.turn > 0) return;
    now_.turn = 2.5f;
    size_t half = now_.who.size() / 2;
    Object* side[2] = {};
    for (size_t i = 0; i < now_.who.size(); i++)
        if (Object* body = awake(now_.who[i]); body && !side[i >= half]) side[i >= half] = body;
    bool armed = now_.kind == Kind::Deal;
    for (size_t i = 0; i < now_.who.size(); i++) {
        Object *body = awake(now_.who[i]), *foe = side[i < half];
        if (!body || !foe) continue;
        if (armed) defence::arms::ready(body, 2), defence::arms::hold(body, 2);
        npcs::fight(now_.who[i], foe);
    }
    if ((side[0] && side[1]) || now_.settled) return;
    now_.settled = true, now_.age = longest - (armed ? 70.f : 20.f);
    if (!armed) return;
    Vec3 floor;
    if (!road::ground(now_.at, 3, floor)) floor = now_.at;
    robbery::putCash(f, reward(now_.kind, now_.luck), {floor.x, floor.y, floor.z});
    for (size_t i = 0; i < now_.who.size(); i++)
        if (awake(now_.who[i])) npcs::leave(now_.who[i]);
}

static void tick(const Frame& f) {
    if (dirty.exchange(false)) save();
    if (!f.host || !il::alive(f.player) || f.paused || !npcs::ready() || (beat += f.dt) < 0.25f) return;
    float dt = std::exchange(beat, 0.f);
    if (now_.on) return live(f, dt);
    if (!on) return;
    bool driving = f.move && il::alive(il::get<Object*>(f.move, "<CurrentVehicle>k__BackingField", nullptr));
    if (!due(clock_, crime::stars() == 0 && !driving, dt, (unsigned)rand())) return;
    Object* time = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    if (!begin(f, pick(clock_, time ? il::value(il::call(time, "get_CurrentTime"), 1200) / 100 : 12, (unsigned)rand()))) clock_.wait = 20;
}

static void leave() { now_.car.set(nullptr), now_ = {}, clock_ = {}, beat = 0, helped = false; }

static void settings() {
    bool now = on;
    if (ui::gameTick("Things happen in the street", now)) on = now, dirty = true;
    ui::hintText("Every seven to fourteen minutes: a fight, a bag snatcher, a broken down car or a deal that goes wrong. The host decides.");
}
}

extern const Module eventsModule;
const Module eventsModule{.name = "Street events", .load = events::load, .save = events::save, .tick = events::tick, .leave = events::leave, .settings = events::settings};
