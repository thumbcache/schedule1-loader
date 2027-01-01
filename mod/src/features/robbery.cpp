#include "robbery.hpp"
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
    int aimed = -1, held = 0;
    DWORD aimSent = 0, heldSent = 0;
    bool in = false, host = false, loaded = false, storable = false, working = false, tools = false, low = false;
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

static void say(const Said& s) {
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

static void hostTick(const Frame& f, const Sight& s, float dt) {
    if (!play.loaded || !play.storable || inv::saving()) return;
    play.flags = {options.tills, options.breaks, options.heists, options.cars, options.homes};
    World w = worldNow(s);
    Deed d = deeds(f);
    size_t before = play.board.scenes.size();
    for (auto& [who, line] : requests()) perform(line, who, w, d);
    for (auto& line : taken()) perform(line, s.me.who, w, d);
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
    for (auto& line : taken()) request(line);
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

static Prompt offered(const Frame& f, const Sight& s) {
    use::V from = camera::vec(camera::transformOf(f.camera), "get_position"), look = use::turn(camera::quat(camera::transformOf(f.camera), "get_rotation"), {0, 0, 1});
    Spot eye{from.x, from.y, from.z}, way{look.x, look.y, look.z};
    const Board& b = play.board;
    Prompt p;
    int today = day();
    if (s.me.down) return p;
    for (int i = 0; i < (int)shops.size() && play.flags.breaks; i++) {
        const Scene* now = sceneAt(b, i);
        if (!s.closed[i] || (now && now->kind != Kind::Break) || (!now && !rested(b, i, today))) continue;
        bool inside = insideOf(s.me.at) == i;
        if (!inside && within(s.me.at, shops[i].door, 2.2f) && touch::faces(eye, way, lockOf(i, -1, shops[i].door), touch::door) && !(now && now->forced)) {
            breakin::Chance chance = breakin::lookAt(breakin::frontOf(i, -1), f).chance;
            if (chance == breakin::Chance::Now) return {"Reach in and unlock", "reach", i};
            std::string text = s.tools ? "Work the lock" : "Force the door";
            return {chance == breakin::Chance::More ? text + ", or break more of the glass" : text, s.tools ? "pry" : "door", i};
        }
        if (inside && touch::faces(eye, way, shops[i].till, touch::thing) && (!now || now->till > 0)) return {"Empty the till", "till", i};
        if (inside && shops[i].kind != Shop::None && touch::faces(eye, way, shops[i].extra, touch::thing) && (!now || now->extra > 0)) return {shops[i].kind == Shop::Safe ? "Crack the safe" : "Take something", "extra", i};
    }
    if (int key = play.flags.homes ? insides::aimed(b.loot, eye, way, today, minute()) : 0) return {insides::takeOf(key)->goods->text, "take", key};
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
        return {o.text, o.verb, o.key};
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

static Prompt chosen(const Frame& f, const Sight& s) {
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
    return play.flags.breaks && !s.me.down && smashable(f, s) ? Prompt{"Smash the window", "smash", 0} : p;
}

static std::string rest(const std::string& text) {
    auto at = text.find(", or break more");
    return at == std::string::npos ? "" : text.substr(at);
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
    if (safe) {
        p = planned(p, locks::safeOf(s.kit, t && locks::strongHome(insides::rooms()[room].home)));
        p.grind = !p.verb.empty() && p.game == locks::Game::None;
        return p;
    }
    std::string more = rest(p.text);
    if ((shop && p.verb != "reach") || roomDoor) {
        p = planned(p, locks::doorOf(s.kit, shop ? locks::strongShop(p.n) : locks::strongRoom(insides::rooms()[room].place.id), roomDoor ? "take" : "door", roomDoor ? "take" : "pry"));
        if (shop && !p.verb.empty()) p.verb = p.game != locks::Game::None || s.kit & locks::Bar ? "pry" : "door";
        p.text += more;
    } else if (home) {
        locks::Plan plan = locks::doorOf(s.kit & ~locks::Bar, locks::strongHome(p.n), "kick", "pick");
        if (plan.verb == "kick") plan.text = "Kick the door in";
        p.verb = plan.verb.empty() ? p.verb : plan.verb, p = planned(p, plan), p.text += more;
    }
    return p;
}

static breakin::Hold holding(const Sight& s, const Prompt& p, float need) {
    breakin::Hold h;
    h.verb = p.verb, h.n = p.n, h.share = std::min(p.held, 1.f), h.seconds = need;
    bool home = p.verb == "pick" || p.verb == "kick", car = p.verb == "carforce" || p.verb == "carpry" || p.verb == "glove" || p.verb == "trunk";
    h.door = home ? loot::doorOf(p.n) : p.verb == "door" ? doorOf(p.n) : nullptr;
    for (auto& place : play.felt)
        if (car && place.kind == Target::Car && place.key == p.n) h.place = place.at, h.hand = place.hand, h.out = place.out, h.exact = place.touch != 0;
    if (const insides::Take* t = p.verb == "take" ? insides::takeOf(p.n) : nullptr) {
        h.place = h.hand = t->at, h.exact = true;
        h.out = {s.me.at.x - t->at.x, 0, s.me.at.z - t->at.z};
        if (!std::strcmp(t->goods->kind, "door")) h.verb = p.game == locks::Game::None ? "takedoor" : "takelock";
    }
    if (const locks::Gate* g = p.verb == "snip" || p.verb == "grind" ? gateOf(p.n) : nullptr) h.place = h.hand = {g->at.x, g->at.y + 0.6f, g->at.z}, h.out = {std::sin(g->yaw), 0, std::cos(g->yaw)}, h.exact = true;
    if (p.verb == "smash") h.place = h.hand = {play.pane.at.x, play.pane.at.y, play.pane.at.z}, h.out = {play.pane.out.x, 0, play.pane.out.z}, h.exact = true;
    if (p.verb == "glove") loot::brokenPane(p.n, s.me.at, h.body, h.site);
    return h;
}

static bool interacting(const Frame& f) {
    int interact = 10;
    return f.focused && !f.covered && !f.paused && !open && !picking && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 1) == 0 && il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "GetButton", {&interact}), false);
}

