#include "defence.hpp"
#include "il2cpp.hpp"
#include "jobs.hpp"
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
#include <sstream>
#include <utility>

namespace defence {
namespace fs = std::filesystem;
Options options;

static State& state = *new State;
static bool loaded, storable, host, known;
static float unready;
static int toldRaid, toldEnd;
static std::mutex lock;
static std::vector<std::string>& wanted = *new std::vector<std::string>;
static std::shared_ptr<const View> shared = std::make_shared<View>();
static std::string note;
static bool noteGood = true;
static std::atomic<bool> dirty{false};
static Vec3 here;
static float closing;

std::shared_ptr<const View> view() {
    std::lock_guard g(lock);
    return shared;
}
void ask(const std::string& line) {
    std::lock_guard g(lock);
    wanted.push_back(line);
}
static void say(const std::string& line, bool good) { note = line, noteGood = good; }

static Object* bank() { return il::singleton(il::cls("ScheduleOne.Money", "MoneyManager")); }
static Object* clockNow() { return il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager")); }
static float balance() { return bank() ? il::value(il::call(bank(), "get_onlineBalance"), 0.f) : 0; }
static int day() { return clockNow() ? il::value(il::call(clockNow(), "get_ElapsedDays"), 0) : 0; }
static int minute() {
    int now = clockNow() ? il::value(il::call(clockNow(), "get_CurrentTime"), 0) : 0;
    return day() * dayMinutes + now / 100 * 60 + now % 100;
}
static bool saving() {
    Object* manager = il::singleton(il::cls("ScheduleOne.Persistence", "SaveManager"));
    return !manager || il::value(il::call(manager, "get_IsSaving"), true);
}
static Often often() { return (Often)std::clamp(options.often.load(), 0, (int)Often::Count - 1); }

static fs::path optionFile() { return fs::path(gameDir()) / L"leet-defence.ini"; }
static fs::path bookFile() { return fs::path(gameDir()) / L"leet-defence-worlds.ini"; }

static void load() {
    std::ifstream f(optionFile());
    for (std::string line; std::getline(f, line);) {
        if (line.rfind("raids=", 0) == 0) options.often = std::clamp(std::atoi(line.c_str() + 6), 0, (int)Often::Count - 1);
        if (line.rfind("robbers=", 0) == 0) options.robbers = line == "robbers=1";
        if (line.rfind("friends=", 0) == 0) options.friends = line == "friends=1";
        if (line.rfind("siren=", 0) == 0) options.siren = line == "siren=1";
    }
}
static void save() { std::ofstream(optionFile()) << "raids=" << options.often << "\nfriends=" << options.friends << "\nsiren=" << options.siren << "\nrobbers=" << options.robbers << '\n'; }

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
    if (!book || !bank() || !clockNow()) return logf("defence: closed, state readable %d, bank %d, clock %d", book.has_value(), bank() != nullptr, clockNow() != nullptr);
    storable = writeBook(*book);
    auto it = book->find(key);
    bool old = it != book->end() && unpack(market::current(it->second, worldTime), state);
    if (!old) state = {}, state.seed = std::random_device{}() | 1u;
    resolve(state, balance(), day());
    toldEnd = state.last.id, toldRaid = 0;
    loaded = known = true;
    logf("defence: %s, %d properties set up, next raid minute %d", old ? "state read" : "new", (int)state.sites.size(), state.due);
}

static bool billed(const std::string& name) {
    auto all = bank() ? il::list(il::get<Object*>(bank(), "_ledger", nullptr)) : std::vector<Object*>{};
    return std::any_of(all.rbegin(), all.rend(), [&](Object* t) { return il::text(il::get<Object*>(t, "transaction_Name", nullptr)) == name; });
}
static void settle() {
    if (state.charge.number && billed(billOf(state.charge))) paid(state), logf("defence: a payment went through");
}

void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime) {
    if (!loaded) return;
    settle();
    auto book = readBook();
    storable = false;
    if (!book) return logf("defence: state could not be read before the save");
    market::Saved& mine = (*book)[key];
    if (mine.stamp) mine.kept = std::string(market::current(mine, worldTime));
    mine.fresh = pack(state), mine.stamp = stamp;
    storable = writeBook(*book);
    if (!storable) logf("defence: state could not be written");
}

void afterSave(const std::string& key, unsigned long long worldTime) {
    auto book = loaded ? readBook() : std::nullopt;
    if (!book) return;
    auto it = book->find(key);
    if (it == book->end() || !it->second.stamp || worldTime < it->second.stamp) return;
    it->second = {it->second.fresh, "", 0};
    writeBook(*book);
}

