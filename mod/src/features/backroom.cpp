#include "backroom.hpp"
#include "crime.hpp"
#include "fights.hpp"
#include "fights_vault.hpp"
#include "gangs.hpp"
#include "npcs.hpp"
#include "roulette.hpp"
#include "servers.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <random>
#include <sstream>
#include <utility>

namespace backroom {
Options options;
static constexpr float cameNear = 32, wentAway = 50;

static nights::Vault vault{L"leet-backroom.ini", "backroom"};
static nights::Travel travel;
static nights::Prompt door, inner, seat;
static Table& table = *new Table;
static Hand& last = *new Hand;
static std::mutex lock;
static View& shared = *new View;
static std::vector<std::string>& actions = *new std::vector<std::string>;
static std::pair<std::string, std::string>& note = *new std::pair<std::string, std::string>;
static float noteTime;
static std::atomic<bool> open{false}, dirty{false}, demoOnly{false};
static bool inWorld, inside, nearby, wished, settled;
static float since, shut, inWorldFor;
static int paid, rank;
static npcs::Id vince;
static std::string& said = *new std::string;

static std::filesystem::path optionFile() { return std::filesystem::path(gameDir()) / L"leet-backroom-options.ini"; }
static void load() {
    std::ifstream f(optionFile());
    for (std::string line; std::getline(f, line);)
        if (line == "on=0") options.on = false;
}
static void save() { std::ofstream(optionFile()) << "on=" << options.on << '\n'; }

static void tell(const std::string& title, const std::string& line, float seconds = 5) {
    std::lock_guard g(lock);
    note = {title, line}, noteTime = seconds;
}

void worldOpened(const std::string& key, unsigned long long worldTime) {
    table = {};
    vault.open(key, worldTime, [](const std::string& text) { return unpack(text, table); });
    roulette::worldOpened(key, worldTime);
}
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime) {
    Frame f;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "Local", &f.player);
    if (inWorld && il::alive(f.player) && within(nights::feet(f))) {
        nights::placeNow(f, hallAt);
        inside = false, open = false;
        tell("Saving", "You stepped out so the save is not stuck in the back room");
        logf("backroom: moved into the hall for the save");
    }
    vault.before(key, stamp, worldTime, pack(table));
    roulette::beforeSave(key, stamp, worldTime);
}
void afterSave(const std::string& key, unsigned long long worldTime) { vault.after(key, worldTime), roulette::afterSave(key, worldTime); }

void tableWon(float profit) {
    if (!inWorld || profit <= 0) return;
    bool before = invited(table, rank);
    wonOutside(table, profit);
    logf("backroom: %.0f won at the casino tables, %d so far", profit, table.won);
    if (!before && invited(table, rank)) tell("You have been noticed", "Vince by the stairs wants a word");
}