static void holdOn(const Frame& f) {
    Prompt& p = play.prompt;
    const insides::Take* thing = p.verb == "take" ? insides::takeOf(p.n) : nullptr;
    float need = p.game != locks::Game::None ? 0.7f : p.grind ? 12.f : std::max(p.verb == "lock" ? 0.3f : thing ? thing->goods->seconds : holdOf(p.verb, p.verb == "pry"), 0.1f);
    bool down = interacting(f);
    if (!down) play.working = false;
    if (breakin::refused()) play.working = true;
    if (p.verb != "trunk" || !down) loot::lid(0, false);
    if (p.verb.empty() || !down || play.working || !breakin::ready()) return void(p.held = 0);
    p.held += f.dt / need;
    breakin::hold(holding(play.seen, p, need));
    if (p.verb == "trunk") loot::lid(p.n, true);
    if (p.held < 1) return;
    p.held = 0, play.working = p.verb != "bag" && p.verb != "extra" && p.verb != "search";
    if (p.verb == "climb") return moves::climbIn();
    if (p.verb == "smash") return play.lookIn = 0, void(panes::smash(play.pane.at));
    if (p.verb == "lock") return play.job = {play.job.id}, void(picking = true);
    if (p.verb == "heist") picking = true;
    if (p.game != locks::Game::None) {
        play.job = {play.job.id + 1, p.n, p.game, p.strong, p.verb}, play.jobAt = play.seen.me.at;
        picking = true;
        return;
    }
    if (p.grind) send("racket 0");
    send(p.verb + " " + std::to_string(p.n));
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
    else h.line = now->left ? "Take what you can" : "Nothing left";
    return h;
}

bool insideForced(int room) {
    const Scene* job = heistNow(play.board);
    if (job && job->stage != Lock && room >= 0 && room < (int)insides::rooms().size() && insides::rooms()[room].place.id == "pharmacy") return true;
    return insides::forced(play.board.loot, room, day());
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
    breakin::clear(), clearWorld(), loot::clear(), clearShare(), quiet();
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

static void tick(const Frame& f) {
    static float items;
    if (dirty.exchange(false)) save();
    if (!play.in || !il::alive(f.player) || !il::alive(f.camera)) return;
    if (f.host != play.host) leave(), enter(f);
    if ((items += f.dt) > 0.5f) items = 0, registerItems();
    if (il::value(il::callStatic(il::cls("UnityEngine", "Time"), "get_timeScale"), 1.f) == 0) return;
    openable = !open && !picking && !f.covered && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 1) == 0 && !il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_IsTyping"), true);
    holdDoors(play.board, play.host);
    if (int kind = sounding.exchange(0)) noise(kind == 1 ? Noise::Turn : Noise::Rattle, play.seen.me.at, 0.6f);
    holdOn(f);
    breakin::tick(f);
    if ((play.gathered += f.dt) < 0.1f) return;
    float dt = std::exchange(play.gathered, 0.f);
    Sight s = look(f, play.board, play.flags, day());
    play.seen = s;
    play.tools = s.tools, play.low = loot::crouched(f);
    if (!play.host) play.places = loot::places({s.me});
    play.held = play.flags.cars && !s.me.down && il::alive(f.gun) ? loot::driverAimedAt(f, play.places) : 0;
    if (play.host) hostTick(f, s, dt);
    else guestTick(s);
    Prompt next = play.loaded ? gated(chosen(f, s), s) : Prompt{};
    if (next.verb == play.prompt.verb && next.n == play.prompt.n) next.held = play.prompt.held;
    play.prompt = next;
    loot::holdDoor({next.text, next.verb, next.n});
    quietDoor(play.loaded && within(s.me.at, pharmacy, 4) && !next.text.empty());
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
