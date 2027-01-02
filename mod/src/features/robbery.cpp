#include "game_prompt.hpp"
#include "safes.hpp"
#include "tills.hpp"
#include "coins.hpp"
#include "robbery.hpp"
#include "hand_work.hpp"
#include "doorburst.hpp"
#include "work_lines.hpp"
#include "boots.hpp"
#include "cardoors.hpp"
#include "cartheft.hpp"
#include "insides_core.hpp"
#include <cstring>
#include "breakin.hpp"
#include "camera_cast.hpp"
#include "crime.hpp"
#include "glass_break.hpp"
#include "il2cpp.hpp"
#include "inventory.hpp"
#include "loot_world.hpp"
#include "market_core.hpp"
#include "moves.hpp"
#include "servers.hpp"
#include "style.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <random>
#include <sstream>

namespace robbery {
namespace fs = std::filesystem;
Options options;

static std::mutex lock;
static View& shared = *new View;
static std::vector<std::string>& actions = *new std::vector<std::string>;
std::atomic<bool> nativePrompt{false};
static std::atomic<bool> open{false}, picking{false}, openable{false}, dirty{false}, demoOnly{false};
static std::atomic<int> sounding{0};

struct Aim { int shop = -1; DWORD at = 0; };
struct Play {
    Board board;
    Memory memory;
    Flags flags;
    std::map<uint64_t, Aim> aims, holds;
    std::vector<Place> places, felt;
    panes::Target pane;
    float lookIn = 0;
    Sight seen;
    std::vector<Said> said;
    std::map<int, bool> raised;
    Prompt prompt;
    Job job;
    Spot jobAt;
    breakin::Way way = breakin::Way::None;
    float gathered = 0, waited = 0, shareIn = 0;
    struct { bool on = false, loud = false, let = false; int key = 0; float time = 0; } bench;
    struct { bool on = false, scoop = false, let = false; int key = 0; float share = 0; } loot;
    struct { bool on = false, let = false, done = false, click = false; Prompt what; loot::Pull pull; float taken = 0, time = 0; cardoor::boots::Load load; breakin::Job job; } pull;
    struct { bool on = false, let = false; int shop = -1, key = 0; float share = 0; } grab;
    struct { bool on = false, let = false; int key = 0; float share = 0; } jar;
    std::vector<int> forcedRooms;
    struct { handwork::Session work; Prompt what; } hand;
    std::map<int, bench::Bench> cuts;
    std::map<int, float> emptied;
    std::map<int, int> cracked;
    float picked = 0;
    int aimed = -1, held = 0;
    DWORD aimSent = 0, heldSent = 0;
    bool in = false, host = false, loaded = false, storable = false, working = false, tools = false, low = false, soft = false;
    Spot begunAt;
    int slipped = 0;
};
static Play& play = *new Play;

static fs::path optionFile() { return fs::path(gameDir()) / L"leet-robbery.ini"; }
static fs::path bookFile() { return fs::path(gameDir()) / L"leet-robbery-worlds.ini"; }

static void load() {
    declareItems();
    std::ifstream f(optionFile());
    for (std::string line; std::getline(f, line);) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq);
        int v = std::atoi(line.c_str() + eq + 1);
        if (key == "tills") options.tills = v != 0;
        if (key == "breaks") options.breaks = v != 0;
        if (key == "heists") options.heists = v != 0;
        if (key == "cars") options.cars = v != 0;
        if (key == "homes") options.homes = v != 0;
        if (key == "key" && v > 6 && v < 256) options.key = v;
    }
}
static void save() {
    std::ofstream f(optionFile());
    f << "tills=" << options.tills << "\nbreaks=" << options.breaks << "\nheists=" << options.heists << "\ncars=" << options.cars << "\nhomes=" << options.homes << "\nkey=" << options.key << '\n';
}

