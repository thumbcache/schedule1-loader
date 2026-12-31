#include "worlds.hpp"
#include "fines.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include "servers.hpp"
#include <algorithm>
#include <atomic>
#include <functional>
#include <list>
#include <mutex>
#include <sstream>

namespace worlds {
struct Chosen { bool ready = false; int slot = 0, server = -1; std::string name; Setup setup; };

static std::mutex lock;
static Book book;
static std::vector<Preset> mine;
static View shown;
static std::string key;
static std::vector<std::function<void()>> queue;
static std::atomic<bool> opened{false};
static std::atomic<float> spending{1}, fining{1};
static Chosen chosen;
static bool broken;
static DWORD calmSince;

static std::filesystem::path bookFile() { return std::filesystem::path(gameDir()) / L"leet-worlds.ini"; }
static std::filesystem::path presetFile() { return std::filesystem::path(gameDir()) / L"leet-presets.ini"; }

static std::atomic<const rules::World*>& snapshot() {
    static const rules::World normal;
    static std::atomic<const rules::World*> at{&normal};
    return at;
}

static void setRulesNow(const Setup& s) {
    static std::list<rules::World> kept;
    rules::World next{s.arrest, s.death, s.outfit};
    spending = s.spending, fining = s.fines;
    const rules::World* now = snapshot();
    if (now->arrest == next.arrest && now->death == next.death && now->outfit == next.outfit) return;
    kept.push_back(next);
    snapshot() = &kept.back();
    logf("worlds: rules now arrest %d, death %d, spending %.2f", (int)next.arrest, (int)next.death, s.spending);
}

static void post(std::function<void()> action) {
    std::lock_guard g(lock);
    queue.push_back(std::move(action));
}

static void drain() {
    std::vector<std::function<void()>> actions;
    {
        std::lock_guard g(lock);
        actions.swap(queue);
    }
    for (auto& a : actions) a();
}

static void say(const std::string& text) {
    std::lock_guard g(lock);
    shown.note = text;
}

static bool saveBook() {
    std::string text;
    {
        std::lock_guard g(lock);
        text = encode(book);
    }
    static bool told;
    bool ok = !broken && store(bookFile(), text);
    if (!ok && !told) logf("worlds: could not write leet-worlds.ini");
    told = !ok;
    return ok;
}

static void savePresets() {
    std::string text;
    {
        std::lock_guard g(lock);
        shown.mine = mine;
        text = encode(mine);
    }
    if (!store(presetFile(), text)) say("Your presets could not be saved to disk."), logf("worlds: could not write leet-presets.ini");
}

template <class T> static bool readFile(const std::filesystem::path& path, T& out) {
    std::error_code e;
    if (open(path, out) || !std::filesystem::exists(path, e)) return true;
    auto aside = path;
    aside += L".damaged";
    std::filesystem::rename(path, aside, e);
    logf("worlds: %s is damaged, kept as .damaged", path.filename().string().c_str());
    return !e;
}

static void load() {
    std::lock_guard g(lock);
    broken = !readFile(bookFile(), book);
    readFile(presetFile(), mine);
    shown.mine = mine, shown.asks = book.ask;
    logf("worlds: %d worlds, %d presets", (int)book.worlds.size(), (int)mine.size());
}

std::string active() { std::lock_guard g(lock); return key; }
std::string keyFor(int slot) { return keyOf(servers::slotFolder(slot)); }
bool open() { return opened; }
View view() { std::lock_guard g(lock); return shown; }

bool rulesOf(const std::string& world, servers::Rules& out) {
    std::lock_guard g(lock);
    auto it = book.worlds.find(world);
    if (world.empty() || it == book.worlds.end()) return false;
    out = it->second.setup;
    return true;
}

void setRules(const std::string& world, const servers::Rules& rules) {
    std::lock_guard g(lock);
    auto it = book.worlds.find(world);
    if (world.empty() || it == book.worlds.end() || (servers::Rules&)it->second.setup == rules) return;
    (servers::Rules&)it->second.setup = rules;
    if (world == key) (servers::Rules&)shown.setup = rules;
    queue.push_back([] { saveBook(); });
}

static bool flag(Object* o, const char* getter) { return il::alive(o) && il::value(il::call(o, getter), false); }
static Object* one(const char* space, const char* name) { return il::singleton(il::cls(space, name)); }
static Object* loader() { return one("ScheduleOne.Persistence", "LoadManager"); }

using StartFn = void (*)(Object*, Method*);
static StartFn originalStart;
static il::Held setupScreen;

bool ask(int slot, const std::string& name, const servers::Rules& rules, float bank, int server) {
    std::lock_guard g(lock);
    if (!book.ask || broken) return false;
    chosen = {false, slot, server, clean(name, 40), {}};
    shown.setup = {};
    (servers::Rules&)shown.setup = rules;
    shown.setup.bank = bank;
    shown.slot = slot, shown.name = chosen.name, shown.note.clear(), shown.outfits = outfits::names();
    shown.open = opened = true;
    shown.opened++;
    logf("worlds: setup opened for slot %d", slot + 1);
    return true;
}

void forget() { chosen = {}; }

static void close() {
    std::lock_guard g(lock);
    shown.open = opened = false;
}

void created() {
    if (!chosen.ready) return;
    Chosen done = chosen;
    chosen = {};
    std::string world = keyFor(done.slot);
    if (world.empty()) return logf("worlds: the new world has no seed, normal rules are used");
    {
        std::lock_guard g(lock);
        book.worlds[world] = {done.name, "", done.setup, 0, 0};
    }
    bool ok = saveBook();
    logf("worlds: rules saved for new world %s, slot %d, gifts %u, %s", world.c_str(), done.slot + 1, wanted(done.setup), ok ? "ok" : "failed");
    if (done.server >= 0) servers::settled(done.server, done.setup);
}

static bool mayAsk(Object* self) {
    Object* input = il::get<Object*>(self, "InputField", nullptr);
    if (!il::alive(input) || il::text(il::call(input, "get_text")).empty()) return false;
    return flag(one("ScheduleOne.Networking", "Lobby"), "get_IsHostOrSinglePlayer") && !flag(loader(), "get_IsLoading");
}

static void onStart(Object* self, Method* m) {
    int slot = il::get<int>(self, "slotIndex", -1);
    if (opened && chosen.slot == slot) return;
    if (chosen.ready && chosen.slot == slot) {
        std::string before = keyFor(slot);
        originalStart(self, m);
        std::string after = keyFor(slot);
        if (!after.empty() && after != before) return created();
        logf("worlds: the game made no new world in slot %d", slot + 1);
        return forget();
    }
    if (slot >= 0 && mayAsk(self) && ask(slot, il::text(il::call(il::get<Object*>(self, "InputField", nullptr), "get_text")), {}, 0, -1)) {
        setupScreen.set(self);
        return;
    }
    originalStart(self, m);
}

void cancel() {
    post([] {
        int server = chosen.server;
        forget();
        close();
        setupScreen.set(nullptr);
        if (server >= 0) servers::setOpen(true);
    });
}

void create(const Setup& setup) {
    post([setup] {
        if (!opened) return;
        close();
        chosen.setup = setup;
        chosen.ready = true;
        if (chosen.server >= 0) {
            servers::setOpen(true);
            servers::host(chosen.server, true);
            return;
        }
        bool ok = false;
        if (il::alive(setupScreen.object)) il::call(setupScreen.object, "StartGame", {}, nullptr, &ok);
        logf("worlds: new game %s", ok ? "started" : "failed");
        setupScreen.set(nullptr);
        forget();
    });
}

void change(const Setup& next) {
    post([next] {
        std::string world;
        {
            std::lock_guard g(lock);
            world = key;
            if (world.empty()) return;
            auto [it, fresh] = book.worlds.try_emplace(world);
            if (fresh) it->second.kept = ~0u, it->second.name = shown.name;
            Setup& s = it->second.setup;
            (servers::Rules&)s = next;
            s.spending = next.spending, s.fines = next.fines, s.arrest = next.arrest, s.death = next.death;
            shown.setup = s, shown.known = true;
        }
        saveBook();
        setRulesNow(next);
        servers::follow(next);
    });
    std::lock_guard g(lock);
    shown.setup = next;
}

void setAsks(bool value) {
    {
        std::lock_guard g(lock);
        book.ask = shown.asks = value;
    }
    post([] { saveBook(); });
}

void savePreset(const std::string& name, const Setup& setup) {
    post([name, setup] {
        bool ok;
        {
            std::lock_guard g(lock);
            ok = keepPreset(mine, name, setup);
        }
        say(ok ? "Saved " + clean(name, 24) + "." : "Pick another name for your preset.");
        if (ok) savePresets();
    });
}

void rename(const std::string& from, const std::string& to) {
    post([from, to] {
        bool ok;
        {
            std::lock_guard g(lock);
            ok = renamePreset(mine, from, to);
        }
        say(ok ? "Renamed to " + clean(to, 24) + "." : "That name is empty or already used.");
        if (ok) savePresets();
    });
}

void removeSaved(const std::string& name) {
    post([name] {
        bool ok;
        {
            std::lock_guard g(lock);
            ok = removePreset(mine, name);
        }
        if (ok) say("Deleted " + name + "."), savePresets();
    });
}

using SpendFn = float (*)(Object*, float, Method*);
static SpendFn originalSpend;
static float onSpend(Object* self, float relation, Method* m) { return originalSpend(self, relation, m) * spending; }

static void hookSpending() {
    static bool tried;
    if (tried || spending == 1) return;
    tried = true;
    bool ok = il::detour(il::code(il::method(il::cls("ScheduleOne.Economy", "CustomerData"), "GetAdjustedWeeklySpend", 1)), (void*)onSpend, (void**)&originalSpend);
    logf("worlds: customer spending hook %s", ok ? "ok" : "failed");
}

static void hookStart() {
    static bool tried;
    if (tried) return;
    tried = true;
    bool ok = il::detour(il::code(il::method(il::cls("ScheduleOne.UI.MainMenu", "SetupScreen"), "StartGame", 0)), (void*)onStart, (void**)&originalStart);
    logf("worlds: new game hook %s", ok ? "ok" : "failed");
}

static void menu() {
    hookStart();
    drain();
    if (opened && (flag(loader(), "get_IsLoading") || flag(loader(), "get_IsGameLoaded"))) {
        close();
        forget();
    }
}

static std::filesystem::path folder() {
    Object* l = loader();
    std::string path = l ? il::text(il::call(l, "get_LoadedGameFolderPath")) : "";
    return path.empty() ? std::filesystem::path() : std::filesystem::path((const char8_t*)path.c_str());
}

static World* current() {
    auto it = book.worlds.find(key);
    return key.empty() || it == book.worlds.end() ? nullptr : &it->second;
}

static void show() {
    std::lock_guard g(lock);
    World* w = current();
    shown.playing = shown.host = true, shown.shared = false;
    shown.known = w;
    shown.waiting = w ? due(*w) : 0;
    if (w) shown.setup = w->setup, shown.name = w->name;
}

static bool resolve() {
    Object* l = loader();
    if (!flag(l, "get_IsGameLoaded") || flag(l, "get_IsLoading") || flag(one("ScheduleOne.DevUtilities", "GameManager"), "get_IsTutorial")) return false;
    std::string world = keyOf(folder()), stamp = stampOf(folder());
    if (world.empty()) return false;
    bool changed = false;
    Setup setup;
    std::string name = il::text(il::get<Object*>(one("ScheduleOne.DevUtilities", "GameManager"), "OrganisationName", nullptr));
    calmSince = GetTickCount();
    {
        std::lock_guard g(lock);
        key = world;
        World* w = current();
        shown.setup = {}, shown.name = clean(name, 40);
        if (w) changed = settle(*w, stamp, true), setup = w->setup;
        logf("worlds: world %s %s, kept %u, due %u", world.c_str(), w ? "has its own rules" : "keeps the normal rules", w ? w->kept : 0, w ? due(*w) : 0);
    }
    if (changed) saveBook();
    servers::Rules now = servers::running();
    {
        std::lock_guard g(lock);
        if (!current()) (servers::Rules&)shown.setup = now;
    }
    setRulesNow(setup);
    servers::follow(now);
    return true;
}

static bool saving() { return flag(one("ScheduleOne.Persistence", "SaveManager"), "get_IsSaving"); }

static void confirm() {
    {
        std::lock_guard g(lock);
        World* w = current();
        if (!w || !w->loose) return;
    }
    if (saving()) return;
    std::string stamp = stampOf(folder());
    bool changed;
    {
        std::lock_guard g(lock);
        World* w = current();
        changed = w && settle(*w, stamp, false);
    }
    if (changed) saveBook(), logf("worlds: starting gifts are in the save now");
}

static Object* makeItem(const Good& good, int& count) {
    bool warn = false;
    Object* definition = il::call(one("ScheduleOne", "Registry"), "_GetItem", {il::str(good.id), &warn});
    if (!il::alive(definition)) return nullptr;
    count = std::min(good.count, std::max(1, il::get<int>(definition, "StackLimit", 1)));
    return il::call(definition, "GetDefaultInstance", {&count});
}

static bool fits(Object* inventory, const Good& good, bool add) {
    int count = 0;
    Object* item = makeItem(good, count);
    if (!item || !il::value(il::call(inventory, "CanItemFitInInventory", {item, &count}), false)) return false;
    if (!add) return true;
    bool ok = false;
    il::call(inventory, "AddItemToInventory", {item}, nullptr, &ok);
    if (!ok) logf("worlds: the game reported an error for %s, it is not given again", good.id);
    return true;
}

static Object* findEstate(int index) {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.Property", "Property"), "Properties", &all);
    for (Object* p : il::list(all))
        if (il::alive(p) && lstrcmpiA(il::text(il::call(p, "get_PropertyCode")).c_str(), estates()[index].code) == 0) return p;
    return nullptr;
}

static bool giveRank(int rank) {
    struct { int rank, tier; } full{rank, 1};
    Object* levels = one("ScheduleOne.Levelling", "LevelManager");
    bool ok = false;
    int need = il::value(il::call(levels, "GetTotalXPForRank", {&full}, nullptr, &ok), 0) - il::value(il::call(levels, "get_TotalXP"), 0);
    if (!ok) return false;
    if (need > 0) il::call(levels, "AddXP", {&need}, nullptr, &ok);
    return ok;
}

static bool giveEstate(int index) {
    Object* p = findEstate(index);
    if (!p) return false;
    if (flag(p, "get_IsOwned")) return true;
    bool ok = false;
    il::call(p, "SetOwned", {}, nullptr, &ok);
    return ok;
}

static bool giveCash(float amount) {
    bool show = true, sound = false, ok = false;
    il::call(one("ScheduleOne.Money", "MoneyManager"), "ChangeCashBalance", {&amount, &show, &sound}, nullptr, &ok);
    if (!ok) logf("worlds: the game reported an error for the cash, it is not given again");
    return true;
}

static bool giveBank(float amount) {
    float count = 1;
    bool ok = false;
    il::call(one("ScheduleOne.Money", "MoneyManager"), "CreateOnlineTransaction", {il::str("Starting money"), &amount, &count, il::str("")}, nullptr, &ok);
    if (!ok) logf("worlds: the game reported an error for the bank money, it is not given again");
    return true;
}

static bool possible(unsigned part, int item, const Setup& s, Object* inventory) {
    if (part == PartRank) return one("ScheduleOne.Levelling", "LevelManager");
    if (part == PartEstate) return findEstate(s.estate);
    if (part == PartCash || part == PartBank) return one("ScheduleOne.Money", "MoneyManager");
    if (part == PartOutfit) {
        auto names = outfits::names();
        return std::find(names.begin(), names.end(), s.outfit) != names.end();
    }
    return fits(inventory, kits()[s.kit].goods[item], false);
}

static bool hand(unsigned part, int item, const Setup& s, Object* inventory) {
    if (part == PartRank) return giveRank(s.rank);
    if (part == PartEstate) return giveEstate(s.estate);
    if (part == PartCash) return giveCash(s.cash);
    if (part == PartBank) return giveBank(s.bank);
    if (part == PartOutfit) return outfits::wear(s.outfit);
    return fits(inventory, kits()[s.kit].goods[item], true);
}

static int itemOf(unsigned part) {
    int i = 0;
    while (part > PartItem) part >>= 1, i++;
    return i;
}

static unsigned mark(unsigned parts, bool undone, const std::string& stamp) {
    std::lock_guard g(lock);
    if (World* w = current()) undone ? undo(*w, parts) : begin(*w, parts, stamp);
    return parts;
}

static void give(Object* inventory, unsigned parts, const Setup& s) {
    static std::string session;
    static int tries;
    if (session != key) session = key, tries = 0;
    if (tries >= 20) return;
    unsigned ready = 0, failed = 0;
    for (unsigned part = 1; part && part <= parts; part <<= 1)
        if (parts & part && possible(part, itemOf(part), s, inventory)) ready |= part;
    std::string stamp = stampOf(folder());
    if (!ready || stamp.empty()) return;
    mark(ready, false, stamp);
    if (!saveBook()) {
        mark(ready, true, stamp);
        tries++;
        return;
    }
    for (unsigned part = 1; part && part <= ready; part <<= 1)
        if (ready & part && !hand(part, itemOf(part), s, inventory)) failed |= part;
    logf("worlds: starting gifts %u given, %u failed, %u waiting", ready & ~failed, failed, parts & ~ready);
    if (!failed) return;
    tries++;
    mark(failed, true, stamp);
    saveBook();
}

static bool settledIn(const Frame& f) {
    bool now = il::get<bool>(f.player, "<_hasCompletedIntro>k__BackingField", false) && !flag(one("ScheduleOne.Cutscenes", "IntroManager"), "get_IsPlaying") && !f.covered && !f.paused && il::alive(f.inventory);
    if (!now) calmSince = GetTickCount();
    return now && GetTickCount() - calmSince > 3000 && !saving();
}

static void keepTime() {
    float speed = servers::running().time;
    if (speed == 1) return;
    Object* clock = one("ScheduleOne.GameTime", "TimeManager");
    if (!clock || il::get<float>(clock, "<TimeSpeedMultiplier>k__BackingField", 0.f) != 1) return;
    il::call(clock, "SetTimeSpeedMultiplier", {&speed});
    logf("worlds: time speed set to %.2f again", speed);
}

static void hostTick(const Frame& f) {
    if (active().empty() && !resolve()) return;
    confirm();
    show();
    Setup setup;
    unsigned parts = 0;
    bool known;
    {
        std::lock_guard g(lock);
        World* w = current();
        known = w;
        if (w) setup = w->setup, parts = due(*w);
    }
    std::string text = known ? shareText(setup) : "";
    if (servers::shared("leet.world") != text) servers::share("leet.world", text);
    hookSpending();
    static DWORD gave;
    bool calm = settledIn(f);
    if (calm) keepTime();
    if (!parts || !calm || GetTickCount() - gave < 4000) return;
    gave = GetTickCount();
    give(f.inventory, parts, setup);
}

static void guestTick() {
    Setup setup;
    bool ruled = readShare(servers::shared("leet.world"), setup);
    setRulesNow(setup);
    hookSpending();
    std::lock_guard g(lock);
    shown.playing = true, shown.host = false, shown.shared = ruled, shown.setup = setup, shown.waiting = 0;
}

static void enter(const Frame&) {
    close();
    forget();
    setupScreen.set(nullptr);
}

static void tick(const Frame& f) {
    static DWORD last;
    drain();
    if (GetTickCount() - last < 500) return;
    last = GetTickCount();
    if (f.host) hostTick(f);
    else guestTick();
}

static void leave() {
    drain();
    setRulesNow({});
    std::lock_guard g(lock);
    key.clear();
    shown.playing = shown.host = shown.known = shown.shared = false, shown.waiting = 0;
}

static void demo() {
    static bool given;
    drain();
    if (given) return;
    given = true;
    Setup s = runs()[2].setup;
    savePreset("Weekend run", s);
    drain();
    char text[8] = {};
    GetEnvironmentVariableA("LEET_WORLDS", text, sizeof text);
    if (text[0] == '1') ask(3, "Hyland Kings", {}, 0, -1);
    std::lock_guard g(lock);
    key = "demo";
    book.worlds[key] = {"Hyland Farms", "", s, 0, 0};
    shown.playing = shown.host = shown.known = true;
    if (!opened) shown.setup = s;
}
}

namespace rules {
const World& now() { return *worlds::snapshot(); }
float fines() { return worlds::fining; }
}

extern const Module worldsModule;
const Module worldsModule{.name = "world rules", .load = worlds::load, .menu = worlds::menu, .enter = worlds::enter, .tick = worlds::tick, .leave = worlds::leave, .draw = worlds::draw, .settings = worlds::settings, .covers = worlds::open, .close = worlds::back, .demo = worlds::demo};
