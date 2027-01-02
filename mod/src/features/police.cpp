#include "grudges.hpp"
#include "police.hpp"
#include "robbery.hpp"
#include "swat.hpp"
#include "townjobs.hpp"
#include "market_core.hpp"
#include "servers.hpp"
#include "style.hpp"
#include "weapons.hpp"
#include <cmath>
#include <algorithm>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <utility>

namespace crime {
static_assert((int)Kind::Robbery == (int)Deed::Robbery && (int)Kind::Burglary == (int)Deed::Burglary && (int)Kind::Heist == (int)Deed::Heist);
static_assert((int)Kind::GangFight == (int)Deed::GangFight && (int)Kind::Raid == (int)Deed::Raid && (int)Kind::Count == (int)Deed::Dealing);

struct Waiting { std::string who; Vec3 at; int officers = 1, level = 1; Deed deed = Deed::Robbery; float age = 0; bool forced = false; };

Options options;
static Book book;
static Shared board;
static std::vector<Call> calls;
static std::vector<Waiting> waiting;
static std::map<std::string, Watch> watches;
static std::map<std::string, bool> caught;
static bool loaded, storable, host, inWorld, joined;
static int serial, applied;
static std::string mine;

static std::mutex lock;
static Look look;
static int wish;
static std::atomic<bool> shownOpen{false}, openable{false}, dirty{false};
static bool demoOnly;

static Object* bank() { return il::singleton(il::cls("ScheduleOne.Money", "MoneyManager")); }
static Object* calendar() { return il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager")); }
static float balance() { return bank() ? il::value(il::call(bank(), "get_onlineBalance"), 0.f) : 0; }
static int day() { return calendar() ? il::value(il::call(calendar(), "get_ElapsedDays"), 0) : 0; }
static bool saving() {
    Object* manager = il::singleton(il::cls("ScheduleOne.Persistence", "SaveManager"));
    return !manager || il::value(il::call(manager, "get_IsSaving"), true);
}

static std::filesystem::path optionFile() { return std::filesystem::path(gameDir()) / L"leet-police.ini"; }
static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-bounty.ini"; }

static void load() {
    std::ifstream f(optionFile());
    for (std::string line; std::getline(f, line);) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq);
        int v = std::atoi(line.c_str() + eq + 1);
        if (key == "enabled") options.enabled = v != 0;
        if (key == "roadblocks") options.roadblocks = v != 0;
        if (key == "bounties") options.bounties = v != 0;
        if (key == "plain") options.plain = v != 0;
        if (key == "swat") options.swat = v != 0;
        if (key == "heli") options.heli = v != 0;
        if (key == "key" && v >= 'A' && v <= 'Z') options.key = v;
    }
}
static void save() {
    std::ofstream(optionFile()) << "enabled=" << options.enabled << "\nroadblocks=" << options.roadblocks << "\nbounties=" << options.bounties << "\nplain=" << options.plain << "\nswat=" << options.swat << "\nheli=" << options.heli << "\nkey=" << options.key << '\n';
}

int bountyOf(const std::string& code) { return owed(book, code); }

void tell(const std::string& code, const std::string& text) {
    board.news.push_back({++serial, code, text});
    if (board.news.size() > 6) board.news.erase(board.news.begin());
}

void raise(const std::string& code, int amount, const std::string& why) {
    if (!options.bounties || !loaded || !amount) return;
    int before = owed(book, code);
    add(book, code, amount, day());
    int now = owed(book, code);
    logf("police: bounty %d to %d, %s", before, now, why.c_str());
    if (now > before) tell(code, "The price on your head is now $" + std::to_string(now) + ".");
}

void take(const Call& call) {
    Call c = call;
    c.id = ++serial;
    if (c.deed <= Deed::Heist) security::heard(vec(c.at), c.who, c.seen);
    if (file(calls, c)) logf("police: a %s is reported, %d stars, %s, answer in %.0f s", deedNames[(int)c.deed], c.stars, c.seen ? "seen" : "not seen", c.left);
}