static int dice(int n) {
    static std::mt19937 rng(std::random_device{}());
    return n > 0 ? int(rng() % n) : 0;
}
static Object* clock() { return il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager")); }
static int day() { return clock() ? il::value(il::call(clock(), "get_ElapsedDays"), 0) : 0; }
static int minute() {
    int now = clock() ? il::value(il::call(clock(), "get_CurrentTime"), 0) : 720;
    return now / 100 * 60 + now % 100;
}

static std::optional<market::Book> readBook() {
    std::error_code e;
    if (!fs::exists(bookFile(), e)) return e ? std::nullopt : std::optional<market::Book>(market::Book{});
    std::ifstream f(bookFile());
    if (!f) return std::nullopt;
    market::Book book = market::parse(f);
    return f.bad() ? std::nullopt : std::optional<market::Book>(std::move(book));
}
static bool writeBook(const market::Book& book) {
    auto fresh = bookFile();
    fresh += L".new";
    {
        std::ofstream f(fresh, std::ios::trunc);
        market::format(book, f);
        f.flush();
        if (!f) return false;
    }
    return MoveFileExW(fresh.c_str(), bookFile().c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

void worldOpened(const std::string& key, unsigned long long worldTime) {
    auto book = readBook();
    if (!book || !clock()) return logf("robbery: off in this world, record readable %d", book.has_value());
    play.storable = writeBook(*book);
    auto it = book->find(key);
    std::string text = it == book->end() ? "" : market::current(it->second, worldTime);
    bool known = !text.empty() && unpack(text, play.board);
    if (!known) play.board = {};
    play.loaded = true;
    logf("robbery: %s, %d bags of hot money", known ? "record read" : "new record", (int)play.board.hoards.size());
}

void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime) {
    if (!play.loaded) return;
    auto book = readBook();
    play.storable = false;
    if (!book) return logf("robbery: record could not be read before the save");
    market::Saved& mine = (*book)[key];
    if (mine.stamp) mine.kept = std::string(market::current(mine, worldTime));
    mine.fresh = pack(play.board, true), mine.stamp = stamp;
    play.storable = writeBook(*book);
    if (!play.storable) logf("robbery: record could not be written");
}

void afterSave(const std::string& key, unsigned long long worldTime) {
    auto book = readBook();
    if (!book) return;
    auto it = book->find(key);
    if (it == book->end() || !it->second.stamp || worldTime < it->second.stamp) return;
    it->second = {it->second.fresh, "", 0};
    writeBook(*book);
}

constexpr int wallet = -2;
static void receivePay(const std::string& text) {
    std::istringstream in(text);
    unsigned long long who = 0;
    int amount = 0;
    if (!(in >> who >> amount) || who != play.seen.me.who || amount > 1000000) return;
    if (!pocket(amount)) logf("robbery: %d could not go into the wallet", amount);
}
static void say(const Said& s) {
    if (s.shop == wallet) return receivePay(s.text);
    if (s.shop >= 0) speak(s.shop, s.text);
    else weapons::say(s.text);
}
static void tell(int shop, const std::string& text) {
    play.said.push_back({text, shop});
    if (play.said.size() > 6) play.said.erase(play.said.begin());
    play.shareIn = 0;
    say({text, shop});
}

static Deed deeds(const Frame& f) {
    static constexpr crime::Kind kinds[] = {crime::Kind::Robbery, crime::Kind::Burglary, crime::Kind::Heist};
    Deed d;
    d.cash = [&f](int amount, Spot at) { return putCash(f, amount, at); };
    d.pay = [](int amount, uint64_t who) {
        if (who == play.seen.me.who) return pocket(amount);
        if (amount <= 0 || !who) return false;
        play.said.push_back({std::to_string(who) + " " + std::to_string(amount), wallet});
        if (play.said.size() > 6) play.said.erase(play.said.begin());
        play.shareIn = 0;
        return true;
    };
    d.goods = [](int shop, Spot at) { return putGoods(shop, at, dice(1000)); };
    d.speak = [](int shop, const std::string& line) { tell(shop, line); };
    d.note = [](const std::string& text) { tell(-1, text); };
    d.dice = dice;
    d.keys = loot::takeKeys, d.driver = loot::answer;
    d.call = [](const Report& r) {
        for (uint64_t who : r.crew) crime::report({kinds[(int)r.kind], {r.at.x, r.at.y, r.at.z}, r.stars, r.delay, r.seen, who});
        tell(-1, "The police are on their way.");
        logf("robbery: police called, kind %d", (int)r.kind);
    };
    return d;
}

static World worldNow(const Sight& s) {
    World w;
    w.day = day(), w.minute = minute(), w.stars = 0;
    w.clerk = s.clerk, w.closed = s.closed;
    for (int i = 0; i < (int)shops.size(); i++) w.gone.push_back(breakin::glassGone(breakin::frontOf(i, -1)));
    w.tills = options.tills, w.breaks = options.breaks, w.heists = options.heists, w.cars = options.cars, w.homes = options.homes;
    w.people = everyone();
    w.places = loot::places(w.people), w.witness = loot::witnessed;
    play.places = w.places;
    for (auto& p : w.people) {
        if (p.who == s.me.who) {
            p.aim = s.aim, p.hold = play.held;
            continue;
        }
        if (auto h = play.holds.find(p.who); h != play.holds.end() && GetTickCount() - h->second.at < 4000) p.hold = h->second.shop;
        if (auto a = play.aims.find(p.who); a != play.aims.end() && GetTickCount() - a->second.at < 4000) p.aim = a->second.shop;
    }
    return w;
}

static void raise() {
    std::map<int, bool> now;
    for (auto& s : play.board.scenes)
        if (s.kind == Kind::Till) now[s.shop] = s.stage != Empty;
    for (auto& [shop, up] : play.raised)
        if (up && !now.count(shop)) hands(shop, false);
    for (auto& [shop, up] : now)
        if (auto old = play.raised.find(shop); old == play.raised.end() || old->second != up) hands(shop, up);
    play.raised = now;
}

static void perform(const std::string& line, uint64_t who, const World& w, const Deed& d) {
    std::istringstream s(line);
    std::string verb;
    int n = 0;
    s >> verb >> n;
    if (verb == "aim") return void(play.aims[who] = {n >= 0 && n < (int)shops.size() ? n : -1, GetTickCount()});
    if (verb == "hold") return void(play.holds[who] = {n, GetTickCount()});
    if (act(play.board, play.memory, w, who, verb, n, d) || locks::act(play.board, w, who, verb, n, d)) logf("robbery: %s %d", verb.c_str(), n);
}

static std::vector<std::string> taken() {
    std::lock_guard g(lock);
    return std::exchange(actions, {});
}

static bool safeKey(int n) {
    const insides::Take* t = insides::takeOf(n);
    return t && !std::strcmp(t->goods->kind, "safe") && safes::of(n);
}
static const tills::Till* tillFor(const std::string& verb, int n) {
    if (verb == "till") return tills::of(n, 0);
    const insides::Take* t = verb == "take" ? insides::takeOf(n) : nullptr;
    return t && !std::strcmp(t->goods->kind, "till") ? tills::of(-1, n) : nullptr;
}
static const coins::Pot* potFor(const std::string& verb, int n) { return verb == "take" ? coins::of(n) : nullptr; }
static int tillMark(const tills::Till& t) { return t.key ? t.key : -1 - t.shop; }
static bool crackedOpen(int n) {
    auto it = play.cracked.find(n);
    return it != play.cracked.end() && it->second == day();
}
static bool handsOn(const std::string& line) {
    std::istringstream words(line);
    std::string verb;
    int which = 0;
    words >> verb >> which;
    if (const tills::Till* t = tillFor(verb, which)) {
        if (play.emptied.erase(tillMark(*t))) return false;
        play.grab = {true, false, t->shop, t->key, 0};
        return true;
    }
    if (potFor(verb, which)) {
        if (play.emptied.erase(which)) return false;
        play.jar = {true, false, which, 0};
        return true;
    }
    if (line.rfind("take ", 0) != 0) return false;
    int n = std::atoi(line.c_str() + 5);
    if (!safeKey(n) || play.emptied.count(n)) return play.emptied.erase(n), false;
    play.loot = {true, crackedOpen(n), false, n, 0};
    return true;
}

static void hostTick(const Frame& f, const Sight& s, float dt) {
    if (!play.loaded || !play.storable || inv::saving()) return;
    play.flags = {options.tills, options.breaks, options.heists, options.cars, options.homes};
    World w = worldNow(s);
    Deed d = deeds(f);
    size_t before = play.board.scenes.size();
    for (auto& [who, line] : requests()) perform(line, who, w, d);
    for (auto& line : taken())
        if (!handsOn(line)) perform(line, s.me.who, w, d);
    advance(play.board, play.memory, w, std::min(dt, 0.3f), d);
    if (before != play.board.scenes.size()) logf("robbery: %d running", (int)play.board.scenes.size());
    raise();
    if ((play.shareIn -= dt) > 0) return;
    play.shareIn = 0.5f;
    std::string flags = std::to_string(play.flags.tills + play.flags.breaks * 2 + play.flags.heists * 4 + play.flags.cars * 8 + play.flags.homes * 16);
    share(flags + "~" + pack(play.board, false), play.said);
}

static void guestTick(const Sight& s) {
    if (s.aim != play.aimed || (s.aim >= 0 && GetTickCount() - play.aimSent > 1500)) request("aim " + std::to_string(s.aim)), play.aimSent = GetTickCount();
    play.aimed = s.aim;
    if (play.held && GetTickCount() - play.heldSent > 1500) request("hold " + std::to_string(play.held)), play.heldSent = GetTickCount();
    if (!play.held && play.heldSent) request("hold 0"), play.heldSent = 0;
    for (auto& line : taken())
        if (!handsOn(line)) request(line);
    std::string text;
    std::vector<Said> said;
    bool fresh = receive(text, said);
    for (auto& line : said) say(line);
    if (!fresh) return;
    auto cut = text.find('~');
    int bits = std::atoi(text.c_str());
    play.loaded = cut != std::string::npos && unpack(text.substr(cut + 1), play.board);
    play.flags = {(bits & 1) != 0, (bits & 2) != 0, (bits & 4) != 0, (bits & 8) != 0, (bits & 16) != 0};
}

static Spot lockOf(int shop, int home, Spot door) {
    const breakin::Front* front = breakin::frontOf(shop, home);
    return front ? Spot{front->lock.x, door.y, front->lock.z} : door;
}

static Prompt tillPrompt(int shop, int key, int stage) {
    const tills::Till* t = tills::of(shop, key);
    if (t && !tills::inFront(*t, moves::feetNow())) return stage == Empty ? Prompt{} : Prompt{"The drawer opens on the other side", "", 0};
    return {stage == Empty ? "Grab it yourself" : "Empty the till", key ? "take" : "till", key ? key : shop};
}

static Prompt takePrompt(int key) {
    const insides::Goods* goods = insides::takeOf(key)->goods;
    if (!std::strcmp(goods->kind, "till")) return tillPrompt(-1, key, -1);
    const coins::Pot* pot = coins::of(key);
    if (!pot) return {goods->text, "take", key};
    if (!coins::inFront(*pot, moves::feetNow())) return {"You can only reach it from the other side", "", 0};
    return {coins::textOf(pot->style), "take", key};
}

static loot::Stance stanceOf(const Sight& s) {
    const Prompt& p = play.prompt;
    return {play.low, open || picking || play.bench.on || play.loot.on || play.grab.on || play.jar.on || (p.held > 0 && !p.verb.empty()), (s.kit & (locks::Picks | locks::Smith)) != 0, night(minute()), s.toolInHand};
}

static Prompt offered(const Frame& f, const Sight& s) {
    use::V from = camera::vec(camera::transformOf(f.camera), "get_position"), look = use::turn(camera::quat(camera::transformOf(f.camera), "get_rotation"), {0, 0, 1});
    Spot eye{from.x, from.y, from.z}, way{look.x, look.y, look.z};
    const Board& b = play.board;
    Prompt p;
    int today = day();
    if (s.me.down) return p;
    for (int i = 0; i < (int)shops.size() && play.flags.breaks; i++) {
        const Scene* now = sceneAt(b, i);
        if (now && now->kind == Kind::Till && now->stage == Empty && now->till > 0 && touch::faces(eye, way, shops[i].till, touch::thing)) return tillPrompt(i, 0, now->stage);
        if (!s.closed[i] || (now && now->kind != Kind::Break) || (!now && !rested(b, i, today))) continue;
        bool inside = insideOf(s.me.at) == i;
        if (!inside && within(s.me.at, shops[i].door, 2.2f) && touch::faces(eye, way, lockOf(i, -1, shops[i].door), touch::door) && !(now && now->forced)) {
            breakin::Chance chance = breakin::lookAt(breakin::frontOf(i, -1), f).chance;
            if (chance == breakin::Chance::Now) return {"Reach in and unlock", "reach", i};
            std::string text = s.tools ? "Work the lock" : "Force the door";
            return {text, s.tools ? "pry" : "door", i};
        }
        if (inside && touch::faces(eye, way, shops[i].till, touch::thing) && (!now || now->till > 0)) return tillPrompt(i, 0, -1);
        if (inside && shops[i].kind != Shop::None && touch::faces(eye, way, shops[i].extra, touch::thing) && (!now || now->extra > 0)) return {shops[i].kind == Shop::Safe ? "Crack the safe" : "Take something", "extra", i};
    }
    if (int key = play.flags.homes ? insides::aimed(b.loot, eye, way, today, minute()) : 0) return takePrompt(key);
    if (const Scene* job = heistNow(b); job && job->stage == Bagging && job->bags < mostBags && touch::faces(eye, way, cabinet, touch::thing)) return {"Fill the bag", "bag", 0};
    if (!within(s.me.at, pharmacy, 2.2f)) {
        World w;
        w.day = today, w.minute = minute(), w.cars = play.flags.cars, w.homes = play.flags.homes, w.places = play.places;
        std::erase_if(w.places, [&](const Place& p) { return p.kind == Target::Home && !touch::faces(eye, way, lockOf(-1, p.key, p.at), touch::door); });
        for (auto& p : w.places)
            if (p.kind == Target::Car) loot::feel(p, from, look);
        play.felt = w.places;
        for (auto& p : w.places)
            if (p.kind == Target::Home && within(s.me.at, p.at, 2.2f)) p.reach = (int)breakin::lookAt(breakin::frontOf(-1, p.key), f).chance;
        loot::Offer o = loot::offer(b, w, s.me.at, s.kit & locks::Bar, play.low, s.kit & (locks::Picks | locks::Smith) ? 1 : 0);
        bool visitor = o.verb.empty() && loot::homeAhead(s.me.at) == o.key && !loot::burglar(stanceOf(s));
        return visitor ? Prompt{} : Prompt{o.text, o.verb, o.key};
    }
    const Scene* now = heistNow(b);
    World w;
    w.day = today, w.minute = minute(), w.heists = play.flags.heists;
    if (!now && heistOpen(b, w)) return s.tools ? Prompt{"Break into the pharmacy", "heist", 0} : Prompt{"You need break-in tools for this door", "", 0};
    if (now && now->stage == Lock) return {"Work the lock", "lock", 0};
    return p;
}

static bool smashable(const Frame& f, const Sight& s) {
    if (play.prompt.verb == "smash" && play.prompt.held > 0) return play.pane.any;
    if ((play.lookIn -= f.dt) > 0) return play.pane.any;
    play.lookIn = 0.12f, play.pane = panes::aimed(1.7f);
    panes::Target& t = play.pane;
    if (!t.any || t.car) return t.any;
    for (auto& front : breakin::fronts)
        for (auto& g : front.glass)
            if (g.group == t.group && front.home >= 0) return true;
    for (float deep : {0.6f, 1.4f})
        if (int shop = insideOf({t.at.x - t.out.x * deep, t.at.y, t.at.z - t.out.z * deep}); shop >= 0 && shop < (int)s.closed.size() && s.closed[shop] && insideOf(s.me.at) != shop) return true;
    return t.any = false;
}

static bool handsOnGame() {
    Object* manager = il::singleton(il::cls("ScheduleOne.Interaction", "InteractionManager"));
    return manager && il::alive(il::call(manager, "get_HoveredInteractableObject"));
}

static Prompt chosen(const Frame& f, const Sight& s) {
    if (cartheft::busy()) return {};
    Prompt p = offered(f, s);
    bool reach = p.verb == "reach" || p.verb == "unlatch", door = reach || p.verb == "door" || p.verb == "pry" || p.verb == "pick" || p.verb == "kick";
    const breakin::Front* front = door ? p.verb == "unlatch" || p.verb == "pick" || p.verb == "kick" ? breakin::frontOf(-1, p.n) : breakin::frontOf(p.n, -1) : nullptr;
    moves::Gap gap = play.flags.breaks && !s.me.down && (door || p.verb.empty()) ? moves::windowAhead() : moves::Gap{};
    int now = insideOf(s.me.at), next = gap.any ? insideOf({gap.landing.x, gap.landing.y + 0.1f, gap.landing.z}) : -1;
    use::V eye = camera::vec(camera::transformOf(f.camera), "get_position"), look = use::turn(camera::quat(camera::transformOf(f.camera), "get_rotation"), {0, 0, 1});
    play.way = breakin::choose(door, gap.any && now != next, eye, look, front ? front->lock : eye + look, gap.at, play.way);
    if (play.way == breakin::Way::Climb) return {next >= 0 ? "Climb in" : "Climb out", "climb", 0};
    if (reach) moves::walkNotIn();
    if (!p.verb.empty() || !p.text.empty()) return p;
    return play.flags.breaks && !s.me.down && !handsOnGame() && smashable(f, s) ? Prompt{worklines::window(play.pane.car), "smash", 0} : p;
}

static const locks::Gate* gateOf(int key) {
    static std::vector<locks::Gate> all;
    if (all.empty()) all = locks::gates();
    for (auto& g : all)
        if (g.key == key) return &g;
    return nullptr;
}

static Prompt planned(Prompt p, const locks::Plan& plan) {
    p.text = plan.text, p.strong = plan.strong, p.game = plan.game;
    if (!plan.free) p.verb.clear();
    return p;
}

static cardoor::boots::Load loadOf(int key, bool trunk) {
    loot::Found in = loot::lies(play.board.loot, key, day(), trunk ? loot::Trunk : loot::Glovebox);
    return {in == loot::Found::Cash ? boot::Load::Cash : in == loot::Found::Goods ? boot::Load::Goods : boot::Load::Junk, key * 31 + day()};
}

static Prompt closable(Prompt p) {
    bool trunk = p.verb == "trunk";
    if (!trunk && p.verb != "glove") return p;
    Object* car = loot::carBy(p.n);
    auto part = trunk ? cardoor::boots::Trunk : cardoor::boots::Glove;
    if (trunk) cardoor::boots::prepare(car);
    if (cardoor::boots::shown(car, part) < 0.9f || loadOf(p.n, trunk).what != boot::Load::Junk) return p;
    return {trunk ? "Close the trunk" : "Close the glovebox", trunk ? "shuttrunk" : "shutglove", p.n};
}

static Prompt gated(Prompt p, const Sight& s) {
    bool shop = p.verb == "door" || p.verb == "pry" || p.verb == "reach", home = p.verb == "pick" || p.verb == "kick";
    const insides::Take* t = p.verb == "take" ? insides::takeOf(p.n) : nullptr;
    bool roomDoor = t && !std::strcmp(t->goods->kind, "door"), safe = t && !std::strcmp(t->goods->kind, "safe");
    int room = t ? p.n / insides::step - 1 : -1, key = shop ? locks::shutterKeys + p.n : roomDoor ? locks::shutterKeys + 100 + room : 0;
    if (key && gateOf(key) && !usedToday(key)) {
        locks::Plan plan = locks::shutterOf(s.kit);
        p.verb = plan.verb, p.n = key;
        return planned(p, plan);
    }
    if (p.verb == "extra" && shops[p.n].kind == Shop::Safe) safe = true;
    if (t && safe && crackedOpen(p.n)) return p.text = "Empty the safe", p;
    if (safe) {
        p = planned(p, locks::safeOf(s.kit, t && locks::strongHome(insides::rooms()[room].home)));
        p.grind = !p.verb.empty() && p.game == locks::Game::None;
        return p;
    }
    if ((shop && p.verb != "reach") || roomDoor) {
        p = planned(p, locks::doorOf(s.kit, shop ? locks::strongShop(p.n) : locks::strongRoom(insides::rooms()[room].place.id), roomDoor ? "take" : "door", roomDoor ? "take" : "pry"));
        if (shop && !p.verb.empty()) p.verb = p.game != locks::Game::None || s.kit & locks::Bar ? "pry" : "door";
    } else if (home) {
        locks::Plan plan = locks::doorOf(s.kit & ~locks::Bar, locks::strongHome(p.n), "kick", "pick");
        if (plan.verb == "kick") plan.text = "Kick the door in";
        p.verb = plan.verb.empty() ? p.verb : plan.verb, p = planned(p, plan);
    }
    return p;
}

static breakin::Hold holding(const Sight& s, const Prompt& p, float need) {
    breakin::Hold h;
    h.verb = p.verb, h.n = p.n, h.share = std::min(p.held, 1.f), h.seconds = need;
    bool home = p.verb == "pick" || p.verb == "kick", car = p.verb == "carforce" || p.verb == "carpry" || p.verb == "glove" || p.verb == "trunk";
    h.door = home || p.verb == "unlatch" ? loot::doorOf(p.n) : p.verb == "door" || p.verb == "reach" ? doorOf(p.n) : nullptr;
    for (auto& place : play.felt)
        if (car && place.kind == Target::Car && place.key == p.n) h.place = place.at, h.hand = place.hand, h.out = place.out, h.exact = place.touch != 0;
    if (car) h.car = loot::carBy(p.n);
    if (p.verb == "carforce" || p.verb == "carpry") h.job = cartheft::doorJob(h.car, p.verb == "carpry" ? breakin::Kind::Pry : breakin::Kind::Tug, need);
    if (const insides::Take* t = p.verb == "take" ? insides::takeOf(p.n) : nullptr) {
        h.place = h.hand = t->at, h.exact = true;
        h.out = {s.me.at.x - t->at.x, 0, s.me.at.z - t->at.z};
        if (!std::strcmp(t->goods->kind, "door")) h.verb = p.game == locks::Game::None ? "takedoor" : "takelock";
    }
    if (const locks::Gate* g = p.verb == "snip" || p.verb == "grind" ? gateOf(p.n) : nullptr) h.place = h.hand = locks::shackleOf(*g), h.out = {std::sin(g->yaw), 0, std::cos(g->yaw)}, h.exact = true;
    if (p.verb == "smash") h.place = h.hand = {play.pane.at.x, play.pane.at.y, play.pane.at.z}, h.out = {play.pane.out.x, 0, play.pane.out.z}, h.exact = true;
    if (p.verb == "glove") loot::brokenPane(p.n, s.me.at, h.body, h.site);
    return h;
}

static bool interacting(const Frame& f) {
    int interact = 10;
    return f.focused && !f.covered && !f.paused && !open && !picking && !play.bench.on && !play.loot.on && !play.pull.on && !play.hand.work.on && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 1) == 0 && il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "GetButton", {&interact}), false);
}

