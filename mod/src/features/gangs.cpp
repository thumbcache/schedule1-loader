#include "gangs.hpp"
#include "il2cpp.hpp"
#include "jobs.hpp"
#include "market_core.hpp"
#include "servers.hpp"
#include "style.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <random>
#include <sstream>
#include <utility>

namespace gangs {
namespace fs = std::filesystem;
Options options;

static std::mutex lock;
static View& shared = *new View;
static std::vector<std::string>& actions = *new std::vector<std::string>;
static std::atomic<bool> open{false}, openable{false}, dirty{false};

static Board& board = *new Board;
static Battle battle;
static World world;
static bool inWorld, hosting, loaded, storable, demoOnly;
static int newsSeen = -1, paysSeen = -1;

static fs::path optionFile() { return fs::path(gameDir()) / L"leet-gangs-options.ini"; }
static fs::path stateFile() { return fs::path(gameDir()) / L"leet-gangs.ini"; }

static void load() {
    std::ifstream f(optionFile());
    for (std::string line; std::getline(f, line);) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq);
        int v = std::atoi(line.c_str() + eq + 1);
        if (key == "on") options.on = v != 0;
        if (key == "map") options.map = v != 0;
        if (key == "holdups") options.holdups = v != 0;
        if (key == "chases") options.chases = v != 0;
        if (key == "rate") options.rate = std::clamp(v, 0, 2);
        if (key == "key" && v >= 0 && v < 256) options.key = v;
    }
}
static void save() {
    std::ofstream f(optionFile());
    f << "on=" << options.on << "\nmap=" << options.map << "\nholdups=" << options.holdups << "\nchases=" << options.chases << "\nrate=" << options.rate << "\nkey=" << options.key << '\n';
}

static float dice() {
    static std::mt19937 rng(std::random_device{}());
    return (rng() >> 8) / 16777216.f;
}

static std::optional<market::Book> readBook() {
    std::error_code e;
    if (!fs::exists(stateFile(), e)) return e ? std::nullopt : std::optional<market::Book>(market::Book{});
    std::ifstream f(stateFile());
    if (!f) return std::nullopt;
    market::Book book = market::parse(f);
    return f.bad() ? std::nullopt : std::optional<market::Book>(std::move(book));
}
static bool writeBook(const market::Book& book) {
    auto fresh = stateFile();
    fresh += L".new";
    {
        std::ofstream f(fresh, std::ios::trunc);
        market::format(book, f);
        f.flush();
        if (!f) return false;
    }
    std::error_code e;
    fs::rename(fresh, stateFile(), e);
    return !e;
}

void worldOpened(const std::string& key, unsigned long long worldTime) {
    auto book = readBook();
    if (!book) return logf("gangs: closed, the state file cannot be read");
    storable = writeBook(*book);
    auto it = book->find(key);
    std::string text = it == book->end() ? "" : market::current(it->second, worldTime);
    bool known = !text.empty() && unpack(text, board);
    if (!known) board = {};
    loaded = storable;
    logf("gangs: %s, you hold %d streets, %d open incidents", known ? "state read" : "new world", heldBy(board, 0), (int)board.incidents.size());
}

void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime) {
    if (!loaded) return;
    auto book = readBook();
    storable = false;
    if (!book) return logf("gangs: state could not be read before the save");
    market::Saved& mine = (*book)[key];
    if (mine.stamp) mine.kept = std::string(market::current(mine, worldTime));
    mine.fresh = pack(board), mine.stamp = stamp;
    storable = writeBook(*book);
    if (!storable) logf("gangs: state could not be written");
}

void afterSave(const std::string& key, unsigned long long worldTime) {
    auto book = loaded ? readBook() : std::nullopt;
    if (!book) return;
    auto it = book->find(key);
    if (it == book->end() || !it->second.stamp || worldTime < it->second.stamp) return;
    it->second = {it->second.fresh, "", 0};
    writeBook(*book);
}