static bool charge() {
    float amount = -state.charge.price, one = 1;
    bool ok = false;
    il::call(bank(), "CreateOnlineTransaction", {il::str(billOf(state.charge)), &amount, &one, il::str("")}, nullptr, &ok);
    logf("defence: %s for %.0f, charge %s", state.charge.what.c_str(), state.charge.price, ok ? "sent" : "failed");
    if (ok || billed(billOf(state.charge))) return true;
    if (state.charge.what == "wages") state.paidDay = state.charge.day, state.charge = {};
    else unpaid(state);
    return false;
}

static Answer purchase(const std::string& what, const std::string& code) {
    if (!loaded || !storable || saving()) return {false, "Try again in a moment"};
    if (codeOf(code) != code || doorsOf(code).empty()) return {false, "Nothing can be set up there"};
    Answer r = buy(state, what, code, balance(), day());
    if (r.ok && !charge()) return {false, "The payment did not work, nothing was taken"};
    return r;
}

static Answer perform(const std::string& line, bool mine) {
    std::istringstream in(line);
    std::string verb, a, b;
    in >> verb >> a >> b;
    if (!loaded) return {false, "Closed right now"};
    if (!mine && (!options.friends || verb == "crew" || verb == "colour")) return {false, "Only the host can do that"};
    if (verb == "buy") return purchase(a, b);
    if (verb == "fire") return dismiss(state, a) ? Answer{true, "The guard has left"} : Answer{false, "Not right now"};
    if (verb == "house" && codeOf(a) == a && !a.empty()) {
        Site& site = place(state, a);
        site.safehouse = !site.safehouse;
        return {true, site.safehouse ? "This is a safehouse now" : "No longer a safehouse"};
    }
    if (verb == "wall" || verb == "trophy") return mark(state, a, verb == "wall") ? Answer{true, "Changed"} : Answer{false, "No room for more"};
    if (verb == "crew") return state.crew = cleanName(line.size() > 5 ? line.substr(5) : ""), Answer{true, "Crew name saved"};
    if (verb == "colour") return state.colour = std::clamp(std::atoi(a.c_str()), 0, colours - 1), Answer{true, ""};
    return {false, "Not possible"};
}

static void obey() {
    std::vector<std::string> now;
    {
        std::lock_guard g(lock);
        now.swap(wanted);
    }
    for (auto& line : now) {
        if (!host) {
            crew::ask(line), say("Asked the host", true);
            continue;
        }
        Answer r = perform(line, true);
        say(r.text, r.ok);
    }
}

static bool free(const Frame& f) {
    return f.focused && !f.paused && !f.covered && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 1) == 0;
}

static std::string target(float& stock, int& count) {
    std::string best;
    auto all = homes(here, true);
    count = (int)all.size(), stock = 0;
    for (auto& h : all)
        if (h.doors && h.stock > stock) stock = h.stock, best = h.code;
    return stock >= 500 ? best : "";
}

static int sized(int strength) { return heist::crewSize(strength, rankNow(), options.robbers == 1); }

static void plan() {
    static DWORD last;
    if (state.raid.active() || GetTickCount() - last < 20000) return;
    last = GetTickCount();
    float stock = 0;
    int count = 0;
    std::string code = target(stock, count);
    if (schedule(state, often(), minute(), !code.empty())) logf("defence: next raid in %d game minutes", state.due - minute());
    if (code.empty() || !npcs::ready() || !dueNow(state, often(), minute())) return;
    int strength = strengthFor(count, stock);
    Answer r = start(state, often(), code, strength, minute(), sized(strength));
    logf("defence: %s", r.text.c_str());
}

void raid(const std::string& property, int strength) {
    if (!host || !loaded || !npcs::ready() || saving()) return;
    std::string code = codeOf(property);
    if (code.empty() || doorsOf(code).empty()) return;
    Answer r = start(state, often(), code, strength, minute(), sized(strength));
    logf("defence: a raid was asked for: %s", r.text.c_str());
}
bool raided() { return state.raid.active(); }

static void collect() {
    Result& r = state.last;
    raidOver();
    std::string more = r.end == End::Robbed && r.extra ? takeFrom(r.site, r.extra, state.seed ^ (unsigned)r.id * 2654435761u) : "";
    if (!more.empty()) r.lost += (r.lost.empty() ? "" : ", ") + more;
    logf("defence: raid %d over, end %d, %s, %d lots, %d bags to give back", r.id, (int)r.end, r.live ? "played out" : "worked out", r.lots, (int)state.owed.size());
}

static void giveBack(float dt) {
    static float wait;
    if (state.owed.empty() || state.raid.active() || (wait += dt) < 4) return;
    wait = 0;
    for (size_t i = 0; i < state.owed.size(); i++) {
        std::string at = nameOf(state.owed[i].site);
        int back = putBack(state.owed[i]);
        if (!back) continue;
        std::string what = std::to_string(back) + " " + (state.owed[i].name.empty() ? "product" : state.owed[i].name);
        gaveBack(state, i, back);
        return notice("Back in storage", what + ", " + at);
    }
}