static bool canBench(const Prompt& p) { return (p.grind && p.verb == "take" && safeKey(p.n)) || (p.verb == "grind" && gateOf(p.n)); }

static bool key(const Frame& f, int vk) { return f.focused && (GetAsyncKeyState(vk) & 0x8000); }

static bool useDown() {
    int interact = 10;
    return il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "GetButton", {&interact}), false);
}

static void lookFree(const Frame& f, bool can) {
    if (il::alive(f.camera)) il::call(f.camera, "SetCanLook", {&can});
}

static bool startBench(const Frame& f, Prompt& p) {
    if (!canBench(p)) return false;
    bool safe = p.verb == "take";
    play.bench = {true, false, false, p.n, 0};
    bench::Bench& b = play.cuts[p.n];
    if (!b.wide) {
        bench::Sheet sheet = safes::sheetOf();
        if (!safe) sheet = {-0.09f, 0.03f, 0.46f, 0.6f, {{-locks::shackle.x, locks::shackle.y, 0.01f}}};
        b.begin(sheet, safe ? 0.02f : -locks::shackle.x + 0.02f, safe ? 0.53f : 0.56f);
    }
    b.press = b.spin = b.load = 0, b.jammed = false;
    p.held = 0, play.working = true;
    lookFree(f, false);
    logf("robbery: cutting by hand, %s %d", p.verb.c_str(), p.n);
    return true;
}

