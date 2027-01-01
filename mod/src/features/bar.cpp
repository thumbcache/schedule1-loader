#include "bar.hpp"
#include "camera_options.hpp"
#include "defence.hpp"
#include "defence_gear.hpp"
#include "drinks.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "market_core.hpp"
#include "npcs.hpp"
#include "servers.hpp"
#include "style.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <random>
#include <utility>

namespace bar {
namespace fs = std::filesystem;
Options options;

enum class Press { None, Place, Turn, Cancel };
struct Placing { bool on = false; int moving = 0, turned = 0; Check check; };

static State& state = *new State;
static Placing& placing = *new Placing;
static bool loaded, storable, host, demoOn;
static int page;
static std::mutex lock;
static std::shared_ptr<const View> shared = std::make_shared<View>();
static Hint shownHint;
static std::vector<Act>& wanted = *new std::vector<Act>;
static std::atomic<bool> active{false}, home{false}, dirty{false};
static std::atomic<int> press{0};
static std::string note, published;
static constexpr const char* shareKey = "leet.bar";

std::shared_ptr<const View> view() {
    std::lock_guard g(lock);
    return shared;
}
void act(Act a) {
    std::lock_guard g(lock);
    wanted.push_back(a);
}
Hint hint() {
    std::lock_guard g(lock);
    return shownHint;
}
static void setHint(Hint h) {
    std::lock_guard g(lock);
    shownHint = std::move(h);
}

static Object* bank() { return il::singleton(il::cls("ScheduleOne.Money", "MoneyManager")); }
static Object* clockNow() { return il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager")); }
static float cash() { return bank() ? il::value(il::call(bank(), "get_cashBalance"), 0.f) : 0; }
static int hour() { return clockNow() ? il::value(il::call(clockNow(), "get_CurrentTime"), 0) : 0; }
static int day() { return clockNow() ? il::value(il::call(clockNow(), "get_ElapsedDays"), 0) : 0; }
static bool saving() {
    Object* manager = il::singleton(il::cls("ScheduleOne.Persistence", "SaveManager"));
    return !manager || il::value(il::call(manager, "get_IsSaving"), true);
}
bool canServe() { return loaded && storable && !saving(); }

static fs::path optionFile() { return fs::path(gameDir()) / L"leet-bar.ini"; }
static fs::path bookFile() { return fs::path(gameDir()) / L"leet-bar-worlds.ini"; }

static void load() {
    std::ifstream f(optionFile());
    for (std::string line; std::getline(f, line);) {
        if (line.rfind("on=", 0) == 0) options.on = line == "on=1";
        if (line.rfind("key=", 0) == 0) options.key = std::clamp(std::atoi(line.c_str() + 4), 0, 254);
    }
}
static void save() { std::ofstream(optionFile()) << "on=" << options.on << "\nkey=" << options.key << '\n'; }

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
    std::error_code e;
    fs::rename(fresh, bookFile(), e);
    return !e;
}

void worldOpened(const std::string& key, unsigned long long worldTime) {
    auto book = readBook();
    if (!book || !bank() || !clockNow()) return logf("bar: closed, state readable %d, bank %d", book.has_value(), bank() != nullptr);
    storable = writeBook(*book);
    auto it = book->find(key);
    bool old = it != book->end() && unpack(market::current(it->second, worldTime), state);
    if (!old) state = {}, state.seed = std::random_device{}() | 1u;
    newDay(state, day());
    loaded = true;
    logf("bar: %s, %d counters", old ? "state read" : "new", (int)state.counters.size());
}

void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime) {
    if (!loaded) return;
    auto book = readBook();
    storable = false;
    if (!book) return logf("bar: state could not be read before the save");
    market::Saved& mine = (*book)[key];
    if (mine.stamp) mine.kept = std::string(market::current(mine, worldTime));
    mine.fresh = pack(state), mine.stamp = stamp;
    storable = writeBook(*book);
    if (!storable) logf("bar: state could not be written");
}

void afterSave(const std::string& key, unsigned long long worldTime) {
    auto book = loaded ? readBook() : std::nullopt;
    if (!book) return;
    auto it = book->find(key);
    if (it == book->end() || !it->second.stamp || worldTime < it->second.stamp) return;
    it->second = {it->second.fresh, "", 0};
    writeBook(*book);
}

static bool moveCash(float amount) {
    float before = cash();
    game::addCash(amount);
    return std::fabs(cash() - before - amount) < 1;
}

