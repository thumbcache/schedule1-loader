#include "fights.hpp"
#include "fights_vault.hpp"
#include "gangs.hpp"
#include "servers.hpp"
#include "style.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <random>
#include <sstream>
#include <utility>

namespace fights {
Options options;
static constexpr Vec3 outside{-66.2f, ringY, 136.6f};
static constexpr float cameNear = 75, wentAway = 110;

static std::mutex lock;
static View& shared = *new View;
static std::vector<std::string>& actions = *new std::vector<std::string>;
static std::pair<std::string, std::string>& note = *new std::pair<std::string, std::string>;
static float noteTime;
static std::atomic<bool> open{false}, dirty{false};

static nights::Vault vault{L"leet-fights.ini", "fights"};
static Board& board = *new Board;
static Ring ring;
static Bout bout;
static End result = End::None;
static bool inWorld, nearby, demoOnly, handsAway, sent;
static float inWorldFor, asking, healthThen;
static std::atomic<float> moving{0};

static std::filesystem::path optionFile() { return std::filesystem::path(gameDir()) / L"leet-fights-options.ini"; }
static void load() {
    std::ifstream f(optionFile());
    for (std::string line; std::getline(f, line);)
        if (line == "on=0") options.on = false;
}
static void save() { std::ofstream(optionFile()) << "on=" << options.on << '\n'; }

static float dice() {
    static std::mt19937 rng(std::random_device{}());
    return (rng() >> 8) / 16777216.f;
}

void worldOpened(const std::string& key, unsigned long long worldTime) {
    board = {};
    vault.open(key, worldTime, [](const std::string& text) { return unpack(text, board); });
}
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime) { vault.before(key, stamp, worldTime, pack(board)); }
void afterSave(const std::string& key, unsigned long long worldTime) { vault.after(key, worldTime); }