static void stopBench(const Frame& f) {
    if (std::exchange(play.bench.on, false)) lookFree(f, true), safes::marks({}, 0, 0, nullptr);
}

static bool benchTick(const Frame& f) {
    if (!play.bench.on) return false;
    int n = play.bench.key;
    bench::Bench& b = play.cuts[n];
    const safes::Safe* safe = safes::of(n);
    const locks::Gate* gate = safe ? nullptr : gateOf(n);
    use::V feet = moves::feetNow();
    bool use = useDown();
    if (!use) play.bench.let = true;
    play.bench.time += f.dt;
    bool held = (play.bench.let && use) || play.seen.me.down, far_ = safe ? use::length(safe->floor - feet) > 2.2f : gate ? std::hypot(gate->at.x - feet.x, gate->at.z - feet.z) > 2.2f : true;
    if (held || far_ || key(f, VK_ESCAPE) || !moves::free() || f.paused || f.covered || (play.bench.time > 1 && breakin::refused())) return stopBench(f), gameprompt::step(f, "", false, 0), play.working = true, false;
    Vec2 mouse = il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_MouseDelta"), Vec2{});
    float wheel = il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_MouseScrollDelta"), 0.f);
    bench::Input in;
    in.x = mouse.x * 0.0008f, in.y = mouse.y * 0.0008f, in.tilt = wheel == 0 ? 0 : wheel > 0 ? 6.f : -6.f;
    if (key(f, 'A')) in.tilt -= 70 * f.dt;
    if (key(f, 'D')) in.tilt += 70 * f.dt;
    in.trigger = play.bench.time > 0.5f && key(f, VK_LBUTTON), in.lean = key(f, VK_RBUTTON) || key(f, 'W');
    int before = b.cutThrough, drawn = b.shape;
    bool jam = b.jammed;
    b.step(in, f.dt);
    Spot at = play.seen.me.at;
    if (b.biting && !std::exchange(play.bench.loud, true)) send("racket 0");
    if (b.cutThrough > before) noise(Noise::Thud, at, 0.8f);
    if (b.jammed && !jam) noise(Noise::Rattle, at, 0.9f);
    static float drawIn;
    if (safe && ((drawIn -= f.dt) <= 0) && (drawn != b.shape || b.biting)) safes::groove(n, &b), drawIn = 0.08f;
    breakin::Hold h;
    h.verb = safe ? "safegrind" : "grind", h.n = n, h.share = std::min(0.5f, play.bench.time * 0.9f), h.seconds = 12;
    if (safe) h.job = safes::cuttingJob(*safe, b, feet.y);
    else {
        h.job = breakin::Job{}, h.job.kind = breakin::Kind::Grind;
        breakin::Doorway way = breakin::facing({gate->at.x + std::sin(gate->yaw) * locks::shackle.z, gate->at.y + locks::shackle.y, gate->at.z + std::cos(gate->yaw) * locks::shackle.z}, {std::sin(gate->yaw), 0, std::cos(gate->yaw)});
        h.job.yaw = way.yaw(), h.job.at = way.origin + way.out * breakin::gapOf(breakin::Kind::Grind), h.job.at.y = feet.y, h.job.floor = feet.y - gate->at.y - locks::shackle.y, h.job.seconds = 12;
        h.job.own = true, h.job.handX = b.x, h.job.handY = b.y - locks::shackle.y, h.job.tilt = b.tilt, h.job.press = b.press, h.job.spin = b.spin, h.job.kick = b.kick;
    }
    breakin::hold(h);
    static float markIn;
    if ((markIn -= f.dt) <= 0) {
        markIn = 0.05f;
        if (safe) safes::marks(safes::placeOf(*safe), safes::latchX, safes::front + 0.036f, &b);
        else safes::marks({{gate->at.x, gate->at.y, gate->at.z}, use::around({0, 1, 0}, gate->yaw / use::turnsToRadians)}, 0, locks::shackle.z + 0.012f, &b);
    }
    bool cut = b.open();
    gameprompt::step(f, worklines::grinder(b.jammed, b.spin, b.press, (int)b.sheet.bolts.size() - b.cutThrough, safe != nullptr), !b.jammed, (float)b.cutThrough / (float)std::max<size_t>(b.sheet.bolts.size(), 1));
    if (!cut) return true;
    stopBench(f), play.cuts.erase(n);
    send((safe ? "take " : "grind ") + std::to_string(n));
    return true;
}

static bool lootTick(const Frame& f) {
    if (!play.loot.on) return false;
    auto& l = play.loot;
    const safes::Safe* safe = safes::of(l.key);
    use::V feet = moves::feetNow();
    bool use = useDown();
    if (!use) l.let = true;
    if (!safe || (l.let && use) || use::length(safe->floor - feet) > 2.4f || !moves::free() || f.paused || play.seen.me.down) return play.working = true, l.on = false;
    breakin::Kind kind = l.scoop ? breakin::Kind::Scoop : breakin::Kind::Open;
    float need = l.scoop ? breakin::scoopTime : breakin::openTime, before = l.share;
    l.share = std::min(1.f, l.share + f.dt / need);
    breakin::Hold h;
    h.verb = l.scoop ? "safescoop" : "safeopen", h.n = l.key, h.share = l.share, h.seconds = need, h.calm = true, h.job = safes::jobAt(*safe, kind, feet.y);
    breakin::hold(h);
    Spot at = play.seen.me.at;
    if (!l.scoop && before < 0.2f && l.share >= 0.2f) noise(Noise::Turn, at, 0.8f);
    if (l.scoop)
        for (int i = 0; i < breakin::shelfCount; i++)
            if (float t = (breakin::scoopLead + breakin::scoopEach * (i + 0.9f)) / need; before < t && l.share >= t) noise(Noise::Cloth, at, 0.7f);
    gameprompt::show(f, worklines::safe(l.scoop, l.share), l.share);
    if (l.share < 1) return true;
    if (!l.scoop) return play.cracked[l.key] = day(), l.scoop = true, l.share = 0, safes::opened(l.key, true, 0), true;
    play.prompt = {}, l.on = false, play.cracked.erase(l.key), play.emptied[l.key] = 1, send("take " + std::to_string(l.key));
    return true;
}

