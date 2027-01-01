#include "fines.hpp"
#include "drinks.hpp"
#include "fines_core.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include "moves.hpp"
#include "servers.hpp"
#include "style.hpp"
#include "weapons.hpp"
#include "worlds.hpp"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>

namespace fines {
static constexpr const char *noticeKey = "leet.fines", *replyKey = "leet.fine";
static constexpr float tickEvery = 0.25f, obeyTime = 6;

struct Suspect {
    Case state;
    std::string item;
    int value = 0;
    float gulped = 99, chased = 0;
    bool forced = false, obeyed = false;
    Vec3 stoppedAt{};
    il::Held officer;
};
struct Panel {
    bool shown = false;
    int amount = 0;
    float abv = 0, left = 0;
};

static std::map<std::string, Suspect> suspects;
static Book book;
static std::mutex lock;
static Panel panel;
static int reply;
static bool covered = true, dirty, localRun;
static Notice seen;
static il::Held chasing;
static float since;
static uint64_t cleared;
static std::string published;

static Class* cPolice() { return il::cls("ScheduleOne.Police", "PoliceOfficer"); }
static Class* cLobbies() { return il::cls("Steamworks", "SteamMatchmaking"); }
static Object* one(const char* space, const char* name) { return il::singleton(il::cls(space, name)); }
static float apart(Vec3 a, Vec3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
static std::string codeOf(Object* player) { return il::text(il::call(player, "get_PlayerCode")); }
static Object* crimes(Object* player) { return il::get<Object*>(player, "CrimeData", nullptr); }
static int pursuit(Object* player) { return crimes(player) ? il::value(il::call(crimes(player), "get_CurrentPursuitLevel"), 0) : 0; }
static Vec3 placeOf(Object* component) {
    Object* t = il::alive(component) ? il::call(component, "get_transform") : nullptr;
    return t ? il::value(il::call(t, "get_position"), Vec3{}) : Vec3{};
}
static int today() { return il::value(il::call(one("ScheduleOne.GameTime", "TimeManager"), "get_ElapsedDays"), 0); }
static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-fines.ini"; }

static uint64_t lobbyId() {
    Object* l = one("ScheduleOne.Networking", "Lobby");
    return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0;
}

static std::vector<Object*> players() {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &all);
    return il::list(all);
}

static void load() {
    std::ifstream f(file());
    std::stringstream text;
    text << f.rdbuf();
    book = decode(text.str());
}
static void save() { std::ofstream(file()) << encode(book); }
static std::string recordOf(const std::string& code) { return worlds::active() + "/" + code; }

static bool atHome(Object* player) {
    Object* home = il::call(player, "get_CurrentProperty");
    return il::alive(home) && il::value(il::call(home, "get_IsOwned"), false);
}

static bool closed(const std::string& id, int value) {
    const drinks::Bottle* b = drinks::bottleOf(id);
    return b && value >= b->servings;
}

static void hold(Suspect& s, Object* player, Sight& sight) {
    Object* item = il::call(player, "GetEquippedItem");
    std::string id = item ? weapons::idOf(item) : "";
    float abv = 0;
    int value = item ? il::get<int>(item, "Value", 0) : 0;
    bool drink = !id.empty() && (drinks::bottleOf(id) || drinks::cocktailOf(id));
    if (drink) abv = drinks::abvOf(id, value);
    if (drink && id == s.item && value < s.value) s.gulped = 0;
    s.item = drink ? id : "", s.value = value;
    sight.abv = abv;
    sight.drinking = drink && s.gulped < 6;
    sight.open = drink && !closed(id, value);
}

static bool sees(Object* officer, Object* player, Vec3 head) {
    if (!il::value(il::call(officer, "get_IsConscious"), false) || !il::value(il::call(officer, "ShouldNoticeGeneralCrime", {player}), false)) return false;
    if (il::value(il::call(officer, "get_IgnorePlayers"), false)) return false;
    Object* mind = il::call(officer, "get_Awareness");
    Object* cone = il::alive(mind) ? il::get<Object*>(mind, "VisionCone", nullptr) : nullptr;
    bool through = false;
    return il::alive(cone) && il::value(il::call(cone, "IsPointWithinSight", {&head, &through, nullptr}), false);
}

static void look(Suspect& s, Object* player, Vec3 at, Sight& sight) {
    Object* all = nullptr;
    il::getStatic(cPolice(), "Officers", &all);
    Vec3 head{at.x, at.y + 0.6f, at.z};
    sight.distance = sightRange;
    for (Object* officer : il::list(all)) {
        float away = il::alive(officer) ? apart(placeOf(officer), at) : sightRange;
        if (away >= sight.distance || !sees(officer, player, head)) continue;
        sight.seen = true, sight.distance = away;
        s.officer.set(officer);
    }
}

static void face(Suspect& s, Vec3 at) {
    Object* move = il::alive(s.officer.object) ? il::call(s.officer.object, "get_Movement") : nullptr;
    if (!il::alive(move)) return;
    float quick = 0.3f;
    il::call(move, "Stop");
    il::call(move, "FacePoint", {&at, &quick});
}

static void force(Suspect& s, Object* player) {
    int level = 2;
    bool all = true;
    s.forced = true;
    logf("fines: the host starts the chase itself");
    il::call(crimes(player), "SetPursuitLevel", {&level});
    if (il::alive(s.officer.object)) il::call(s.officer.object, "BeginFootPursuit_Networked", {il::str(codeOf(player)), &all});
}

static void note(const std::string& code, Suspect& s, Event e, Vec3 at) {
    if (e == Event::None) return;
    static const char* names[] = {"none", "stopped", "paid", "running", "over"};
    logf("fines: a player is %s, $%d, offence %d", names[(int)e], s.state.amount, s.state.count);
    if (e == Event::Stop) s.stoppedAt = at, book[recordOf(code)] = {s.state.count, s.state.day}, save();
    if (e == Event::Flee) s.chased = 0, s.forced = s.obeyed = false;
    dirty = true;
}

static void judge(Object* player, float dt) {
    if (!il::alive(player) || !crimes(player)) return;
    std::string code = codeOf(player);
    if (code.empty()) return;
    auto [it, fresh] = suspects.try_emplace(code);
    Suspect& s = it->second;
    if (fresh) s.state.serial = int(std::time(nullptr) % 1000000);
    if (fresh)
        if (auto old = book.find(recordOf(code)); old != book.end()) s.state.count = old->second.count, s.state.day = old->second.day;
    Vec3 at = placeOf(player);
    Sight sight;
    s.gulped += dt;
    hold(s, player, sight);
    sight.wanted = pursuit(player) != 0;
    bool waiting = s.state.phase == Phase::Clear || s.state.phase == Phase::Noticed;
    if (sight.open && waiting && rules::fines() > 0 && !atHome(player)) look(s, player, at, sight);
    note(code, s, step(s.state, sight, apart(at, s.stoppedAt), today(), rules::fines(), dt), at);
    if (s.state.phase == Phase::Stopped) face(s, at);
    if (s.state.phase != Phase::Fleeing) return;
    s.chased += dt;
    if (!sight.wanted && !s.forced && !s.obeyed && s.chased > obeyTime) force(s, player);
    s.obeyed |= sight.wanted;
}

static std::vector<Notice> notices() {
    std::vector<Notice> all;
    for (auto& [code, s] : suspects)
        if (s.state.phase == Phase::Stopped || s.state.phase == Phase::Fleeing) all.push_back({code, s.state.phase, s.state.serial, s.state.amount, s.item.empty() ? 0 : drinks::abvOf(s.item, s.value)});
    return all;
}

static void readReplies() {
    uint64_t lobby = lobbyId();
    if (!lobby) return;
    for (auto& [code, s] : suspects) {
        if (s.state.phase != Phase::Stopped) continue;
        uint64_t who = strtoull(code.c_str(), nullptr, 10);
        std::istringstream in(who ? il::text(il::callStatic(cLobbies(), "GetLobbyMemberData", {&lobby, &who, il::str(replyKey)})) : "");
        int serial = 0, paid = 0;
        if (in >> serial >> paid && serial == s.state.serial) note(code, s, answer(s.state, paid == 1), s.stoppedAt);
    }
}

static void hostTick(float dt) {
    for (Object* p : players()) judge(p, dt);
    readReplies();
    std::string text = pack(notices());
    if (!lobbyId() || (!dirty && text == published)) return;
    dirty = false, published = text;
    servers::share(noticeKey, text);
}

static void tell(const std::string& title, const std::string& line) {
    Object* phone = one("ScheduleOne.UI.Phone.Messages", "MessagesApp");
    Object* icon = phone ? il::get<Object*>(phone, "AppIcon", nullptr) : nullptr;
    float time = 5;
    bool sound = true;
    il::call(one("ScheduleOne.UI", "NotificationsManager"), "SendNotification", {il::str(title), il::str(line), icon, &time, &sound});
}

static Object* nearest(Object* player) {
    Vec3 at = placeOf(player);
    float away = 0;
    bool awake = true;
    Object* officer = il::callStatic(cPolice(), "GetNearestOfficer", {&at, &away, &awake});
    return il::alive(officer) && away < 40 ? officer : nullptr;
}

static void shout(Object* player, const std::string& text) {
    Object* officer = nearest(player);
    Object* voice = officer ? il::call(officer, "get_DialogueHandler") : nullptr;
    float time = 5;
    if (il::alive(voice)) il::call(voice, "ShowRawWorldspaceText", {il::str(text), &time});
}

static void resist(Object* player) {
    int level = 2, quantity = 1;
    bool all = true, ok = false;
    Object* crime = il::create(il::cls("ScheduleOne.Law", "FailureToComply"));
    Object* data = crimes(player);
    if (crime) il::call(crime, ".ctor"), il::call(data, "AddCrime", {crime, &quantity});
    il::call(data, "SetPursuitLevel", {&level}, nullptr, &ok);
    Object* officer = nearest(player);
    chasing.set(officer);
    if (officer) il::call(officer, "BeginFootPursuit_Networked", {il::str(codeOf(player)), &all});
    logf("fines: chase started, level %s, officer %s", ok ? "ok" : "failed", officer ? "ok" : "none near");
}

static bool pay(int amount) {
    Object* bank = one("ScheduleOne.Money", "MoneyManager");
    if (!bank) return false;
    Bill b = split(amount, il::value(il::call(bank, "get_cashBalance"), 0.f), il::value(il::call(bank, "get_onlineBalance"), 0.f));
    if (!b.ok) return false;
    float cash = -b.cash, online = -b.bank, count = 1;
    bool show = true, sound = true;
    if (b.cash > 0) il::call(bank, "ChangeCashBalance", {&cash, &show, &sound});
    if (b.bank > 0) il::call(bank, "CreateOnlineTransaction", {il::str("Fine"), &online, &count, il::str("Drinking in public")});
    logf("fines: paid $%d, $%.0f cash and $%.0f from the bank", amount, b.cash, b.bank);
    return true;
}

static void send(bool host, const std::string& code, int serial, bool paid) {
    if (host) {
        Suspect& s = suspects[code];
        if (s.state.serial == serial) note(code, s, answer(s.state, paid), s.stoppedAt);
        return;
    }
    uint64_t lobby = lobbyId();
    std::string text = std::to_string(serial) + (paid ? " 1" : " 0");
    if (lobby) il::callStatic(cLobbies(), "SetLobbyMemberData", {&lobby, il::str(replyKey), il::str(text)});
}

static void showPanel(const Notice& n) {
    std::lock_guard g(lock);
    panel = {true, n.amount, n.abv, patience};
    reply = 0;
}
static void hidePanel() {
    std::lock_guard g(lock);
    panel.shown = false;
    reply = 0;
}

static void settle(const Frame& f, int wish) {
    bool paid = wish == 1 && pay(seen.amount);
    if (wish == 1 && !paid) tell("You cannot pay", "$" + std::to_string(seen.amount) + " fine");
    if (paid) tell("Fine paid", "$" + std::to_string(seen.amount));
    shout(f.player, paid ? "Put that away and move along." : "Stop right there!");
    hidePanel();
    send(f.host, seen.code, seen.serial, paid);
}

static void follow(const Frame& f, const Notice& now) {
    bool fresh = now.serial != seen.serial || now.phase != seen.phase;
    if (!fresh) return;
    seen = now;
    if (now.phase == Phase::Stopped) {
        showPanel(now);
        tell("Drinking in public", "$" + std::to_string(now.amount) + " fine");
        shout(f.player, "Hey! No drinking out here. That is a fine.");
    } else hidePanel();
    if (now.phase == Phase::Fleeing && !localRun) localRun = true, resist(f.player);
    if (now.phase != Phase::Fleeing) localRun = false;
}

static Notice mineOf(const Frame& f) {
    std::string code = codeOf(f.player);
    std::vector<Notice> all = f.host ? notices() : unpack(servers::shared(noticeKey));
    for (auto& n : all)
        if (n.code == code) return n;
    Notice none;
    none.code = code, none.serial = seen.serial;
    return none;
}

static void tackled(Object* player) {
    static bool told;
    if (!localRun) return told = false, void();
    if (Object* officer = chaser()) moves::chase(officer, 2);
    if (told || !moves::caught()) return;
    told = true;
    shout(player, "Got you!");
    logf("fines: tackled while running from a fine");
}

static void ownTick(const Frame& f) {
    if (uint64_t lobby = lobbyId(); lobby && lobby != cleared && !f.host) {
        cleared = lobby;
        il::callStatic(cLobbies(), "SetLobbyMemberData", {&lobby, il::str(replyKey), il::str("")});
    }
    follow(f, mineOf(f));
    if (chasing.object && !running()) chasing.set(nullptr);
    tackled(f.player);
    int wish;
    {
        std::lock_guard g(lock);
        wish = panel.shown ? reply : 0;
        reply = 0;
    }
    if (wish) settle(f, wish);
}

static void enter(const Frame&) {
    suspects.clear(), published.clear();
    seen = {}, since = 0, localRun = false, dirty = true, cleared = 0;
    chasing.set(nullptr);
    hidePanel();
}

static void tick(const Frame& f) {
    covered = f.covered || f.paused;
    {
        std::lock_guard g(lock);
        if (panel.shown) panel.left = std::max(0.f, panel.left - f.dt);
    }
    if ((since += f.dt) < tickEvery || !il::alive(f.player)) return;
    if (f.host) hostTick(since);
    since = 0;
    ownTick(f);
}

static void leave() {
    for (auto& [code, s] : suspects) s.officer.set(nullptr);
    suspects.clear();
    chasing.set(nullptr);
    seen = {}, localRun = false;
    hidePanel();
}

bool running() { return localRun; }
bool running(Object* player) {
    auto it = il::alive(player) ? suspects.find(codeOf(player)) : suspects.end();
    return it != suspects.end() && it->second.state.phase == Phase::Fleeing;
}
Object* chaser() { return localRun && il::alive(chasing.object) ? chasing.object : nullptr; }

static bool key(int vk) {
    std::lock_guard g(lock);
    if (!panel.shown || covered || (vk != 'Y' && vk != 'N')) return false;
    reply = vk == 'Y' ? 1 : 2;
    return true;
}

static void draw() {
    using namespace ui;
    Panel p;
    {
        std::lock_guard g(lock);
        p = panel;
    }
    if (!p.shown || covered) return;
    G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    float w = 392 * G, h = 126 * G;
    Slot s = slot("fine", ui::Place::Lower, {w, h}, 85);
    if (!s) return;
    ImDrawList* d = hudBox(s);
    float x = s.at.x, y = s.at.y, middle = x + w / 2;
    char about[64];
    snprintf(about, sizeof about, p.abv > 0 ? "Open drink, %.4g%% ABV" : "Open drink", p.abv);
    hudText(d, {middle, y + 22 * G}, "Fine for drinking in public: " + ui::money(p.amount), 18, 0xFFFFFF, 0.5f);
    hudText(d, {middle, y + 45 * G}, about, 14, 0xBCBCBC, 0.5f);
    auto button = [&](float left, const char* key, const char* text, unsigned color) {
        ImVec2 a{x + left * G, y + 64 * G}, b{a.x + 176 * G, a.y + 36 * G};
        d->AddRectFilled(a, b, tone(color), 8.5f * G);
        float from = a.x + (176 * G - keyWidth(key) - 8 * G - measure(text, 16).x) / 2, line = (a.y + b.y) / 2;
        keyCap(d, {from, line}, key);
        hudText(d, {from + keyWidth(key) + 8 * G, line}, text, 16, 0xFFFFFF);
    };
    button(14, "Y", "Pay", 0x2DA23A);
    button(202, "N", "Refuse", 0x4C4C4B);
    ImVec2 a{x + 14 * G, y + 111 * G};
    float room = w - 28 * G;
    d->AddRectFilled(a, {a.x + room, a.y + 4 * G}, tone(0xFFFFFF, 0.16f));
    d->AddRectFilled(a, {a.x + room * std::min(1.f, p.left / patience), a.y + 4 * G}, tone(0xFFFFFF, 0.8f));
    endHudBox();
}

static void demo() {
    char text[8] = {};
    GetEnvironmentVariableA("LEET_FINE", text, sizeof text);
    if (text[0] != '1') return;
    std::lock_guard g(lock);
    panel = {true, 105, 40, 14};
    covered = false;
}
}

extern const Module finesModule;
const Module finesModule{.name = "fines", .load = fines::load, .save = fines::save, .enter = fines::enter, .tick = fines::tick, .leave = fines::leave, .draw = fines::draw, .key = fines::key, .demo = fines::demo};