static void hostStep(const Frame& f, float dt) {
    if (saving()) return;
    settle();
    for (auto& line : crew::asked()) perform(line, false);
    for (auto& code : guardsDown()) guardDown(state, code), notice("Guard down", nameOf(code));
    if (bool had = std::any_of(state.sites.begin(), state.sites.end(), [](auto& s) { return s.guards > 0; }); newDay(state, balance(), day())) charge();
    else if (had && std::none_of(state.sites.begin(), state.sites.end(), [](auto& s) { return s.guards > 0; })) text("I could not be paid today. Your guards have left.");
    plan();
    crewTick(dt), giveBack(dt);
    if (!state.raid.active()) return;
    if (often() == Often::Off) return cancel(state), raidOver();
    bool ready = npcs::ready();
    unready = ready ? 0 : unready + dt;
    Now now;
    now.able = unready < 60;
    now.calm = free(f) && !anyoneAsleep() && (!now.able || (ready && !crew::anyoneBusy()));
    now.present = someoneNear(state.raid.site, state.raid.live ? 60.f : 45.f);
    if (state.raid.stage == Stage::Fight && state.raid.live) {
        Report r = crewStep(state, now.calm, dt);
        now.failed = r.failed, now.phase = r.phase, now.how = r.how, now.standing = r.standing, now.planned = r.planned, now.door = r.door;
        state.raid.x = r.at.x, state.raid.y = r.at.y, state.raid.z = r.at.z;
    }
    if (step(state, now, dt)) collect();
}

static std::string clockText(float seconds) {
    int s = std::max(0, (int)seconds);
    char out[16];
    snprintf(out, sizeof out, "%d:%02d", s / 60, s % 60);
    return out;
}

static std::string warning(const Raid& r) {
    std::string line = "A crew of " + std::to_string(r.people) + " is on its way to " + nameOf(r.site) + ". You have about " + clockText(r.left) + ".";
    const Site* site = siteOf(state, r.site);
    return line + (site && site->standing() ? " Your guards are ready." : " Get there or they will help themselves.");
}

static std::string ending(const Result& r) {
    std::string at = nameOf(r.site);
    if (r.end == End::Spared) return "They turned around before they reached " + at + ". Nothing is missing.";
    if (r.end == End::Held) return (r.live ? "They are gone. Nothing is missing from " : "Your defences held them off. Nothing is missing from ") + at + ".";
    if (r.lost.empty()) return "They got into " + at + " but found nothing to carry off.";
    return "They got away from " + at + " with " + r.lost + ". The rest is still there.";
}

static void tell() {
    const Raid& r = state.raid;
    if (r.active() && r.id != toldRaid) {
        toldRaid = r.id;
        text(warning(r));
        notice("Raid warning", nameOf(r.site));
    }
    if (state.last.id > toldEnd) {
        toldEnd = state.last.id;
        text(ending(state.last));
        notice(state.last.end == End::Robbed ? "Raid lost" : "Raid over", nameOf(state.last.site));
        closing = 9;
    }
    if (!r.active() || doorsOf(r.site).empty()) return mapMark(nullptr, "");
    bool moving = r.live && (r.phase == heist::Phase::Coming || r.phase == heist::Phase::Fleeing) && (r.x || r.z);
    Vec3 at = moving ? Vec3{r.x, r.y, r.z} : doorsOf(r.site)[0].at;
    mapMark(&at, (moving ? "Robbers: " : "Raid: ") + nameOf(r.site));
}

static void banner(const Frame& f) {
    using heist::Phase;
    const Raid& r = state.raid;
    RaidSeen v;
    closing = std::max(0.f, closing - f.dt);
    if (!r.active()) {
        if (closing <= 0 || !state.last.id) return setRaid({});
        v.on = v.over = true, v.phase = Phase::Over, v.name = nameOf(state.last.site), v.lost = state.last.end == End::Robbed ? state.last.lost : "";
        v.line = state.last.end == End::Robbed ? "They got away" : state.last.end == End::Spared ? "They turned around" : "They are gone";
        return setRaid(v);
    }
    v.on = true, v.name = nameOf(r.site), v.people = r.people, v.standing = r.standing, v.bags = r.bags, v.lost = r.lost, v.phase = r.phase;
    v.coming = r.stage == Stage::Warned, v.left = r.left;
    v.line = v.coming ? "On their way" : !r.live ? "They are there, nobody is home" : heist::lineOf(r.phase);
    if (v.line.empty()) v.line = heist::lineOf(Phase::Coming);
    auto& doors = doorsOf(r.site);
    Vec3 at = r.live && (r.x || r.z) ? Vec3{r.x, r.y, r.z} : doors.empty() ? here : doors[0].at;
    jobs::Mark m = jobs::project(f, {at.x, at.y, at.z});
    v.shown = m.shown, v.x = m.x, v.y = m.y, v.away = std::hypot(at.x - here.x, at.z - here.z);
    Vec3 ahead = il::value(il::call(il::call(f.camera, "get_transform"), "get_forward"), Vec3{0, 0, 1});
    v.turn = std::atan2(at.x - here.x, at.z - here.z) - std::atan2(ahead.x, ahead.z);
    setRaid(v);
}