static void stopPull(const Frame& f) {
    if (!std::exchange(play.pull.on, false)) return;
    lookFree(f, true), gameprompt::show(f, "", 0);
}

static bool seatedIn(int key) { return std::any_of(play.felt.begin(), play.felt.end(), [&](auto& p) { return p.kind == Target::Car && p.key == key && p.seated; }); }

static void endPull(const Frame& f) {
    Prompt done = play.pull.what;
    stopPull(f), play.working = true;
    send(done.verb + " " + std::to_string(done.n));
}

static bool pullPose(const Frame& f, bool seated) {
    auto& now = play.pull;
    breakin::Hold h = holding(play.seen, now.what, loot::holdOf(now.what.verb));
    bool trunk = now.what.verb == "trunk", glove = now.what.verb == "glove";
    if (trunk || (glove && !h.body)) {
        if (glove && !seated && cardoor::openness(h.car, -cardoor::driver) < 0.7f && (now.time += f.dt) < 2.5f) return gameprompt::show(f, "Opening the door", 0), false;
        if (now.job.kind == breakin::Kind::None) now.job = cardoor::boots::liftJob(h.car, trunk ? cardoor::boots::Trunk : cardoor::boots::Glove, moves::feetNow().y);
        h.job = now.job, h.calm = true;
    }
    h.job.own = h.job.kind == breakin::Kind::Tug, h.job.press = now.pull.lean;
    if (!seated) breakin::hold(h);
    return true;
}

static void grabTick(const Frame& f, Object* car, cardoor::boots::Part part, bool seated) {
    auto& now = play.pull;
    if (now.taken <= 0) {
        now.job = seated ? breakin::Job{} : cardoor::boots::fetchJob(car, part, moves::feetNow().y);
        noise(Noise::Cloth, play.seen.me.at, 0.5f);
    }
    bool byHand = now.job.kind == breakin::Kind::Fetch;
    float before = now.taken;
    now.taken = std::min(1.f, now.taken + f.dt / (byHand ? breakin::fetchTime : 0.8f));
    if (byHand) {
        breakin::Hold h;
        h.verb = "fetch", h.n = now.what.n, h.share = now.taken, h.seconds = breakin::fetchTime, h.calm = true, h.job = now.job, h.car = car;
        breakin::hold(h), cardoor::boots::carry(car, part, now.job, now.taken);
    } else cardoor::boots::toEye(car, part, now.taken);
    if (before < 0.72f && now.taken >= 0.72f) noise(Noise::Cloth, play.seen.me.at, 0.8f);
    gameprompt::show(f, "", 0);
    if (now.taken >= 1) endPull(f);
}

static void browse(const Frame& f, Object* car, cardoor::boots::Part part, bool seated) {
    auto& now = play.pull;
    bool press = key(f, VK_LBUTTON), clicked = press && !now.click, trunk = part == cardoor::boots::Trunk;
    now.click = press;
    if (now.taken > 0) return grabTick(f, car, part, seated);
    now.time += f.dt;
    boot::Load in = now.load.what;
    if (in == boot::Load::Junk) {
        gameprompt::step(f, !cardoor::boots::bare(car, part) ? "Nothing worth taking in here" : trunk ? "The trunk is empty" : "The glovebox is empty", false, 0);
        if (now.time > 2.2f) endPull(f);
        return;
    }
    gameprompt::step(f, in == boot::Load::Cash ? "Take the cash" : "Take it", true, 0);
    if (clicked && (seated || breakin::ready())) grabTick(f, car, part, seated);
}

static bool pullTick(const Frame& f) {
    auto& now = play.pull;
    if (!now.on) return false;
    bool use = useDown(), busy = now.taken > 0;
    if (!use) now.let = true;
    bool near_ = false;
    for (auto& place : play.felt) near_ |= place.kind == Target::Car && place.key == now.what.n;
    bool trunk = now.what.verb == "trunk", glove = now.what.verb == "glove", seated = glove && seatedIn(now.what.n);
    Object* car = loot::carBy(now.what.n);
    if ((now.let && use && !busy) || !near_ || !car || key(f, VK_ESCAPE) || (!seated && (!moves::free() || (!now.done && breakin::refused()))) || f.paused || f.covered) return stopPull(f), play.working = use, false;
    auto part = trunk ? cardoor::boots::Trunk : cardoor::boots::Glove;
    if (now.done) return cardoor::boots::open(car, part, 1, now.load), browse(f, car, part, seated), true;
    if (glove && !seated) loot::face(now.what.n, 1);
    if (!pullPose(f, seated)) return true;
    Vec2 mouse = il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_MouseDelta"), Vec2{});
    loot::pull(now.pull, now.what.verb, mouse.x, mouse.y, f.dt), now.what.held = now.pull.share;
    if (trunk || glove) cardoor::boots::open(car, part, now.pull.share, now.load);
    gameprompt::step(f, loot::pullLine(now.what.verb, now.pull.share).text, false, now.pull.share);
    if (now.pull.share < 1) return true;
    if (!trunk && !glove) return endPull(f), true;
    now.done = true, now.time = 0, now.click = key(f, VK_LBUTTON);
    lookFree(f, true), noise(Noise::Turn, play.seen.me.at, 0.7f);
    return true;
}

static bool startPull(const Frame& f, const Prompt& p) {
    if (!loot::byHand(p.verb) || p.game != locks::Game::None) return false;
    play.pull = {true, false, false, false, p, {}, 0, 0, {}, {}};
    if (p.verb == "trunk" || p.verb == "glove") {
        play.pull.load = loadOf(p.n, p.verb == "trunk");
        if (cardoor::boots::shown(loot::carBy(p.n), p.verb == "trunk" ? cardoor::boots::Trunk : cardoor::boots::Glove) > 0.9f) play.pull.pull.share = 1;
    }
    lookFree(f, false);
    logf("robbery: %s by hand, car %d", p.verb.c_str(), p.n);
    return true;
}

static bool tillTick(const Frame& f) {
    auto& g = play.grab;
    if (!g.on) return false;
    const tills::Till* t = tills::of(g.shop, g.key);
    use::V feet = moves::feetNow();
    bool use = useDown();
    if (!use) g.let = true;
    breakin::Job job = t ? tills::jobAt(*t, feet.y) : breakin::Job{};
    float gap = std::hypot(job.at.x - feet.x, job.at.z - feet.z);
    if (!t || (g.let && use) || gap > 1.7f || !moves::free() || f.paused || play.seen.me.down) {
        play.working = true;
        return g.on = false;
    }
    float before = g.share * breakin::tillTime;
    g.share = std::min(1.f, g.share + f.dt / breakin::tillTime);
    float now = g.share * breakin::tillTime;
    breakin::Hold h;
    h.verb = "tillgrab", h.n = tillMark(*t), h.share = g.share, h.seconds = breakin::tillTime, h.calm = true, h.job = job;
    breakin::hold(h);
    Spot at{t->base.x, t->base.y, t->base.z};
    auto passes = [&](float when) { return before < when && now >= when; };
    if (passes(0.38f)) noise(Noise::Turn, at, 0.6f);
    if (passes(0.44f)) noise(Noise::Drawer, at, 0.8f);
    for (int i = 0; i < breakin::tillCount; i++) {
        float start = breakin::tillLead + breakin::tillEach * i;
        if (passes(start + breakin::tillEach * 0.38f)) noise(breakin::slots[i].coins ? Noise::Coins : Noise::Notes, at, 0.75f);
        if (passes(start + breakin::tillEach * 0.86f)) noise(Noise::Cloth, at, 0.5f);
    }
    gameprompt::show(f, worklines::till(now), g.share);
    if (g.share < 1) return true;
    play.prompt = {}, g.on = false, play.working = true, play.emptied[tillMark(*t)] = 1;
    send(t->key ? "take " + std::to_string(t->key) : "till " + std::to_string(t->shop));
    return true;
}

