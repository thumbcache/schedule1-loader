#include "npcs_internal.hpp"
#include "style.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>

namespace npcs {
static constexpr float countMost = 60;
static std::atomic<float> count{32};
static std::atomic<bool> named{true};
static std::atomic<int> back{15};
static const std::vector<int> waits{0, 5, 10, 15, 30, 60};
static std::atomic<int> eased{60};
static std::atomic<bool> dirty{false};
static bool host, inWorld, allowed;
static float lacking;

struct Cost { double total = 0, worst = 0, frames = 0; int ticks = 0, most = 0; float since = 0; };
static Cost cost;

static std::filesystem::path optionFile() { return std::filesystem::path(gameDir()) / L"leet-npcs.ini"; }

static void load() {
    std::ifstream f(optionFile());
    bool larger = false;
    for (std::string line; std::getline(f, line);)
        if (line == "town=2") larger = true;
        else if (line.rfind("named=", 0) == 0) named = line == "named=1";
        else if (line.rfind("back=", 0) == 0) back = std::clamp(std::atoi(line.c_str() + 5), 0, 60);
        else if (line.rfind("people=", 0) == 0) count = std::clamp((float)std::atof(line.c_str() + 7), 0.f, countMost);
    if (!larger && count == 16) count = 32;
}
static void save() {
    std::ofstream f(optionFile());
    f << "people=" << (int)count.load() << "\nnamed=" << named << "\nback=" << back << "\ntown=2\n";
}

bool ready() { return inWorld && host && allowed && bodiesWork() && il::singleton(il::cls("ScheduleOne.SpecialCustomers", "SpecialCustomerManager")) != nullptr; }

static void dropEveryone(bool alive) {
    auto gone = std::move(everybody());
    everybody().clear();
    for (auto& p : gone) {
        if (alive) release(*p);
        else p->npc.set(nullptr), p->target.set(nullptr), p->appearance.set(nullptr), p->outfit.set(nullptr);
        finish(*p, End::Removed);
    }
    forgetTalk();
    if (host || !alive) dropBodies(alive);
}

static void checkLobby() {
    static DWORD checked;
    if (GetTickCount() - checked < 1500) return;
    checked = GetTickCount();
    shareMine();
    if (!host) return;
    bool all = everyoneHasIt();
    if (all) lacking = 0;
    else if (!lacking) lacking = now;
    if (!all && now - lacking > 60 && !everybody().empty()) {
        logf("npcs: somebody in the lobby does not have the added people, so they were removed");
        dropEveryone(true);
    }
    allowed = all;
}

static void watchHealth(Person& p) {
    if (p.over) return;
    Object* health = part(p, "get_Health");
    bool dead = il::get<bool>(health, "<IsDead>k__BackingField", false), out = il::get<bool>(health, "<IsKnockedOut>k__BackingField", false);
    if (!dead && !out) return;
    p.fallen = now;
    namedFell(p, dead);
    if (p.street) lose(p.spec.place, back);
    finish(p, dead ? End::Killed : End::KnockedOut);
}

static void fadeOut(Person& p) {
    float away = 0;
    nearestPlayer(spot(p.npc.object), &away);
    if (now - p.fallen > 60 && away > 35) drop(p);
}

static void live(Person& p) {
    if (!p.ready && !bodiesWork()) return drop(p);
    if (!p.ready) return void(p.next = embody(p) ? now : p.next);
    if (!il::alive(p.npc.object)) return drop(p);
    watchHealth(p);
    if (p.dropped) return;
    if (p.over) return fadeOut(p);
    p.pause = ease(p);
    speak(p);
    if (p.order == Order::Free) liveStreet(p);
    else if (p.order == Order::Routine) liveNamed(p);
    else obey(p);
}

static void liveSome() {
    auto& all = everybody();
    int budget = 3;
    for (size_t i = 0; i < all.size() && budget > 0; i++) {
        Person& p = *all[i];
        if (p.dropped || now < p.next) continue;
        p.next = now + (p.street ? p.pause : 0.3f);
        live(p);
        budget--;
    }
}

static void clearDropped() {
    std::vector<std::unique_ptr<Person>> gone;
    auto& all = everybody();
    for (auto& p : all)
        if (p->dropped) gone.push_back(std::move(p));
    std::erase(all, nullptr);
    for (auto& p : gone) release(*p), finish(*p, End::Removed);
}

static int townOut() {
    int out = 0;
    for (auto& p : everybody()) out += (p->street || p->named >= 0) && !p->dropped;
    return out;
}

static void hostTick() {
    static DWORD shared, counted;
    static int wanted;
    if (GetTickCount() - counted > 3000) counted = GetTickCount(), wanted = allowed ? wantedNow(count) : 0;
    if (allowed) {
        prepareBodies(std::min<int>((int)everybody().size(), 80));
        int most = bodiesWork() && paceReady() ? paceCap() : 0, out = townOut(), own = 0;
        for (auto& p : everybody()) own += p->named >= 0 && !p->dropped;
        namedTick(named && bodiesWork(), most - out);
        streetTick(std::clamp(std::min(wanted, most) - own, 0, std::max(0, (int)countMost - own)));
        eased = paceCap();
    }
    townTick(back);
    liveSome();
    answerChoices();
    clearDropped();
    if (GetTickCount() - shared > 1000) shared = GetTickCount(), publish();
}

static double millis() {
    static LARGE_INTEGER rate;
    if (!rate.QuadPart) QueryPerformanceFrequency(&rate);
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart * 1000.0 / rate.QuadPart;
}

static void measure(double spent, float dt) {
    cost.total += spent, cost.worst = std::max(cost.worst, spent), cost.frames += dt * 1000, cost.ticks++;
    cost.most = std::max(cost.most, (int)everybody().size());
    if (now - cost.since < 120) return;
    if (cost.ticks) logf("npcs: %d people, our part %.3f ms a frame, worst %.2f ms, whole frame %.2f ms", cost.most, cost.total / cost.ticks, cost.worst, cost.frames / cost.ticks);
    cost = {};
    cost.since = now;
}

static void enter(const Frame& f) {
    host = f.host, inWorld = true, allowed = false, lacking = 0;
    now = f.seconds;
    cost = {}, cost.since = now;
    paceReset();
}

static void leave() {
    inWorld = false;
    forgetNamed();
    forgetChunks();
    dropEveryone(false);
    forgetPlaces();
    forgetLooks();
}

static void tick(const Frame& f) {
    if (dirty.exchange(false)) save();
    if (!il::alive(f.player)) return;
    if (f.host != host) dropEveryone(true), forgetNamed(), enter(f);
    double begun = millis();
    if (host) paceFrame(f.dt * 1000, townOut(), f.focused && !f.paused && f.dt < 0.1f);
    now = f.seconds;
    watcher = spot(f.player);
    checkLobby();
    if (host) hostTick();
    else {
        static DWORD mirrored;
        if (GetTickCount() - mirrored > 1000) mirrored = GetTickCount(), mirror();
    }
    measure(millis() - begun, f.dt);
}

static void settings() {
    float before = count;
    ui::gameSlider("People in town", count, 0, countMost, count.load() < 1 ? "None" : "%.0f");
    if (before != count) dirty = true;
    bool some = named;
    if (ui::gameTick("New people with names", some)) named = some, dirty = true;
    std::vector<std::string> names;
    for (int m : waits) names.push_back(m ? std::to_string(m) + " minutes" : "The game's own rule");
    int pick = int(std::find(waits.begin(), waits.end(), back.load()) - waits.begin());
    if (pick == (int)waits.size()) pick = 3;
    if (ui::gameDropdown("People come back after", names, pick) && pick >= 0 && pick < (int)waits.size()) back = waits[pick], dirty = true;
    if (eased < (int)countMost && eased < (int)count) ui::hintText("Fewer people are out right now to keep the game smooth.");
    ui::hintText("Extra townspeople around you. Fewer come out at night, in rain and during curfew. Killed and knocked out people come back when nobody is near. The host decides.");
}
}

extern const Module npcsModule = {.name = "townspeople", .load = npcs::load, .enter = npcs::enter, .tick = npcs::tick, .leave = npcs::leave, .settings = npcs::settings};