static Object* clock() { return il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager")); }
static int timeNow() { return il::value(il::call(clock(), "get_CurrentTime"), 1200); }
static int dayNow() { return il::value(il::call(clock(), "get_ElapsedDays"), 0); }
static int rankNow() { return il::value(il::call(il::singleton(il::cls("ScheduleOne.Levelling", "LevelManager")), "get_Rank"), 0); }

static unsigned chance() {
    static std::mt19937 rng(std::random_device{}());
    return rng();
}

static void goIn(bool opened) {
    if (travel.busy() || nights::saving()) return door.refused("busy or saving");
    if (!opened) return door.refused("closed"), tell("Nobody answers", "The back room is open from 6 pm to 4 am", 4);
    if (!invited(table, rank)) return door.refused("rank " + std::to_string(rank) + ", " + std::to_string(table.won) + " won"), tell("Invitation only", "Reach the rank of Bagman or win $" + std::to_string(wonEnough) + " at the tables here. So far $" + std::to_string(table.won), 6);
    if (crime::stars() > 0) return door.refused("wanted"), tell("Not now", "Lose the police first", 4);
    travel.go(insideAt);
    logf("backroom: let in, rank %d, %d won", rank, table.won);
}

static std::string doorLine(bool opened) {
    if (!opened) return "Back room, open 6 pm to 4 am";
    if (invited(table, rank)) return "Go into the back room";
    return "Invitation only. Win $" + std::to_string(wonEnough - table.won) + " more at the tables here, or reach the rank of Bagman";
}

static void doors(const Frame& f, bool opened, bool ready) {
    if (!ready) return door.remove(), inner.remove(), seat.remove();
    if (!il::alive(door.interact.object)) {
        bool ok = door.make("leet back room door", {13.48f, 2.1f, 91.24f}, {0.95f, 1.4f, 0.12f}, 2.6f);
        ok &= inner.make("leet back room way out", {11.9f, 2.0f, 90.58f}, {0.9f, 1.9f, 0.16f}, 2.6f);
        ok &= seat.make("leet high table", {10.75f, 1.75f, 87.15f}, {2.1f, 0.5f, 1.3f}, 3.2f);
        logf("backroom: doors and table %s", ok ? "ok" : "failed");
    }
    door.say(doorLine(opened));
    inner.say("Leave the back room");
    seat.say("Sit down at the high table");
    if (door.used(f, !inside)) goIn(opened);
    if (inner.used(f, inside) && !travel.busy()) open = false, travel.go(hallAt);
    if (seat.used(f, inside) && inside && !travel.busy()) open = true;
}

static void host(const Frame& f, bool wanted, bool opened) {
    static float wait;
    if ((wait += f.dt) < 0.5f) return;
    wait = 0;
    if (!wanted) {
        if (vince) npcs::remove(std::exchange(vince, 0));
        return said.clear();
    }
    if (!vince) {
        npcs::Spec s;
        s.name = "Vince", s.place = {15.0f, 0.9f, 91.9f}, s.yaw = 60, s.look = npcs::Look::Office, s.sex = npcs::Sex::Male, s.seed = 9401;
        vince = npcs::spawn(s), said.clear();
        if (!vince) return;
        logf("backroom: Vince is at the door");
        npcs::whenOver(vince, [id = vince](npcs::End) {
            if (vince == id) vince = 0;
        });
    }
    if (nights::talking(f) || !npcs::object(vince)) return;
    if (std::exchange(wished, false)) goIn(opened);
    bool may = invited(table, rank);
    std::string line = may ? "Your table is ready. $500 a hand and up." : "Private game. Make a name for yourself first, or win $" + std::to_string(wonEnough) + " out here.";
    if (line == said) return;
    said = line;
    if (may) npcs::talk(vince, line, {{"Take me in.", [] { wished = true; }}, {"Not tonight.", {}}});
    else npcs::talk(vince, line, {});
}

static void took(const Answer& a) {
    if (a.take) game::addCash(-(float)a.take);
    if (!a.ok && !a.text.empty()) tell(a.text, "", 3.5f);
}

static void obey() {
    std::vector<std::string> now;
    {
        std::lock_guard g(lock);
        now.swap(actions);
    }
    for (auto& line : now) {
        std::istringstream s(line);
        std::string verb;
        int bet = 0;
        s >> verb >> bet;
        if (!inside || nights::saving()) continue;
        if (verb == "deal") {
            Answer a = deal(table, bet, gangs::cashNow(), chance());
            took(a);
            if (a.ok) since = 0, settled = false, paid = 0, logf("backroom: hand %d for %d", table.hands, bet);
        }
        if (verb == "hit") hit(table);
        if (verb == "stand") stand(table);
        if (verb == "double") took(twice(table, gangs::cashNow()));
    }
}

static void play(float dt) {
    if (table.hand.phase == Phase::None || nights::saving()) return;
    if (table.hand.phase == Phase::Playing) {
        since = 0;
        if (!open || !inside) stand(table);
    }
    last = table.hand;
    if (table.hand.phase != Phase::Done || (since += dt) < revealTime(last)) return;
    paid = settle(table), settled = true;
    if (paid) game::addCash((float)paid);
    logf("backroom: hand settled, %d paid, %d tonight", paid, table.profit);
}

static void giveBack() {
    if (!table.owed || inWorldFor < 5 || nights::saving()) return;
    int owed = takeOwed(table);
    game::addCash((float)owed);
    logf("backroom: %d from an unfinished hand paid", owed);
    tell("The high table", "Your last hand was played out. You get $" + std::to_string(owed), 7);
}

static void watch(bool opened, bool ready, float dt) {
    if (!inside || travel.busy()) return void(shut = 0);
    shut = opened && ready ? 0 : shut + dt;
    if (shut > 2 && table.hand.phase == Phase::None) open = false, travel.go(hallAt), tell("The table is closed", "See you tomorrow night");
}

static void enter(const Frame& f) {
    static bool hooked;
    if (!std::exchange(hooked, true)) hookTables();
    if (!f.host) vault.close();
    if (!vault.loaded) table = {};
    last = {};
    inWorld = true, inside = nearby = wished = settled = false;
    since = shut = inWorldFor = 0, paid = 0, rank = 0, vince = 0, travel.left = 0;
}

static void leave() {
    inWorld = inside = open = false;
    vault.close();
    if (vince) npcs::remove(std::exchange(vince, 0));
    clearSet(), door.remove(), inner.remove(), seat.remove();
    table = {}, last = {}, travel.left = 0, said.clear();
    std::lock_guard g(lock);
    actions.clear(), shared = {}, noteTime = 0;
}

static void show() {
    View v{table, last, paid, gangs::cashNow(), since, settled};
    std::lock_guard g(lock);
    shared = std::move(v);
}

static void tick(const Frame& f) {
    static float slow = 9;
    if (dirty.exchange(false)) save();
    if (!inWorld || !il::alive(f.player)) return;
    if (!nights::saving()) travel.tick(f.dt);
    Vec3 at = nights::feet(f);
    inside = within(at), inWorldFor += f.dt;
    float away = std::hypot(at.x - roomAt.x, at.z - roomAt.z);
    nearby = away < (nearby ? wentAway : cameNear);
    if ((slow += f.dt) > 1) slow = 0, rank = rankNow();
    int now = timeNow();
    bool opened = options.on && f.host && vault.ready() && openAt(now);
    if (opened) newNight(table, nightOf(dayNow(), now));
    bool ready = setTick(f.host && options.on && (nearby || inside));
    if (f.host && vault.loaded) giveBack(), play(f.dt), obey();
    host(f, opened && ready && nearby, opened);
    doors(f, opened, ready);
    watch(opened, ready, f.dt);
    if (open && !inside) open = false;
    if (open) show();
}

void act(const std::string& line) {
    std::lock_guard g(lock);
    actions.push_back(line);
}
static bool covers() { return open; }
void close() { open = false; }

static void draw() {
    static float shown;
    float dt = ImGui::GetIO().DeltaTime, left = 0;
    shown += ((open ? 1.f : 0.f) - shown) * std::min(1.f, dt * 13);
    if (!open && shown < 0.01f) shown = 0;
    View v;
    std::pair<std::string, std::string> words;
    {
        std::lock_guard g(lock);
        if (demoOnly) shared.since += dt;
        v = shared, words = note, left = noteTime = std::max(0.f, noteTime - dt);
    }
    ui::G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    nights::drawPrompt();
    travel.curtain();
    if (shown > 0) panel(v, shown);
    if (left > 0 && !words.first.empty()) fights::banner(words.first, words.second, std::min(1.f, left * 2));
}

static void settings() {
    bool on = options.on;
    if (ui::gameTick("Casino back room", on)) options.on = on, dirty = true;
    ui::hintText("Blackjack from $500 to $10 million a hand behind the door under the casino stairs, 6 pm to 4 am, as many hands as you like. Invitation: rank Bagman, or $2,000 won at the casino's own card tables. Host only.");
}

static void demo() {
    static bool begun;
    if (std::exchange(begun, true)) return;
    char text[16] = "";
    GetEnvironmentVariableA("LEET_BACKROOM", text, sizeof text);
    if (!*text) return;
    View v;
    v.cash = 18250, v.table.hands = 3, v.table.profit = -1500;
    Hand h;
    h.bet = h.staked = 1000, h.phase = Phase::Playing, h.mine = {13 + 9, 26 + 5}, h.house = {39 + 6, 0};
    std::string mode = text;
    if (mode == "won") h.phase = Phase::Done, h.mine.push_back(3), h.house = {39 + 5, 26 + 11, 9}, v.settled = true, v.paid = 1950;
    if (mode != "empty") v.last = h;
    if (mode == "play") v.table.hand = h;
    std::lock_guard g(lock);
    shared = std::move(v);
    demoOnly = open = true;
}
}

extern const Module backroomModule;
const Module backroomModule = {.name = "Casino back room", .load = backroom::load, .save = backroom::save, .enter = backroom::enter, .tick = backroom::tick, .leave = backroom::leave, .draw = backroom::draw, .settings = backroom::settings, .covers = backroom::covers, .close = backroom::close, .demo = backroom::demo};