static bool jarTick(const Frame& f) {
    auto& g = play.jar;
    if (!g.on) return false;
    const coins::Pot* pot = coins::of(g.key);
    use::V feet = moves::feetNow();
    bool use = useDown();
    if (!use) g.let = true;
    breakin::Job job = pot ? coins::jobAt(*pot, feet.y) : breakin::Job{};
    if (!pot || (g.let && use) || std::hypot(job.at.x - feet.x, job.at.z - feet.z) > 1.7f || !moves::free() || f.paused || play.seen.me.down) {
        play.working = true;
        return g.on = false;
    }
    g.share = std::min(1.f, g.share + f.dt / job.seconds);
    breakin::Hold h;
    h.verb = "coins", h.n = g.key, h.share = g.share, h.seconds = job.seconds, h.calm = true, h.job = job;
    breakin::hold(h);
    gameprompt::show(f, worklines::coins(pot->style, g.share * job.seconds), g.share);
    if (g.share < 1) return true;
    play.prompt = {}, g.on = false, play.working = true, play.emptied[g.key] = 1;
    send("take " + std::to_string(g.key));
    return true;
}

static void crackPose(const Frame& f) {
    if (!picking || play.job.game == locks::Game::None || play.job.verb != "take" || !safeKey(play.job.n)) return void(play.picked = 0);
    play.picked += f.dt;
    breakin::Hold h;
    use::V feet = moves::feetNow();
    h.verb = "safecrack", h.n = play.job.n, h.share = std::min(0.5f, play.picked * 0.3f), h.seconds = 12, h.calm = true;
    h.job = safes::jobAt(*safes::of(play.job.n), breakin::Kind::Crack, feet.y), h.job.dial = dialNow() * 3.6f + 0.01f;
    breakin::hold(h);
}

static bool roomDoor(const Prompt& p) {
    const insides::Take* t = p.verb == "take" ? insides::takeOf(p.n) : nullptr;
    return t && !std::strcmp(t->goods->kind, "door");
}

static bool atOnce(const Prompt& p) { return tillFor(p.verb, p.n) || potFor(p.verb, p.n) || (p.verb == "take" && crackedOpen(p.n)); }

static float timeOf(const Prompt& p) {
    const insides::Take* thing = p.verb == "take" ? insides::takeOf(p.n) : nullptr;
    if (p.game != locks::Game::None) return 0.7f;
    if (canBench(p)) return 0.25f;
    if (p.grind) return 12;
    return std::max(p.verb == "lock" ? 0.3f : thing ? thing->goods->seconds : holdOf(p.verb, p.verb == "pry"), 0.1f);
}

static bool barFor(const Prompt& p) { return p.game == locks::Game::None && (p.verb == "pry" || roomDoor(p)) && play.seen.kit & locks::Bar; }

static void finish(const Frame& f, Prompt& p) {
    if (startBench(f, p)) return;
    p.held = 0, play.working = true;
    if (p.verb == "climb") return moves::climbIn();
    if (p.verb == "smash") return play.lookIn = 0, void(panes::smash(play.pane.at));
    if (p.verb == "lock") return play.job = Job{play.job.id, 0, locks::Game::None, false, {}}, void(picking = true);
    if (p.verb == "heist") picking = true;
    if (p.game != locks::Game::None) {
        play.job = {play.job.id + 1, p.n, p.game, p.strong, p.verb}, play.jobAt = play.seen.me.at, play.soft = true;
        picking = true;
        return;
    }
    play.soft = p.verb == "unlatch";
    if (p.grind) send("racket 0");
    send((p.verb == "pry" && barFor(p) ? "lever" : p.verb) + " " + std::to_string(p.n));
}

static bool wasHit(const Frame& f, bool fresh) {
    static float last = 0;
    Object* health = il::alive(f.player) ? il::get<Object*>(f.player, "Health", nullptr) : nullptr;
    float now = il::alive(health) ? il::value(il::call(health, "get_CurrentHealth"), 0.f) : 0, before = std::exchange(last, now);
    return !fresh && now < before - 0.5f;
}

static void startHand(const Frame& f, Prompt& p) {
    handwork::Move how = handwork::moveOf({p.verb, roomDoor(p), barFor(p), p.game != locks::Game::None || canBench(p) || p.grind});
    breakin::Kind kind = p.verb == "kick" ? breakin::Kind::Kick : how == handwork::Move::Throw ? breakin::Kind::Ram : breakin::Kind::None;
    play.hand.what = p, play.hand.work.begin(how, kind, timeOf(p), (unsigned)dice(62800));
    play.begunAt = play.seen.me.at, p.held = 0.001f, wasHit(f, true);
    if (play.hand.work.holdsLook()) lookFree(f, false);
    logf("robbery: %s by hand", p.verb.c_str());
}

static void handPose(const handwork::Hand& hand, const Prompt& p) {
    breakin::Hold h = holding(play.seen, p, hand.seconds);
    h.share = std::min(hand.share, 1.f), h.bar = barFor(p), h.mine = handwork::needsMouse(hand.move);
    hand.show(h.live), breakin::hold(h);
}

static void handSounds(const handwork::Hand& hand, float dt) {
    static float quietFor;
    quietFor -= dt;
    Spot at = play.seen.me.at;
    if (hand.heard & handwork::Bite) noise(Noise::Latch, at, 0.7f);
    if (hand.heard & handwork::Opened) noise(Noise::Slide, at, 0.35f);
    if (hand.heard & handwork::Touch) noise(Noise::Latch, at, 0.45f);
    if (!(hand.heard & (handwork::Scrape | handwork::Creak)) || quietFor > 0) return;
    noise(Noise::Scratch, at, hand.heard & handwork::Creak ? 0.5f : 0.3f), quietFor = 0.3f;
}

static void handLine(const Frame& f, const handwork::Hand& hand, const Prompt& p) {
    if (hand.move == handwork::Move::Swing) return void(gameprompt::show(f, "", 0));
    if (handwork::needsMouse(hand.move)) {
        handwork::Line line = hand.line();
        return gameprompt::step(f, line.text, line.click, hand.share);
    }
    bool brief = p.game != locks::Game::None || canBench(p);
    gameprompt::show(f, brief ? "" : worklines::stop(p.verb), hand.share);
}

static void givesWay(const Frame& f, const handwork::Hand& hand, const Prompt& p) {
    if (p.verb != "kick" || hand.move != handwork::Move::Throw || insides::roomOf(p.n) >= 0) return;
    Object* eye = camera::transformOf(f.camera);
    use::V at = camera::vec(eye, "get_position") + use::turn(camera::quat(eye, "get_rotation"), {0, -0.3f, 0.7f});
    panes::play(panes::Noise::Splinter, {at.x, at.y, at.z}, 1, 2), moves::jolt(6, 1.2f, -3);
}

static handwork::Signs handSigns(const Frame& f) {
    const Prompt &p = play.prompt, &what = play.hand.what;
    handwork::Signs s;
    s.use = useDown(), s.inReach = within(play.seen.me.at, play.begunAt, 1.2f), s.free = moves::free() && f.focused;
    s.same = p.verb == what.verb && p.n == what.n && p.game == what.game;
    s.menu = f.paused || f.covered || open || picking || il::value(il::call(f.camera, "get_ActiveUIElementCount"), 0) > 0;
    s.hurt = play.seen.me.down || wasHit(f, false), s.escape = key(f, VK_ESCAPE), s.refused = breakin::refused();
    return s;
}

static void dropHand(const Frame& f) {
    auto& work = play.hand.work;
    if (!work.on) return;
    if (work.holdsLook()) lookFree(f, true);
    work.stop(), play.prompt.held = 0, play.working = true;
    gameprompt::step(f, "", false, 0);
}

static bool handTick(const Frame& f) {
    auto& work = play.hand.work;
    if (!work.on) return false;
    bool held = work.holdsLook();
    Vec2 mouse = held ? il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_MouseDelta"), Vec2{}) : Vec2{};
    handwork::End end = work.step(handSigns(f), {mouse.x, mouse.y, key(f, VK_LBUTTON)}, f.dt);
    if (held && !work.holdsLook()) lookFree(f, true);
    if (end == handwork::End::Stopped) {
        play.prompt.held = 0, play.working = true;
        gameprompt::step(f, "", false, 0);
        return true;
    }
    Prompt& p = play.prompt;
    p.held = std::clamp(work.hand.share, 0.001f, 1.f);
    handPose(work.hand, p), handSounds(work.hand, f.dt), handLine(f, work.hand, p);
    if (end != handwork::End::Done) return true;
    bool more = p.verb == "bag" || p.verb == "extra" || p.verb == "search";
    givesWay(f, work.hand, p), finish(f, p);
    if (more && !picking && !play.bench.on) work.again(), p.held = 0.001f;
    return true;
}