static void stopPlacing() {
    placing = {};
    active = false;
    ghost(nullptr);
    setHint({});
}

static void startPlacing(int moving) {
    closePage();
    placing = {true, moving, 0, {}};
    active = true;
}

static void finishPlacing() {
    const Check& c = placing.check;
    if (!c.ok || !canServe()) return weapons::say(c.ok ? "Try again in a moment." : c.why + ".");
    if (placing.moving) {
        const Counter* old = counterOf(state, placing.moving);
        if (old && old->site != c.site && counterAt(state, c.site)) return weapons::say("This property already has a bar counter.");
        if (Counter* mine = counterOf(state, placing.moving)) mine->site = c.site, move(state, mine->number, c.spot.at, c.spot.yaw);
        return stopPlacing();
    }
    Answer can = mayBuy(state, c.site, cash());
    if (!can.ok) return weapons::say(can.text);
    if (!moveCash(-(float)counterPrice)) return logf("bar: the money did not move"), weapons::say("The payment did not work.");
    int number = add(state, c.site, c.spot.at, c.spot.yaw);
    logf("bar: counter %d bought for %s", number, c.site.c_str());
    weapons::say("Your bar is open from 2 pm to 2 am. Press E at the counter.");
    stopPlacing();
}

static std::string keyText() {
    int vk = options.key;
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, (char)vk);
    char name[32] = "";
    GetKeyNameTextA((LONG)(MapVirtualKeyA((UINT)vk, 0) << 16), name, sizeof name);
    return *name ? name : "Key";
}

static void place(const Frame& f, Vec3 me) {
    Press now = (Press)press.exchange(0);
    if (placing.on && !options.on) stopPlacing();
    if (f.covered || f.paused || !options.on) return;
    if (!placing.on) {
        if (now != Press::Place) return;
        if (!host) return weapons::say("Only the host can set up a bar.");
        std::string site = siteAt(me);
        if (Answer can = mayBuy(state, site, cash()); !can.ok) return weapons::say(can.text);
        if (!loaded || !storable) return weapons::say("The bar cannot be used right now.");
        return startPlacing(0);
    }
    if (now == Press::Cancel) return stopPlacing();
    if (now == Press::Turn) placing.turned++;
    placing.check = aim(f, placing.turned);
    ghost(&placing.check);
    if (now == Press::Place) return finishPlacing();
    std::string line = !placing.check.ok ? placing.check.why : placing.moving ? "Put the counter here" : "Bar counter, " + ui::money((float)counterPrice);
    setHint({true, placing.check.ok, line, keyText() + " to place     R to turn     X to cancel"});
}

static void giveBack() {
    const Counter* c = counterOf(state, page);
    if (!c || !canServe()) return void(note = "Try again in a moment");
    int number = c->number;
    if (!remove(state, number)) return;
    if (!moveCash((float)refund)) logf("bar: the refund did not arrive");
    logf("bar: counter %d given back", number);
    closePage();
}

static void obey() {
    std::vector<Act> now;
    {
        std::lock_guard g(lock);
        now.swap(wanted);
    }
    for (Act a : now) {
        Counter* c = counterOf(state, page);
        if (!c || !host) continue;
        if (a == Act::Toggle) c->open = !c->open;
        if (a == Act::Mix) closePage(), drinks::openBar(-1);
        if (a == Act::Move) startPlacing(c->number);
        if (a == Act::GiveBack) giveBack();
    }
}

static std::string stateOf(const Guest& g) {
    if (g.stage == Stage::Walking) return "On the way in";
    if (g.stage == Stage::Drinking) return "Has been served";
    if (g.stage == Stage::Leaving) return "Leaving";
    return holdsDrink(g.drink) ? "Waiting, you have it ready" : "Waiting for it";
}

static void publish() {
    const Counter* c = counterOf(state, page);
    if (!c) return closePage();
    View v;
    v.open = c->open, v.host = host, v.hours = openAt(hour()), v.people = npcs::ready();
    v.today = state.today, v.served = state.served, v.walked = state.walked, v.taken = state.taken, v.takenToday = state.takenToday;
    v.place = siteName(c->site), v.note = note;
    for (auto& g : room().guests)
        if (g.counter == c->number) v.guests.push_back({g.drink, stateOf(g), g.stage == Stage::Waiting ? g.left : 0, holdsDrink(g.drink), g.stage == Stage::Waiting});
    auto fresh = std::make_shared<const View>(std::move(v));
    std::lock_guard g(lock);
    shared = fresh;
}