static void makePeace(int gang, int price) {
    if (gang < 0 || gang >= crews || !board.begun || peaceful(board, gang) || saving()) return;
    if (price < priceOfPeace(board, gang) - 40 || !payCash(price)) return notify({0, crewList[gang].name, "You do not have the $" + std::to_string(price) + " on you"});
    buyPeace(board, gang);
    hush(gang);
    logf("gangs: peace bought for %d", price);
}

static void obey() {
    std::vector<std::string> now;
    {
        std::lock_guard g(lock);
        now.swap(actions);
    }
    for (auto [gang, price] : peaceAsked()) makePeace(gang, price);
    for (auto& line : now) {
        std::istringstream s(line);
        std::string verb;
        int gang = -1, price = 0;
        s >> verb >> gang >> price;
        if (verb == "peace") makePeace(gang, price);
        if (verb == "take") logf("gangs: takeover of street %d %s", gang, storable && !saving() && takeOver(board, world, gang) ? "begins" : "refused");
    }
}

static void collectAll() {
    for (auto& s : souls()) {
        if (s.down || (!s.local && !jobs::partner(s.who))) continue;
        int street = streetAt({s.at.x, s.at.y, s.at.z}, 12);
        if (street >= 0 && collect(board, street, s.who)) logf("gangs: %d picked up at %s", board.pays.back().amount, streets[street].name);
    }
}

static void robbery() {
    int street = wantsRobbery(board, world, dice);
    if (street < 0) return;
    Loss loss = takeFrom(streets[street].region);
    if (robbed(board, world, street, loss)) logf("gangs: robbery at %s", streets[street].name);
    else giveBack(loss);
}

static void hostTick(const Frame& f) {
    static float gathered;
    peopleTick(f, board, world);
    if (storable) ambushTick(f, board, world);
    obey();
    if ((gathered += f.dt) < 0.5f) return;
    gathered = 0;
    if (storable && !saving()) {
        readDeals(board);
        if (advance(board, world, dice) && board.begun) robbery();
        if (ready(world)) collectAll();
    }
    battle = battleNow();
    publish(board, battle);
}

template <class T> static std::vector<T> unseen(const std::vector<T>& all, int& seen) {
    std::vector<T> out;
    int newest = std::max(seen, 0);
    for (auto& one : all) {
        if (seen >= 0 && one.id > seen) out.push_back(one);
        newest = std::max(newest, one.id);
    }
    seen = newest;
    return out;
}

static void settleMine() {
    for (auto& n : unseen(board.news, newsSeen)) notify(n);
    for (auto& p : unseen(board.pays, paysSeen)) {
        if (p.who != jobs::me()) continue;
        game::addCash((float)p.amount);
        notify({0, "Street money", "+$" + std::to_string(p.amount)});
    }
}

static void show() {
    View v;
    v.board = board, v.battle = battle, v.scare = scareNow(), v.host = hosting, v.ready = loaded, v.waiting = !world.playable, v.cash = cashNow();
    std::copy(std::begin(world.open), std::end(world.open), v.open);
    for (auto& s : souls())
        if (s.local) v.here = streetAt({s.at.x, s.at.y, s.at.z}, 45);
    std::lock_guard g(lock);
    shared = std::move(v);
}

static void enter(const Frame& f) {
    if (!f.host || !loaded) board = {}, loaded = false;
    battle = {}, world = {};
    newsSeen = paysSeen = -1;
    hosting = f.host, inWorld = true;
}

static void leave() {
    inWorld = open = openable = loaded = storable = false;
    ambushForget(), clearPeople(), clearMap(), clearShare(), forgetWorld();
    board = {}, battle = {};
    std::lock_guard g(lock);
    actions.clear();
    shared = {};
}