static void letGo(const Frame& f) { dropHand(f), stopPull(f), stopBench(f); }

static void holdOn(const Frame& f) {
    if (benchTick(f) || lootTick(f) || tillTick(f) || jarTick(f) || pullTick(f) || handTick(f)) return;
    crackPose(f);
    Prompt& p = play.prompt;
    bool seat = p.verb == "glove" && seatedIn(p.n);
    bool down = seat ? key(f, VK_LBUTTON) && !f.covered && !f.paused && !open && !picking : interacting(f);
    p.held = 0;
    if (!down) play.working = false;
    if (breakin::refused()) play.working = true;
    if (p.verb.empty() || !down || play.working || (!seat && !breakin::ready())) return;
    if (p.verb == "shuttrunk" || p.verb == "shutglove") return cardoor::boots::shut(loot::carBy(p.n), p.verb == "shuttrunk" ? cardoor::boots::Trunk : cardoor::boots::Glove), noise(Noise::Thud, play.seen.me.at, 0.6f), void(play.working = true);
    if (startPull(f, p)) return;
    if (atOnce(p)) return finish(f, p);
    startHand(f, p);
}

static Hud hudOf(const Sight& s) {
    Hud h;
    for (auto& now : play.board.scenes) {
        bool heist = now.kind == Kind::Heist;
        if (!heist && !within(s.me.at, shops[now.shop].till, 25)) continue;
        if (heist && now.stage != Away && !within(s.me.at, pharmacy, 25)) continue;
        h.title = heist ? "Pharmacy" : shops[now.shop].name;
        h.alarm = now.alarm, h.called = now.called;
        if (now.kind == Kind::Till) {
            h.line = now.stage == Away ? "Get out of here" : "Keep the gun on the clerk";
            h.part = now.till + now.taken > 0 ? (float)now.taken / (now.till + now.taken) : 0;
        } else if (!heist) h.line = now.till > 0 || now.extra > 0 ? "Take what you can" : "Nothing left, get out";
        else if (now.stage == Lock) h.line = "Open the lock", h.part = (float)now.pin / pins;
        else if (now.stage == Bagging) h.line = ui::money((float)now.bag) + " in the bag", h.part = (float)now.bags / mostBags;
        else h.line = "Get far away and lose the police";
        return h;
    }
    const Search* now = loot::mine(play.board.loot, s.me.at, s.me.who);
    if (!now || (now->away && !now->bag)) return h;
    bool home = now->kind == Target::Home;
    h.title = home ? "Break-in" : "Car", h.alarm = now->alarm, h.called = now->called;
    if (home && now->key >= 0 && now->key < (int)loot::homes.size()) h.title = loot::homes[now->key].name;
    if (now->away) h.line = "Get away with $" + std::to_string(now->bag) + " in valuables";
    else if (home && insides::roomOf(now->key) >= 0) h.line = "Take what you can carry";
    else if (home) h.line = "Search the rooms, the longer the riskier", h.part = (float)now->found / loot::searches;
    else h.line = now->left & loot::Parts && !(now->left & loot::Bare) ? "Take what you can" : "Nothing left";
    return h;
}

bool quietly() { return play.soft; }

bool breakingInto(int room) {
    const Prompt& p = play.prompt;
    if (p.text.empty() || room < 0 || room >= (int)insides::rooms().size()) return false;
    if (p.n == locks::shutterKeys + 100 + room) return true;
    if (p.verb == "pick" || p.verb == "kick" || p.verb == "unlatch") return insides::rooms()[room].home == p.n;
    const insides::Take* t = insides::takeOf(p.n);
    return t && p.n / insides::step - 1 == room && !std::strcmp(t->goods->kind, "door");
}

bool insideForced(int room) {
    const Scene* job = heistNow(play.board);
    if (job && job->stage != Lock && room >= 0 && room < (int)insides::rooms().size() && insides::rooms()[room].place.id == "pharmacy") return true;
    return insides::forced(play.board.loot, room, day());
}

static void burstRooms() {
    auto& was = play.forcedRooms;
    was.resize(insides::rooms().size(), -1);
    for (size_t i = 0; i < was.size(); i++) {
        auto& room = insides::rooms()[i];
        int before = std::exchange(was[i], insideForced((int)i));
        if (before || !was[i] || room.leaves.empty() || room.leaves[0].paint.empty()) continue;
        const breakin::Front* front = room.home >= 0 ? breakin::frontOf(-1, room.home) : nullptr;
        places::Spot door = places::toWorld(room.place, room.door), in = places::toWorld(room.place, room.span.at);
        use::V lock = front ? front->lock : use::V{door.x, door.y, door.z}, way = front ? -front->out : use::V{in.x - door.x, 0, in.z - door.z}, gap = lock - breakin::V{play.seen.me.at.x, play.seen.me.at.y, play.seen.me.at.z};
        float away = std::hypot(gap.x, gap.z);
        if (away < 40 && !(play.soft && away < 4)) doorburst::splinter(lock, way);
    }
}

static std::string stateOf(int shop, int today) {
    const Record& r = play.board.past[shop];
    if (sceneAt(play.board, shop)) return "Right now";
    if (rested(play.board, shop, today)) return today >= r.angry && today - r.angry < memoryDays ? "The clerk remembers you" : "Quiet";
    int left = std::max(today >= r.robbed ? robbedRest - (today - r.robbed) : 0, today >= r.broken ? brokenRest - (today - r.broken) : 0);
    return "Till is empty for " + std::to_string(left) + (left == 1 ? " day" : " days");
}

static void publish(const Sight& s) {
    View v;
    int today = day();
    v.job = play.job;
    v.known = play.loaded, v.tools = s.tools, v.prompt = play.prompt, v.hud = hudOf(s);
    if (const Scene* h = heistNow(play.board)) v.lock = h->stage == Lock, v.pin = h->pin, v.misses = h->misses;
    bool ready = today - play.board.heist >= heistRest || today < play.board.heist;
    v.rows.push_back({"Pharmacy", heistNow(play.board) ? "Right now" : ready ? "Between 22:00 and 5:00, with break-in tools" : "Watched for " + std::to_string(heistRest - (today - play.board.heist)) + " days", ready});
    for (int i = 0; i < (int)shops.size(); i++) v.rows.push_back({shops[i].name, stateOf(i, today), rested(play.board, i, today)});
    int homes = loot::homesLeft(play.board.loot, today), cars = loot::carsLeft(play.board.loot, today);
    if (play.flags.homes) v.rows.push_back({"Houses", homes ? std::to_string(homes) + " more today" : "Too many patrols today", homes > 0});
    if (play.flags.cars) v.rows.push_back({"Cars", cars ? std::to_string(cars) + " more today" : "Too many patrols today", cars > 0});
    for (auto& h : play.board.hoards) v.bags.push_back({h.id, h.amount, readyIn(h, today)});
    std::lock_guard g(lock);
    shared = std::move(v);
}

static void watchLock(const Sight& s) {
    if (play.job.game != locks::Game::None) {
        if (!picking) play.job.game = locks::Game::None;
        else if (s.me.down || !within(s.me.at, play.jobAt, 2.5f)) picking = false;
        return;
    }
    const Scene* now = heistNow(play.board);
    bool there = within(s.me.at, pharmacy, 3) && !s.me.down;
    play.waited = now && now->stage == Lock ? 0 : play.waited + 0.1f;
    if (picking && (!there || play.waited > 2)) picking = false;
    if (!picking) play.waited = 0;
}

static void enter(const Frame& f) {
    play = {};
    play.host = f.host, play.in = true;
    open = picking = false;
}

static void leave() {
    for (auto& [shop, up] : play.raised)
        if (up) hands(shop, false);
    if (play.pull.on || play.bench.on || play.hand.work.on) {
        Object* view = il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerCamera"));
        bool can = true;
        if (il::alive(view)) il::call(view, "SetCanLook", {&can});
    }
    gameprompt::clear();
    doorburst::clear(), breakin::clear(), clearWorld(), loot::clear(), clearShare(), quiet();
    play = {};
    open = picking = openable = false;
    std::lock_guard g(lock);
    actions.clear();
    shared = {};
}