static int closest(Vec3 me) {
    int best = 0;
    float least = 14;
    for (auto& c : state.counters)
        if (float away = std::hypot(c.at.x - me.x, c.at.z - me.z); away < least && std::fabs(c.at.y - me.y) < 4) least = away, best = c.number;
    return best;
}

static bool calm(const Frame& f) {
    return f.focused && !f.paused && !defence::anyoneAsleep() && canServe();
}

static void hostStep(const Frame& f, Vec3 me, float dt) {
    newDay(state, day());
    Now now;
    now.counter = placing.on ? 0 : closest(me);
    now.present = now.counter != 0, now.calm = calm(f), now.people = options.on && npcs::ready() && weapons::contentOpen(), now.hours = openAt(hour());
    guestsTick(state, now, dt);
    if (std::string text = pack(state); text != published) published = text, servers::share(shareKey, text);
}

static void hear() {
    std::string text = servers::shared(shareKey);
    if (text.empty() || text == published || !unpack(text, state)) return;
    published = text, loaded = true;
}

static void enter(const Frame& f) {
    state = {}, loaded = storable = false, host = f.host, page = 0;
    published.clear(), note.clear();
    stopPlacing();
}

static void tick(const Frame& f) {
    static float gathered, seen;
    if (dirty.exchange(false)) save();
    if (!il::alive(f.player)) return;
    Vec3 me = il::value(il::call(il::call(f.player, "get_transform"), "get_position"), Vec3{});
    place(f, me);
    obey();
    if (int used = usedCounter(); used && !placing.on) {
        if (host) page = used, note.clear(), publish(), openPage();
        else weapons::say("Only the host runs the bar.");
    }
    if ((gathered += f.dt) < 0.25f) return;
    float dt = std::exchange(gathered, 0.f);
    home = host && loaded && options.on && !siteAt(me).empty();
    if (!host) hear();
    if (!loaded) return;
    State none;
    show(options.on ? state : none, me, placing.moving);
    if (host) hostStep(f, me, dt);
    if (pageOpen() && (seen += dt) > 0.4f) seen = 0, publish();
}

static void leave() {
    stopPlacing(), closePage(), guestsLeave(), hideAll();
    loaded = storable = false, home = false;
    state = {};
    std::lock_guard g(lock);
    wanted.clear();
}

static bool key(int vk) {
    if (!options.on) return false;
    if (active && (vk == 'R' || vk == 'X')) return press = (int)(vk == 'R' ? Press::Turn : Press::Cancel), true;
    if (!vk || vk != options.key || !(active || home)) return false;
    return press = (int)Press::Place, true;
}

static void draw() {
    ui::G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    if (Hint h = hint(); h.shown) drawHint(h);
    drawPage();
}

static void settings() {
    bool on = options.on;
    if (ui::gameTick("Run a bar in your properties", on)) options.on = on, dirty = true;
    if (camera::keyRow("Set up a bar counter", options.key)) dirty = true;
    ui::hintText("Press the key inside a property you own. Guests come from 2 pm to 2 am while you are there. The host runs the bar.");
}

static void demo() {
    char text[16] = "";
    GetEnvironmentVariableA("LEET_BAR", text, sizeof text);
    if (!*text || demoOn) return;
    demoOn = true;
    View v;
    v.open = true, v.today = 6, v.served = 23, v.walked = 3, v.taken = 912, v.takenToday = 187, v.place = "Bungalow";
    v.guests = {{"leet_mix_margarita", "Waiting, you have it ready", 141, true, true}, {"leet_mix_cuba_libre", "Waiting for it", 38, false, true}, {"leet_mix_gin_tonic", "On the way in", 0, false, false}};
    if (std::string(text) == "empty") v.guests.clear(), v.open = false;
    if (std::string(text) == "hint") return setHint({true, true, "Bar counter, $1,200", "G to place     R to turn     X to cancel"});
    if (std::string(text) == "bad") return setHint({true, false, "Something is in the way", "G to place     R to turn     X to cancel"});
    shared = std::make_shared<const View>(std::move(v));
    openPage();
}
}

extern const Module barModule;
const Module barModule{.name = "Bar", .load = bar::load, .save = bar::save, .enter = bar::enter, .tick = bar::tick, .leave = bar::leave, .draw = bar::draw, .settings = bar::settings, .covers = bar::pageOpen, .close = bar::closePage, .key = bar::key, .demo = bar::demo};