static void tick(const Frame& f) {
    static float slow;
    if (dirty.exchange(false)) save();
    if (!il::alive(f.player) || !inWorld) return;
    if (f.host != hosting) ambushClear(), ambushForget(), clearPeople(), loaded = false, enter(f);
    bool typing = il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_IsTyping"), true);
    openable = !open && !typing && !f.covered && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 1) == 0;
    if ((slow += f.dt) > 0.25f) {
        slow = 0;
        meetSouls(f);
        world = lookAround(f);
        if (!hosting && receive(board, battle)) loaded = true;
        if (loaded) settleMine();
        show();
        if (loaded) showMap(board, world, options.map && (!hosting || options.on));
    }
    if (hosting && loaded) hostTick(f);
}

void act(const std::string& line) {
    std::lock_guard g(lock);
    actions.push_back(line);
}

static bool covers() { return open; }
void close() { open = false; }
static bool pressed(int vk) {
    if (vk != options.key || !(openable || demoOnly) || open) return false;
    open = true;
    return true;
}

static void draw() {
    static float shown;
    shown += ((open ? 1.f : 0.f) - shown) * std::min(1.f, ImGui::GetIO().DeltaTime * 13);
    if (!open && shown < 0.01f) shown = 0;
    View v;
    {
        std::lock_guard g(lock);
        v = shared;
    }
    ui::G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    if (v.battle.on && !open) battleBar(v.battle);
    else if (v.scare.kind && !open) scareBar(v.scare);
    if (shown > 0) list(v, shown);
}

static void settings() {
    int key = options.key, rate = options.rate;
    bool on = options.on, map = options.map, holdups = options.holdups, chases = options.chases;
    optionRows();
    if (key != options.key || rate != options.rate || on != options.on || map != options.map || holdups != options.holdups || chases != options.chases) dirty = true;
}

static void sample(View& v) {
    Board& b = v.board;
    World w;
    w.rank = 3, w.hour = 130;
    unsigned seed = 5;
    auto roll = [&] { return ((seed = seed * 1103515245 + 12345) >> 8 & 0xffff) / 65536.f; };
    advance(b, w, roll);
    for (int h = 131; h < 230; h++) w.hour = h, advance(b, w, roll);
    b.holds[0] = {.share = {72, 12, 0, 0}, .owner = 0, .pot = 64}, b.holds[1] = {.share = {58, 0, 21, 0}, .owner = 0, .pot = 12};
    b.holds[2].share[0] = 18;
    b.incidents = {{b.next++, Kind::Challenge, 1, 1, 3, 4, false, {}}, {b.next++, Kind::Robbery, 0, 9, 3, 31, false, {"benji", "Benji", 420, {{"ogkush", "baggie", 2, 6}}}}};
    b.gangs[0].heat = 46, b.gangs[2].peace = 30;
    v.host = v.ready = true, v.here = 0, v.cash = 900;
    std::fill(std::begin(v.open), std::end(v.open), true);
    v.open[5] = false;
}

static void demo() {
    static bool begun;
    if (begun) return;
    begun = true;
    char text[16] = "";
    GetEnvironmentVariableA("LEET_GANGS", text, sizeof text);
    demoOnly = *text;
    if (!demoOnly) return;
    View v;
    sample(v);
    if (std::string(text) == "fight") v.battle = {true, 1, 1, 2, 3};
    else if (std::string(text) == "holdup") v.scare = {1, 0, 320, 0.7f, 0.45f};
    else if (std::string(text) == "chase") v.scare = {2, 2, 0, 0, 0};
    else open = true;
    std::lock_guard g(lock);
    shared = std::move(v);
}
}

extern const Module gangsModule;
const Module gangsModule = {.name = "Gangs", .load = gangs::load, .save = gangs::save, .enter = gangs::enter, .tick = gangs::tick, .leave = gangs::leave, .draw = gangs::draw, .settings = gangs::settings, .covers = gangs::covers, .close = gangs::close, .key = gangs::pressed, .demo = gangs::demo};