static void answerSeen(const Call& c, const Suspect& s) {
    board.orders.push_back({++serial, c.who, c.stars, c.deed, c.at});
    if (board.orders.size() > 6) board.orders.erase(board.orders.begin());
    waiting.push_back({c.who, vec(c.at), officers(c.stars, true, bountyOf(c.who)), c.stars, c.deed});
    raise(s.code, worth(c.deed, c.stars), deedNames[(int)c.deed]);
}

static void answerUnseen(const Call& c) {
    startSearch({c.who, c.at}, officers(c.stars, false, bountyOf(c.who)));
    if (options.plain && !c.who.empty() && worth(c.deed, c.stars) && (c.stars >= 2 || bountyOf(c.who) >= detectiveFrom)) open(Case{c.who, c.deed, c.at, c.stars});
}

static void answer(const Call& c, const std::vector<Suspect>& all) {
    const Suspect* s = suspectOf(all, c.who);
    if (options.roadblocks)
        if (int count = blocks(c.stars, c.seen, bountyOf(c.who))) roadblock(vec(c.at), count, all);
    if (!c.seen || !s) return answerUnseen(c);
    if (!s->away) answerSeen(c, *s);
}

static void sendOfficers(const std::vector<Suspect>& all, float dt) {
    std::erase_if(waiting, [&](Waiting& w) {
        const Suspect* s = suspectOf(all, w.who);
        w.age += dt;
        if (!s || s->away || w.age > 10) return true;
        if (s->level) return dispatch(s->player, w.officers, w.at), true;
        if (w.age > 4 && !std::exchange(w.forced, true)) logf("police: the host sets the wanted level itself"), wanted(s->player, w.level, w.deed, w.at);
        return false;
    });
}

static void watchPlayers(const std::vector<Suspect>& all) {
    for (auto& s : all) {
        if (int more = rise(watches[s.code], s.level)) raise(s.code, more, "chased by the police");
        bool was = std::exchange(caught[s.code], s.arrested);
        if (!s.arrested || was || !owed(book, s.code)) continue;
        served(book, s.code);
        tell(s.code, "You were arrested. Half of the price on your head is gone.");
    }
}

static bool billed(const std::string& name) {
    auto all = bank() ? il::list(il::get<Object*>(bank(), "_ledger", nullptr)) : std::vector<Object*>{};
    return std::any_of(all.rbegin(), all.rend(), [&](Object* t) { return il::text(il::get<Object*>(t, "transaction_Name", nullptr)) == name; });
}

static void payFor(const std::string& code, int amount, const std::vector<Suspect>& all) {
    const Suspect* s = suspectOf(all, code);
    if (!loaded || !storable || saving()) return tell(code, "That cannot be paid right now.");
    if (!s || s->level || s->away) return tell(code, "Nobody takes your money while the police are after you.");
    int number = startPayment(book, code, amount, balance());
    if (!number) return tell(code, "There is not enough money in the bank.");
    float price = -(float)book.paying.back().price, one = 1;
    bool ok = false;
    il::call(bank(), "CreateOnlineTransaction", {il::str(billOf(number)), &price, &one, il::str("")}, nullptr, &ok);
    logf("police: payment %d of %.0f %s", number, -price, ok ? "sent" : "failed");
    if (!ok && !billed(billOf(number))) cancel(book, number);
}

static void perform(const std::string& code, const Request& r, const std::vector<Suspect>& all) {
    if (r.what == Request::Raise) raise(code, r.amount, "asked by a friend's machine");
    if (r.what == Request::Pay) payFor(code, r.amount, all);
    if (r.what != Request::Tell || r.call.deed == Deed::Dealing) return;
    Call c = r.call;
    c.who = code;
    take(c);
}

static void hostTick(const Frame& f, float dt) {
    auto all = suspects();
    for (auto& [code, r] : requests()) perform(code, r, all);
    bool on = options.enabled;
    if (!on) calls.clear(), waiting.clear();
    for (auto& c : due(calls, dt)) answer(c, all);
    sendOfficers(all, dt);
    guide(dt);
    searchTick(all, f.covered || f.paused, on ? dt : 1e6f);
    blocksTick(all, on && options.roadblocks ? dt : 1e6f);
    if (loaded && options.bounties) {
        watchPlayers(all);
        cool(book, day());
        if (settle(book, billed)) logf("police: a payment went through");
    }
    plainTick(f, all, dt);
    swat::tick(all, on && options.swat, dt);
    board.debts.clear();
    for (auto& [code, d] : book.debts)
        if (options.bounties && suspectOf(all, code)) board.debts[code] = d.amount;
    publish(board);
}