static Seen seen(const Home& h) {
    const Site* known = siteOf(state, h.code);
    const Site s = known ? *known : Site{};
    return {h.code, h.name, odds(s), "", s.alarm, s.door, s.camera, s.safehouse, s.guards, s.down, h.doors, h.stock, h.away, s.grade};
}

static void publish() {
    View v;
    v.ready = known && (storable || !host), v.host = host, v.note = note, v.good = noteGood, v.balance = balance();
    for (auto& h : homes(here, true)) v.homes.push_back(seen(h));
    std::sort(v.homes.begin(), v.homes.end(), [](auto& a, auto& b) { return a.away < b.away; });
    v.trophies = trophies(state), v.crew = state.crew, v.colour = state.colour, v.held = state.held, v.robbed = state.robbed, v.members = crew::members();
    ShelfHere shelf = safehouse::shelfNear(here);
    if (const Site* site = siteOf(state, shelf.site); site && site->safehouse) v.shelf = shelf.id, v.shelfSite = nameOf(shelf.site), v.wall = isWall(state, shelf.id), v.trophyShelf = isTrophyShelf(state, shelf.id);
    v.raid = state.raid.active(), v.fight = state.raid.stage == Stage::Fight, v.left = state.raid.left, v.raidName = v.raid ? nameOf(state.raid.site) : "";
    auto fresh = std::make_shared<const View>(std::move(v));
    std::lock_guard g(lock);
    shared = fresh;
}

static void enter(const Frame& f) {
    state = {}, loaded = storable = known = false, host = f.host;
    closing = 0, unready = 0, toldRaid = toldEnd = 0;
    say("", true);
    worldEnter();
}

static void hear() {
    std::string line;
    if (!crew::receive(line) || !unpack(line, state)) return;
    if (!known) toldEnd = state.last.id;
    known = true;
}

static void tick(const Frame& f) {
    static float gathered, shareWait;
    if (dirty.exchange(false)) save();
    if (!il::alive(f.player)) return;
    here = il::value(il::call(il::call(f.player, "get_transform"), "get_position"), Vec3{});
    appTick(f);
    cameraTick(f.dt);
    if (known) banner(f);
    if ((gathered += f.dt) < 0.25f) return;
    float dt = std::exchange(gathered, 0.f);
    crew::busy(!free(f));
    obey();
    if (host && loaded) hostStep(f, dt);
    if (!host) hear();
    riflesTick(dt);
    if (!known) return;
    if (host) guardsTick(state, dt);
    calmTick(host, dt);
    gearTick(state, dt);
    safehouse::tick(state, here);
    tell();
    if (host && (shareWait += dt) > 1) shareWait = 0, crew::publish(pack(state, true));
    static float shown;
    if (screen().open && (shown += dt) > 0.4f) shown = 0, publish();
}

static void leave() {
    loaded = known = false;
    state = {};
    calmClear(), riflesLeave(), worldLeave(), phoneLeave(), appLeave(), cameraLeave(), removeGear(), safehouse::leave(), crew::clear();
    setRaid({});
    std::lock_guard g(lock);
    wanted.clear();
    shared = std::make_shared<View>();
}

static void draw() {
    ui::G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    raidDraw();
    appDraw();
}

static void settings() {
    int now = options.often, robbers = options.robbers;
    bool friends = options.friends, siren = options.siren;
    ui::gameDropdown("Raids on your property", {"Off", "Rare", "Normal"}, now);
    ui::gameDropdown("Number of robbers", {"Normal, four to six", "More, six to eight"}, robbers);
    ui::gameTick("Friends can buy and change defences", friends);
    ui::gameTick("Alarm siren", siren);
    ui::hintText("Only the host's choice counts for raids. A raid never takes more than 15% of the product in one property.");
    if (now == options.often && robbers == options.robbers && friends == options.friends && siren == options.siren) return;
    options.often = now, options.robbers = robbers, options.friends = friends, options.siren = siren, dirty = true;
}

static bool covers() { return screen().open; }
}

extern const Module defenceModule;
const Module defenceModule{.name = "Raids", .load = defence::load, .save = defence::save, .enter = defence::enter, .tick = defence::tick, .leave = defence::leave, .draw = defence::draw, .settings = defence::settings, .covers = defence::covers, .close = defence::appClose};