static void menu() {
    static DWORD last;
    if (GetTickCount() - last < 200) return;
    last = GetTickCount();
    registerItems();
}

static void hushDoors(const Sight& s, const Prompt& next) {
    loot::Stance stance = stanceOf(s);
    bool atHome = next.verb == "pick" || next.verb == "kick" || next.verb == "unlatch" || next.verb == "search", any = play.loaded && !s.me.down;
    loot::holdDoor(any && play.flags.homes ? loot::hushedHome(play.board.loot, s.me.at, day(), stance, atHome ? next.n : -1) : -1);
    quietDoor(any && within(s.me.at, pharmacy, 4) && (loot::burglar(stance) || !next.text.empty() || heistNow(play.board)));
    quietShop(any && play.flags.breaks ? hushedShop(play.board, s.me.at, s.closed, day()) : -1);
}

static void tick(const Frame& f) {
    static float items;
    if (dirty.exchange(false)) save();
    if (!play.in) return;
    if (!il::alive(f.player) || !il::alive(f.camera)) return letGo(f);
    if (f.host != play.host) leave(), enter(f);
    if ((items += f.dt) > 0.5f) items = 0, registerItems();
    if (il::value(il::callStatic(il::cls("UnityEngine", "Time"), "get_timeScale"), 1.f) == 0) return letGo(f);
    openable = !open && !picking && !f.covered && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 1) == 0 && !il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_IsTyping"), true);
    burstDoors(play.board), burstRooms(), holdDoors(play.board, play.host), doorburst::tick(f);
    if (int kind = sounding.exchange(0)) noise(kind == 1 ? Noise::Turn : Noise::Rattle, play.seen.me.at, 0.6f);
    holdOn(f);
    breakin::tick(f);
    if (!play.bench.on && !play.loot.on && !play.grab.on && !play.jar.on && !play.pull.on && !play.hand.work.on) {
        const Prompt& p = play.prompt;
        bool quiet_ = open || picking || f.covered || il::value(il::call(f.camera, "get_ActiveUIElementCount"), 0) > 0;
        bool seat = p.verb == "glove" && seatedIn(p.n), hint = !p.text.empty() && p.verb.empty();
        if (!quiet_ && (seat || hint)) gameprompt::step(f, p.text, seat, 0), nativePrompt = true;
        else if (!cartheft::busy()) nativePrompt = gameprompt::show(f, quiet_ ? "" : p.text, 0);
    }
    if ((play.gathered += f.dt) < 0.1f) return;
    float dt = std::exchange(play.gathered, 0.f);
    Sight s = look(f, play.board, play.flags, day());
    play.seen = s;
    loot::doors(play.board.loot, s.me.at);
    play.tools = s.tools, play.low = loot::crouched(f);
    if (!play.host) play.places = loot::places({s.me});
    play.held = play.flags.cars && !s.me.down && il::alive(f.gun) ? loot::driverAimedAt(f, play.places) : 0;
    if (play.host) hostTick(f, s, dt);
    else guestTick(s);
    Prompt next = play.loaded ? gated(closable(chosen(f, s)), s) : Prompt{};
    const Prompt& now = play.prompt;
    bool other = next.verb != now.verb || next.n != now.n;
    if (other && now.held > 0 && !now.verb.empty() && within(s.me.at, play.begunAt, 0.8f) && (next.verb.empty() ? play.slipped++ < 4 : next.verb == "smash" || next.verb == "climb")) next = now;
    else play.slipped = 0;
    if (next.verb == play.prompt.verb && next.n == play.prompt.n) next.held = play.prompt.held;
    play.prompt = next;
    hushDoors(s, next);
    watchLock(s);
    listen(play.board, dt);
    publish(s);
}

void send(const std::string& line) {
    std::lock_guard g(lock);
    if (actions.size() < 16) actions.push_back(line);
}

static bool covers() { return open || picking; }
void close() { open = picking = false; }
void gameOver() { picking = false; }
void gameSound(int kind) { sounding = kind; }
Now current() {
    const Prompt& p = play.prompt;
    return {play.loaded && play.in, (p.held > 0 && !p.verb.empty()) || picking, p.held > 0 && (p.verb == "grind" || p.grind), play.loaded ? day() : 0};
}
bool barInBag() { return play.loaded && (play.seen.kit & locks::Bar); }
bool safeFull(int key) { return play.loaded && key && insides::rested(play.board.loot, key, day()); }
Drawer drawerOf(int shop, int key) {
    if (shop < 0) return {false, !key || !play.loaded || safeFull(key) ? 1.f : 0.f};
    const Scene* s = play.loaded ? sceneAt(play.board, shop) : nullptr;
    if (!s) return {};
    float left = s->till > 0 ? (float)s->till / (s->till + s->taken) : 0;
    return {s->kind == Kind::Till ? s->stage != Shock : s->till <= 0, left};
}
bool usedToday(int key) { return locks::doneToday(play.board.loot, key, day()); }
bool shopClosed(int shop) { return shop >= 0 && shop < (int)play.seen.closed.size() && play.seen.closed[shop]; }
static bool pressed(int vk) {
    if (vk != options.key || !(openable || demoOnly) || open) return false;
    return open = true;
}

static void draw() {
    static float shown, turning;
    float step = std::min(1.f, ImGui::GetIO().DeltaTime * 13);
    auto ease = [&](float& t, bool on) { t += ((on ? 1.f : 0.f) - t) * step, t = !on && t < 0.01f ? 0 : t; };
    ease(shown, open), ease(turning, picking);
    View v;
    {
        std::lock_guard g(lock);
        v = shared;
    }
    ui::G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    if (!open && !picking) hud(v.hud, v.prompt);
    static Job last;
    if (picking) last = v.job;
    if (turning > 0 && last.game != locks::Game::None) pickGame(last, turning);
    else if (turning > 0) lockGame(v, turning);
    if (shown > 0) panel(v, shown);
}

static void settings() {
    bool a = options.tills, b = options.breaks, c = options.heists, cars = options.cars, homes = options.homes, hadCars = cars, hadHomes = homes;
    int key = options.key;
    optionRows();
    loot::rows(cars, homes);
    options.cars = cars, options.homes = homes;
    if (cars != hadCars || homes != hadHomes || key != options.key || a != options.tills || b != options.breaks || c != options.heists) dirty = true;
}

static void demo() {
    static bool begun;
    static View v;
    if (!begun) {
        begun = true;
        char text[16] = "";
        GetEnvironmentVariableA("LEET_ROBBERY", text, sizeof text);
        std::string way = text;
        demoOnly = !way.empty();
        v.known = v.tools = true;
        v.rows = {{"Pharmacy", "Between 22:00 and 5:00, with break-in tools", true}};
        for (size_t i = 0; i < shops.size(); i++) v.rows.push_back({shops[i].name, i == 1 ? "Till is empty for 3 days" : i == 5 ? "The clerk remembers you" : "Quiet", i != 1});
        v.bags = {{4, 3850, 3}, {2, 2410, 0}};
        if (way == "till") v.hud = {"Handy Hank's", "Keep the gun on the clerk", 14, 0.4f, false};
        if (way == "bag") v.hud = {"Pharmacy", "$1370 in the bag", 21, 0.33f, false}, v.prompt = {"Fill the bag", "bag", 0, 0.6f};
        if (way == "lock") v.lock = true, picking = true;
        if (way == "list") open = true;
        if (way == "pins" || way == "dial") v.job = {1, 0, way == "pins" ? locks::Game::Pins : locks::Game::Dial, false, "pry"}, picking = true;
    }
    if (!demoOnly) return;
    for (auto& line : taken()) {
        if (line.rfind("pin", 0) == 0 && ++v.pin == pins) picking = v.lock = false;
        if (line.rfind("miss", 0) == 0) v.misses++, v.pin = std::max(0, v.pin - 1);
        if (line.rfind("open", 0) == 0 || line.rfind("fence", 0) == 0) std::erase_if(v.bags, [&](auto& b) { return b.id == std::atoi(line.c_str() + line.find(' ')); });
    }
    std::lock_guard g(lock);
    shared = v;
}
}

extern const Module robberyModule;
const Module robberyModule{.name = "Robberies", .load = robbery::load, .save = robbery::save, .menu = robbery::menu, .enter = robbery::enter, .tick = robbery::tick, .leave = robbery::leave, .draw = robbery::draw, .settings = robbery::settings, .covers = robbery::covers, .close = robbery::close, .key = robbery::pressed, .demo = robbery::demo};