static void obey(const Frame& f, bool first) {
    int latest = applied;
    for (auto& o : board.orders) {
        latest = std::max(latest, o.serial);
        if (!first && o.serial > applied && o.who == mine) wanted(f.player, o.level, o.deed, vec(o.at));
    }
    for (auto& n : board.news) {
        latest = std::max(latest, n.serial);
        if (!first && n.serial > applied && n.who == mine) weapons::say(n.text);
    }
    applied = latest;
}

static void drain(const Frame& f) {
    int amount;
    {
        std::lock_guard g(lock);
        amount = std::exchange(wish, 0);
    }
    if (!amount) return;
    if (f.host) return payFor(mine, amount, suspects());
    Request r;
    r.what = Request::Pay, r.amount = amount;
    request(r);
}

static void show() {
    Look l;
    l.host = host, l.bounty = bounty(), l.level = stars(), l.balance = balance();
    l.ready = host ? loaded && options.bounties : lobby() != 0;
    l.paying = !book.paying.empty();
    l.open = shownOpen;
    std::lock_guard g(lock);
    look = l;
}

static void enter(const Frame& f) {
    book = {}, board = {};
    calls.clear(), waiting.clear(), watches.clear(), caught.clear(), mine.clear();
    loaded = storable = false, host = f.host, inWorld = true, joined = false;
    serial = (int)(std::time(nullptr) % 2000000000), applied = host ? serial : 0;
}

static void tick(const Frame& f) {
    static float gathered;
    if (dirty.exchange(false)) save();
    if (!inWorld || !il::alive(f.player)) return;
    bool typing = il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_IsTyping"), true);
    openable = !shownOpen && !typing && !f.covered && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 1) == 0;
    if ((gathered += f.dt) < 0.25f) return;
    float dt = std::min(std::exchange(gathered, 0.f), 1.f);
    if (f.paused) return;
    mine = codeOf(f.player);
    drain(f);
    if (host) hostTick(f, dt), obey(f, false);
    else if (receive(board) || !joined) obey(f, !std::exchange(joined, true));
    hold(f.player, dt);
    show();
}

static void leave() {
    inWorld = loaded = false;
    shownOpen = openable = false;
    plainLeave(), swat::leave(), sendHome(), clearShare();
    book = {}, board = {};
    std::lock_guard g(lock);
    look = {}, wish = 0;
}

void report(const Report& what) {
    grudges::seen(what);
    if (!inWorld || (int)what.kind < 0 || what.kind >= Kind::Count) return;
    Call c{0, host && what.who ? std::to_string(what.who) : mine, (Deed)what.kind, spot(what.at), what.stars, what.delay, what.seen};
    if (host) return options.enabled ? take(c) : void();
    Request r;
    r.what = Request::Tell, r.call = c;
    request(r);
}

void reportAll(Report what, float reach) {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &all);
    bool any = false;
    for (Object* p : il::list(all)) {
        Vec3 at = il::alive(p) ? il::value(il::call(il::call(p, "get_transform"), "get_position"), Vec3{}) : Vec3{1e6f, 0, 0};
        if (std::hypot(at.x - what.at.x, at.z - what.at.z) > reach) continue;
        what.who = robbery::codeOf(p), any = true;
        if (what.who) report(what);
    }
    if (!any) what.who = 0, report(what);
}

int stars() {
    Object* player = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "Local", &player);
    Object* data = inWorld && il::alive(player) ? il::get<Object*>(player, "CrimeData", nullptr) : nullptr;
    return il::alive(data) ? il::value(il::call(data, "get_CurrentPursuitLevel"), 0) : 0;
}

int bounty() {
    if (host) return options.bounties ? owed(book, mine) : 0;
    auto it = board.debts.find(mine);
    return it == board.debts.end() ? 0 : it->second;
}