static Object* clock() { return il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager")); }
static int timeNow() { return il::value(il::call(clock(), "get_CurrentTime"), 1200); }
static int dayNow() { return il::value(il::call(clock(), "get_ElapsedDays"), 0); }

static Object* healthOf(const Frame& f) {
    Object* h = il::get<Object*>(f.player, "Health", nullptr);
    return il::alive(h) ? h : nullptr;
}
static float health(const Frame& f) { return il::value(il::call(healthOf(f), "get_CurrentHealth"), 100.f); }
static Vec3 feet(const Frame& f) { return il::value(il::call(il::call(f.player, "get_transform"), "get_position"), Vec3{}); }
static float awayFrom(Vec3 at) { return std::hypot(at.x - ringX, at.z - ringZ) + std::max(0.f, std::fabs(at.y - ringY) - 3) * 4; }
static bool flag(Object* o, const char* field) { return il::get<bool>(o, field, false); }

static void tell(const std::string& title, const std::string& line, float seconds) {
    std::lock_guard g(lock);
    note = {title, line}, noteTime = seconds;
}

static void hands(const Frame& f, bool free) {
    if (!il::alive(f.inventory)) return;
    bool on = !free, now = il::value(il::call(f.inventory, "get_EquippingEnabled"), true);
    if (free ? now : handsAway) il::call(f.inventory, "SetEquippingEnabled", {&on});
    handsAway = free;
}

static void start(const Answer& a) {
    if (!a.ok) return tell(a.text, "", 3.5f);
    if (!bringOut(board.bout)) {
        settle(board, End::Void, dice);
        return tell("Nobody showed up", "Your money stays with you", 4);
    }
    game::addCash(-(float)a.take);
    bout = board.bout, result = End::None;
    begin(ring, bout.kind);
    open = false;
    logf("fights: bout %d, kind %d, %d paid", bout.id, (int)bout.kind, a.take);
    tell(a.text, bout.kind == Kind::Mine ? "Step into the ring" : "They are on their way", 4);
}

static void obey(const Frame& f) {
    std::vector<std::string> now;
    {
        std::lock_guard g(lock);
        now.swap(actions);
    }
    for (auto& line : now) {
        std::istringstream s(line);
        std::string verb;
        int which = 0, bet = 0;
        s >> verb >> which >> bet;
        if (ring.stage != Stage::Idle || !crowdHere() || nights::saving()) continue;
        if (verb == "enter") start(enter(board, which, bet, gangs::cashNow(), health(f)));
        if (verb == "wager") start(wager(board, which == 1, bet, gangs::cashNow(), dice));
    }
}

static void carryOut(const Frame& f) {
    if (il::value(il::call(healthOf(f), "get_IsAlive"), false) && !flag(f.player, "<IsArrested>k__BackingField")) {
        float rest = wakesWith;
        il::call(healthOf(f), "SetHealth", {&rest});
        moving = 2.6f;
    }
}

static void moveOut(float dt) {
    if (moving <= 0) return;
    float before = moving, after = before - dt;
    moving = after;
    if (before > 1.7f && after <= 1.7f) game::teleport(outside);
}

static void ended(const Frame& f, End how) {
    result = how;
    bool lost = bout.kind == Kind::Mine && how == End::Lost;
    stopFight(lost);
    if (lost) carryOut(f);
    logf("fights: bout %d over, result %d", bout.id, (int)how);
}

static void payUp() {
    if (result == End::None || nights::saving()) return;
    Settled s = settle(board, std::exchange(result, End::None), dice);
    if (s.pay > 0) game::addCash((float)s.pay);
    logf("fights: paid %d, %d beaten, balance of all nights %d", s.pay, board.beaten, board.made);
    tell(s.title, s.line, 6);
}

static Eye see(const Frame& f) {
    Eye e;
    e.health = health(f), e.away = awayFrom(feet(f));
    e.mineDown = !il::value(il::call(healthOf(f), "get_IsAlive"), true) || flag(f.player, "<IsArrested>k__BackingField") || flag(f.player, "<IsUnconscious>k__BackingField");
    e.hold = f.covered || f.paused;
    static float held;
    held = handsAway && il::value(il::call(f.inventory, "get_isAnythingEquipped"), false) ? held + f.dt : 0;
    e.armed = held > 1;
    look(bout, e);
    e.broken |= !crowdHere() && ring.stage != Stage::Fighting;
    return e;
}

static void play(const Frame& f) {
    if (ring.stage == Stage::Idle) return;
    Stage before = ring.stage;
    Eye e = see(f);
    bool mine = bout.kind == Kind::Mine;
    if (End how = step(ring, e, f.dt); how != End::None) ended(f, !mine && how == End::Won && e.aDown == bout.firstWins ? End::Void : how);
    hands(f, mine && (ring.stage == Stage::Count || ring.stage == Stage::Fighting));
    if (ring.stage == Stage::Fighting) {
        if (before != Stage::Fighting) startFight(bout, f.player);
        else keepFighting(bout, f.player, f.dt);
        if (mine && e.health < healthThen - 0.5f) cheer(true);
    }
    if (ring.stage == Stage::Count) readyStance(bout, f.dt);
    if (ring.stage == Stage::After) afterFight(f.dt);
    healthThen = e.health;
    if (ring.stage == Stage::After && ring.clock > 3 && !sent) sent = true, clearFighters(true);
    if (ring.stage != Stage::After) sent = false;
}

static std::string greeting() {
    if (board.champion()) return "The champ! They all want a piece of you.";
    if (!board.beaten) return "Fists only, nobody dies, cash up front. You in, or are you here to watch?";
    return std::string(ladder[(size_t)nextUp(board)].name) + " has been asking about you.";
}

static void giveBack() {
    if (!board.refund || inWorldFor < 5 || nights::saving()) return;
    int back = takeBack(board);
    game::addCash((float)back);
    logf("fights: %d from a bout that was cut off paid back", back);
    tell("Fight Night", "The last bout was cut off. You get $" + std::to_string(back) + " back", 7);
}

static void show(const Frame& f, bool isOpen) {
    View v;
    v.board = board, v.ring = ring, v.bout = bout;
    v.cash = gangs::cashNow(), v.health = health(f), v.host = f.host, v.ready = vault.ready(), v.open = isOpen, v.people = crowdHere();
    if (ring.stage != Stage::Idle) healthOf(bout, v.left, v.right);
    std::lock_guard g(lock);
    shared = std::move(v);
}

static void openCard(const Frame& f) {
    if (cardAsked()) asking = 3;
    if (asking <= 0) return;
    asking -= f.dt;
    if (asking > 2.6f || f.covered || il::value(il::call(f.camera, "get_ActiveUIElementCount"), 1) != 0) return;
    asking = 0, open = true;
}

static void enter(const Frame& f) {
    if (!f.host) vault.close();
    if (!vault.loaded) board = {};
    ring = {}, bout = {}, result = End::None;
    inWorld = true, nearby = handsAway = sent = false;
    inWorldFor = asking = 0, moving = 0;
}

static void leave() {
    inWorld = open = false;
    vault.close();
    clearPeople(), clearSet();
    ring = {}, bout = {}, board = {}, result = End::None, handsAway = false;
    std::lock_guard g(lock);
    actions.clear(), shared = {}, noteTime = 0;
}

static void tick(const Frame& f) {
    static float slow;
    if (dirty.exchange(false)) save();
    if (!inWorld || !il::alive(f.player)) return;
    moveOut(f.dt);
    if (!f.host && (slow += f.dt) > 0.1f) slow = 0, setTick(options.on && openAt(timeNow()), 0);
    if (!f.host || !vault.loaded) return;
    inWorldFor += f.dt;
    int now = timeNow();
    bool isOpen = options.on && openAt(now), playing = ring.stage != Stage::Idle;
    float away = awayFrom(feet(f));
    nearby = away < (nearby ? wentAway : cameNear);
    giveBack();
    if (isOpen) newNight(board, nightOf(dayNow(), now), dice);
    crowdTick(f, vault.ready() && ((isOpen && nearby) || playing), greeting());
    play(f);
    payUp();
    obey(f);
    openCard(f);
    if (open && (away > 12 || !crowdHere() || playing)) open = false;
    if ((slow += f.dt) > 0.1f) slow = 0, setTick(isOpen || playing, now), show(f, isOpen);
}

void act(const std::string& line) {
    std::lock_guard g(lock);
    actions.push_back(line);
}
bool underway() { return ring.stage != Stage::Idle; }
static bool covers() { return open; }
void close() { open = false; }

static void curtain() {
    if (moving <= 0 && !demoOnly) return;
    float m = moving, dark = m <= 0 ? 0 : m > 2.1f ? (2.6f - m) * 2 : m < 0.9f ? m / 0.9f : 1;
    ImVec2 size = ImGui::GetIO().DisplaySize;
    if (dark > 0) ImGui::GetBackgroundDrawList()->AddRectFilled({0, 0}, size, ui::tone(0, std::min(1.f, dark)));
}

static void draw() {
    static float shown;
    float dt = ImGui::GetIO().DeltaTime;
    shown += ((open ? 1.f : 0.f) - shown) * std::min(1.f, dt * 13);
    if (!open && shown < 0.01f) shown = 0;
    View v;
    std::pair<std::string, std::string> words;
    float left = 0;
    {
        std::lock_guard g(lock);
        v = shared, words = note, left = noteTime = std::max(0.f, noteTime - dt);
    }
    ui::G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    curtain();
    if (v.ring.stage != Stage::Idle) hud(v);
    if (left > 0 && !words.first.empty()) banner(words.first, words.second, std::min(1.f, left * 2));
    if (shown > 0) panel(v, shown);
}

static void settings() {
    bool on = options.on;
    if (ui::gameTick("Fight nights", on)) options.on = on, dirty = true;
    ui::hintText("At the basketball court in Northtown, 7 pm to 3 am. Talk to Marv. Fists only, and nothing you carry is lost. The host fights and bets, friends can watch.");
}

static void demo() {
    static bool begun;
    if (std::exchange(begun, true)) return;
    char text[16] = "";
    GetEnvironmentVariableA("LEET_FIGHTS", text, sizeof text);
    demoOnly = *text;
    if (!demoOnly) return;
    View v;
    v.board.beaten = 2, v.board.night = 3, v.board.fought = 1, v.board.won = 4, v.board.lost = 1, v.board.card = {2, 4, 0.26f};
    v.cash = 1240, v.health = 88, v.host = v.ready = v.open = v.people = true;
    std::string mode = text;
    if (mode == "bout") v.ring = {Stage::Fighting, Kind::Mine, 21, 0, 0}, v.bout.kind = Kind::Mine, v.bout.a = 2, v.health = 46, v.left = 0.62f;
    else if (mode == "count") v.ring = {Stage::Count, Kind::Theirs, 1, 0, 2}, v.bout.kind = Kind::Theirs, v.bout.a = 2, v.bout.b = 4, v.left = v.right = 1;
    else open = true;
    std::lock_guard g(lock);
    if (mode == "won") note = {"You beat Doyle", "+$350. Next up is Bruna"}, noteTime = 60, open = false;
    shared = std::move(v);
}
}

extern const Module fightsModule;
const Module fightsModule = {.name = "Fight nights", .load = fights::load, .save = fights::save, .enter = fights::enter, .tick = fights::tick, .leave = fights::leave, .draw = fights::draw, .settings = fights::settings, .covers = fights::covers, .close = fights::close, .demo = fights::demo};