void addBounty(int amount, const std::string& why) {
    if (!inWorld) return;
    if (host) return raise(mine, amount, why);
    Request r;
    r.what = Request::Raise, r.amount = std::min(amount, 2000);
    if (amount > 0) request(r);
}

void pay(int amount) {
    std::lock_guard g(lock);
    wish = amount;
}

static bool covers() { return shownOpen; }
void close() { shownOpen = false; }
static bool pressed(int vk) {
    if (vk != options.key || !(openable || demoOnly) || shownOpen) return false;
    return shownOpen = true;
}

static void draw() {
    static float shown;
    shown += ((shownOpen ? 1.f : 0.f) - shown) * std::min(1.f, ImGui::GetIO().DeltaTime * 13);
    if (!shownOpen && shown < 0.01f) shown = 0;
    if (shown <= 0) return;
    Look l;
    {
        std::lock_guard g(lock);
        l = look;
    }
    ui::G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    panel(l, shown);
}

static void settings() {
    auto now = [] { return std::vector<int>{options.enabled, options.roadblocks, options.bounties, options.plain, options.swat, options.heli, options.key}; };
    auto before = now();
    optionRows();
    if (now() != before) dirty = true;
}

static void demo() {
    char text[8] = {};
    GetEnvironmentVariableA("LEET_POLICE", text, sizeof text);
    if (!text[0] || demoOnly) return;
    demoOnly = shownOpen = true;
    std::lock_guard g(lock);
    look = {true, true, true, false, std::atoi(text), 0, 5400, ""};
}
}

namespace police {
using namespace crime;

static std::optional<market::Book> readBook() {
    std::error_code e;
    if (!std::filesystem::exists(file(), e)) return e ? std::nullopt : std::optional<market::Book>(market::Book{});
    std::ifstream f(file());
    if (!f) return std::nullopt;
    market::Book all = market::parse(f);
    return f.bad() ? std::nullopt : std::optional<market::Book>(std::move(all));
}

static bool writeBook(const market::Book& all) {
    auto fresh = file();
    fresh += L".new";
    {
        std::ofstream f(fresh, std::ios::trunc);
        market::format(all, f);
        f.flush();
        if (!f) return false;
    }
    std::error_code e;
    std::filesystem::rename(fresh, file(), e);
    return !e;
}

void worldOpened(const std::string& key, unsigned long long worldTime) {
    auto all = readBook();
    if (!all || !bank() || !calendar()) return logf("police: bounties are off, state readable %d", all.has_value());
    storable = writeBook(*all);
    auto it = all->find(key);
    std::string text = it == all->end() ? "" : market::current(it->second, worldTime);
    book = {};
    bool known = !text.empty() && unpack(text, book);
    if (!text.empty() && !known) return logf("police: bounties are off, the state of this world makes no sense");
    resolve(book, balance());
    loaded = true;
    logf("police: bounties %s, %d people", known ? "read" : "new", (int)book.debts.size());
}

void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime) {
    if (!loaded) return;
    settle(book, billed);
    auto all = readBook();
    storable = false;
    if (!all) return logf("police: bounties could not be read before the save");
    market::Saved& saved = (*all)[key];
    if (saved.stamp) saved.kept = std::string(market::current(saved, worldTime));
    saved.fresh = pack(book), saved.stamp = stamp;
    storable = writeBook(*all);
    if (!storable) logf("police: bounties could not be written");
}

void afterSave(const std::string& key, unsigned long long worldTime) {
    auto all = readBook();
    if (!all) return;
    auto it = all->find(key);
    if (it == all->end() || !it->second.stamp || worldTime < it->second.stamp) return;
    it->second = {it->second.fresh, "", 0};
    writeBook(*all);
}
}

extern const Module policeModule;
const Module policeModule{.name = "Police", .load = crime::load, .save = crime::save, .enter = crime::enter, .tick = crime::tick, .leave = crime::leave, .draw = crime::draw, .settings = crime::settings, .covers = crime::covers, .close = crime::close, .key = crime::pressed, .demo = crime::demo};
