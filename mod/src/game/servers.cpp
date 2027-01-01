#include "servers.hpp"
#include "il2cpp.hpp"
#include "party.hpp"
#include "worlds.hpp"
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <sstream>

namespace servers {
static std::mutex lock;
static std::vector<Server> all;
static std::vector<Slot> saves(5);
static std::vector<Found> lobbies;
static std::vector<Contact> people;
static std::vector<std::function<void()>> queue;
static std::string message;
static std::atomic<int> current{-1};
static std::atomic<bool> shown{false}, menuNow{false}, button{false};
static std::atomic<int> phase{0};
static std::atomic<float> canvas{0}, canvasHeight{1080};
static int target = -1, latest = -1;
static DWORD since;
static std::map<uint64_t, std::pair<const char*, DWORD>> leaving;

static void say(const std::string& text) {
    logf("servers: %s", text.c_str());
    std::lock_guard g(lock);
    message = text;
}

static std::filesystem::path file() { return gameDir() + L"leet-servers.ini"; }

static std::string clean(std::string s) {
    std::erase_if(s, [](unsigned char c) { return c < 32; });
    return s.substr(0, 40);
}

static void save() {
    std::ofstream f(file());
    for (auto& s : all) {
        f << "[server]\nname=" << clean(s.name) << "\nslot=" << s.slot << "\naccess=" << s.access << "\npolice=" << s.police << "\nbonus=" << s.bonus << "\nlimit=" << s.limit
          << "\nhurt=" << s.hurt << "\nwhitelist=" << s.whitelist << "\npaid=" << s.paid << "\ntime=" << s.time << '\n';
        for (auto& [id, name] : s.allowed) f << "allow=" << id << ' ' << clean(name) << '\n';
        for (auto& [id, name] : s.banned) f << "ban=" << id << ' ' << clean(name) << '\n';
    }
}

void load() {
    party::load();
    std::lock_guard g(lock);
    std::ifstream f(file());
    all.clear();
    for (std::string line; std::getline(f, line);) {
        if (line == "[server]") {
            all.push_back({});
            continue;
        }
        auto eq = line.find('=');
        if (eq == std::string::npos || all.empty()) continue;
        Server& s = all.back();
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        int n = std::atoi(v.c_str());
        if (k == "name") s.name = v;
        else if (k == "slot") s.slot = std::clamp(n, 0, 4);
        else if (k == "access") s.access = std::clamp(n, 0, 1);
        else if (k == "police") s.police = std::clamp(n, 0, 2);
        else if (k == "bonus") s.bonus = std::clamp(n, 0, 100000);
        else if (k == "limit") s.limit = std::clamp(n, 2, 16);
        else if (k == "hurt") s.hurt = n;
        else if (k == "whitelist") s.whitelist = n;
        else if (k == "paid") s.paid = n;
        else if (k == "time") s.time = std::clamp((float)std::atof(v.c_str()), 0.25f, 10.f);
        else if (k == "allow" || k == "ban") {
            auto space = v.find(' ');
            uint64_t id = std::strtoull(v.c_str(), nullptr, 10);
            if (id) (k == "ban" ? s.banned : s.allowed)[id] = space == std::string::npos ? v : v.substr(space + 1);
        }
    }
}

std::vector<Server> list() { std::lock_guard g(lock); return all; }
std::vector<Slot> slots() { std::lock_guard g(lock); return saves; }
std::vector<Found> found() { std::lock_guard g(lock); return lobbies; }
std::vector<Contact> contacts() { std::lock_guard g(lock); return people; }
std::string note() { std::lock_guard g(lock); return message; }
int active() { return current; }
bool busy() { return phase != 0; }
bool open() { return shown; }
bool atMenu() { return menuNow; }
bool hasButton() { return button; }

void setOpen(bool value) {
    shown = value;
    std::lock_guard g(lock);
    if (value) message.clear();
}

void update(int index, const Server& server) {
    std::lock_guard g(lock);
    if (index < 0 || index >= (int)all.size()) return;
    bool same = all[index].slot == server.slot;
    all[index] = server;
    save();
    if (index == current) worlds::setRules(worlds::active(), server);
    else if (same) worlds::setRules(saves[server.slot].world, server);
}

Rules rulesOf(const Server& server) {
    std::lock_guard g(lock);
    Rules rules = server;
    worlds::rulesOf(saves[server.slot].world, rules);
    return rules;
}

void follow(const Rules& rules) {
    std::lock_guard g(lock);
    int at = current;
    if (at < 0 || at >= (int)all.size() || (Rules&)all[at] == rules) return;
    (Rules&)all[at] = rules;
    save();
}

void settled(int index, const Rules& rules) {
    std::lock_guard g(lock);
    if (index < 0 || index >= (int)all.size()) return;
    (Rules&)all[index] = rules;
    all[index].paid = true;
    save();
}

int add() {
    std::lock_guard g(lock);
    Server s;
    s.name = "Server " + std::to_string(all.size() + 1);
    for (int i = 0; i < (int)saves.size(); i++)
        if (saves[i].used) {
            s.slot = i;
            break;
        }
    all.push_back(s);
    save();
    return (int)all.size() - 1;
}

void remove(int index) {
    std::lock_guard g(lock);
    if (index < 0 || index >= (int)all.size() || phase) return;
    all.erase(all.begin() + index);
    save();
}

static bool pick(int index, Server& out) {
    std::lock_guard g(lock);
    if (index < 0 || index >= (int)all.size()) return false;
    out = all[index];
    return true;
}

Rules running() {
    Server s;
    pick(current, s);
    worlds::rulesOf(worlds::active(), s);
    return s;
}

static Object* lobbyObject() { return il::singleton(il::cls("ScheduleOne.Networking", "Lobby")); }
static Object* loader() { return il::singleton(il::cls("ScheduleOne.Persistence", "LoadManager")); }
static Class* matchmaking() { return il::cls("Steamworks", "SteamMatchmaking"); }
static Class* steamFriends() { return il::cls("Steamworks", "SteamFriends"); }
static bool flag(Object* o, const char* getter) { return o && il::value(il::call(o, getter), false); }
static uint64_t lobbyId() { Object* l = lobbyObject(); return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0; }
static std::string lobbyData(uint64_t lobby, const char* key) { return il::text(il::callStatic(matchmaking(), "GetLobbyData", {&lobby, il::str(key)})); }
static void setLobbyData(uint64_t lobby, const char* key, const std::string& value) {
    il::callStatic(matchmaking(), "SetLobbyData", {&lobby, il::str(key), il::str(value)});
}

std::string shared(const char* key) {
    uint64_t lobby = lobbyId();
    return lobby ? lobbyData(lobby, key) : "";
}

void share(const char* key, const std::string& value) {
    if (uint64_t lobby = lobbyId()) setLobbyData(lobby, key, value);
}

static std::string rulesText(const Server& s) {
    std::string out = s.hurt ? "Players can hurt each other" : "No friendly fire";
    if (s.police != 1) out += s.police ? ", strict police" : ", quiet police";
    if (s.time != 1) {
        char t[32];
        snprintf(t, sizeof t, ", %.1fx time", s.time);
        out += t;
    }
    if (s.whitelist) out += ", whitelist";
    return out;
}

static void publish(const Server& s) {
    uint64_t lobby = lobbyId();
    if (!lobby) return;
    static std::string last;
    int players = il::value(il::callStatic(matchmaking(), "GetNumLobbyMembers", {&lobby}), 1);
    int allowed = il::value(il::callStatic(matchmaking(), "GetLobbyMemberLimit", {&lobby}), 0);
    int wanted = party::openLimit(s.limit, players, party::everyoneHasMod());
    if (allowed != wanted) {
        bool ok = il::value(il::callStatic(matchmaking(), "SetLobbyMemberLimit", {&lobby, &wanted}), false);
        static int told = -1;
        if (told != wanted) logf("servers: player limit %d to %d %s", allowed, wanted, ok ? "ok" : "failed");
        told = wanted;
    }
    std::string now = std::to_string(lobby) + std::to_string(s.limit) + s.name + rulesText(s) + std::to_string(players) + std::to_string(s.access);
    if (now == last) return;
    last = now;
    int type = s.access ? 0 : 1;
    il::callStatic(matchmaking(), "SetLobbyType", {&lobby, &type});
    setLobbyData(lobby, "leet.server", clean(s.name));
    setLobbyData(lobby, "leet.rules", rulesText(s));
    setLobbyData(lobby, "leet.count", std::to_string(players));
    setLobbyData(lobby, "leet.limit", std::to_string(s.limit));
}

static Object* saveInfo(int slot) {
    Object* games = nullptr;
    il::getStatic(il::cls("ScheduleOne.Persistence", "LoadManager"), "SaveGames", &games);
    auto infos = il::array(games);
    return slot >= 0 && slot < (int)infos.size() ? infos[slot] : nullptr;
}

std::filesystem::path slotFolder(int slot) {
    Object* manager = il::singleton(il::cls("ScheduleOne.Persistence", "SaveManager"));
    std::string root = manager ? il::text(il::call(manager, "get_UserSavePath")) : "";
    if (root.empty()) return {};
    return std::filesystem::path((const char8_t*)root.c_str()) / ("SaveGame_" + std::to_string(slot + 1));
}

static bool backup(int slot) {
    std::error_code e;
    auto from = slotFolder(slot), root = std::filesystem::path(gameDir()) / L"leet-backups";
    if (from.empty() || !std::filesystem::exists(from, e)) return false;
    auto to = root / from.filename(), fresh = root / (from.filename().string() + ".new");
    std::filesystem::create_directories(root, e);
    std::filesystem::remove_all(fresh, e);
    std::filesystem::copy(from, fresh, std::filesystem::copy_options::recursive, e);
    if (e) return false;
    std::filesystem::remove_all(to, e);
    std::filesystem::rename(fresh, to, e);
    return !e;
}

static bool createWorld(const Server& s) {
    std::error_code e;
    auto folder = slotFolder(s.slot);
    if (folder.empty() || saveInfo(s.slot)) return false;
    if (std::filesystem::exists(folder, e) || e) {
        say("That slot has files in it already. Pick another one.");
        return false;
    }
    auto screens = il::array(il::callStatic(il::cls("UnityEngine", "Resources"), "FindObjectsOfTypeAll", {il::typeOf(il::cls("ScheduleOne.UI.MainMenu", "SetupScreen"))}, "Type"));
    std::erase_if(screens, [](Object* o) { return !il::alive(o); });
    if (screens.empty()) return false;
    Object* setup = screens[0];
    int slot = s.slot;
    bool skip = true, ok = false;
    il::call(setup, "Initialize", {&slot});
    il::call(il::get<Object*>(setup, "InputField", nullptr), "set_text", {il::str(clean(s.name))});
    il::call(il::get<Object*>(setup, "SkipIntroToggle", nullptr), "set_isOn", {&skip});
    il::call(setup, "StartGame", {}, nullptr, &ok);
    if (ok) worlds::created();
    return ok;
}

static bool askFirst(int index) {
    Server s;
    std::error_code e;
    if (!pick(index, s) || saveInfo(s.slot)) return false;
    auto folder = slotFolder(s.slot);
    if (folder.empty() || std::filesystem::exists(folder, e) || !worlds::ask(s.slot, s.name, s, s.paid ? 0 : (float)s.bonus, index)) return false;
    shown = false;
    return true;
}

void host(int index, bool ready) {
    std::lock_guard g(lock);
    queue.push_back([index, ready] {
        if (phase || !menuNow || (!ready && askFirst(index))) return;
        target = index;
        phase = 1;
        since = GetTickCount();
    });
}

void join(uint64_t lobby) {
    std::lock_guard g(lock);
    queue.push_back([lobby] {
        if (!phase) party::join(lobby);
    });
}

static void later(std::function<void()> action) {
    std::lock_guard g(lock);
    queue.push_back(std::move(action));
}

void cancelJoin() { later(party::cancel); }
void retryJoin() { later(party::retry); }
void dismissJoin() { later(party::dismiss); }

void start() {
    int count = (int)list().size(), pick = latest >= 0 && latest < count ? latest : count == 1 ? 0 : -1;
    if (pick < 0) setOpen(true);
    else host(pick);
}

static void stop(const std::string& why) {
    phase = 0;
    target = -1;
    worlds::forget();
    say(why);
}

static void advance() {
    if (!phase) return;
    Server s;
    if (!pick(target, s)) return stop("That server no longer exists.");
    Object* l = lobbyObject();
    if (!l) return stop("Steam is not ready yet.");
    bool inLobby = flag(l, "get_IsInLobby");
    if (phase == 1) {
        if (inLobby && party::strangersLobby()) il::call(l, "LeaveLobby"), inLobby = false;
        party::prepareHost();
        if (!inLobby) {
            say("Creating the lobby");
            il::call(l, "CreateLobby");
        }
        phase = 2;
        return;
    }
    if (inLobby && !flag(l, "get_IsHost")) return stop("The lobby belongs to somebody else now. Try again.");
    if (!inLobby) {
        if (GetTickCount() - since > 15000) stop("Steam did not create a lobby. Check that Steam is online.");
        return;
    }
    publish(s);
    bool ok = false;
    if (Object* info = saveInfo(s.slot)) {
        if (!backup(s.slot)) return stop("Could not back up that save, so it was not started.");
        bool direct = false;
        il::call(loader(), "StartGame", {info, &direct}, nullptr, &ok);
    } else {
        ok = createWorld(s);
        if (!ok) {
            phase = 0;
            worlds::forget();
            if (note() == "Creating the lobby") say("Could not create a new world in that slot.");
            return;
        }
    }
    if (!ok) return stop("The game refused to start that save.");
    current = latest = target;
    say("Starting " + s.name);
    phase = 0;
    shown = false;
}

static void scanSaves() {
    if (Object* l = loader()) il::call(l, "RefreshSaveInfo");
    std::vector<Slot> next(5);
    std::error_code e;
    for (int i = 0; i < 5; i++) {
        if (Object* info = saveInfo(i)) next[i] = {true, il::text(il::get<Object*>(info, "OrganisationName", nullptr)), il::get<float>(info, "Networth", 0.f), {}};
        else if (auto folder = slotFolder(i); folder.empty() || std::filesystem::exists(folder, e)) next[i] = {true, "Unreadable save", 0, {}};
        if (next[i].used) next[i].world = worlds::keyFor(i);
    }
    std::lock_guard g(lock);
    saves = std::move(next);
}

static void scanFriends() {
    struct GameInfo { uint64_t game; uint32_t ip; uint16_t port, query; uint64_t lobby; };
    int flags = 4, count = il::value(il::callStatic(steamFriends(), "GetFriendCount", {&flags}), 0);
    std::vector<Contact> names;
    std::vector<Found> next;
    for (int i = 0; i < count && i < 500; i++) {
        uint64_t id = il::value(il::callStatic(steamFriends(), "GetFriendByIndex", {&i, &flags}), uint64_t(0));
        if (!id) continue;
        std::string name = il::text(il::callStatic(steamFriends(), "GetFriendPersonaName", {&id}));
        names.push_back({id, name});
        GameInfo info{};
        if (!il::value(il::callStatic(steamFriends(), "GetFriendGamePlayed", {&id, &info}), false)) continue;
        if ((info.game & 0xFFFFFF) != 3164500 || !info.lobby) continue;
        if (std::any_of(next.begin(), next.end(), [&](auto& f) { return f.lobby == info.lobby; })) continue;
        il::callStatic(matchmaking(), "RequestLobbyData", {&info.lobby});
        Found f{info.lobby, name, lobbyData(info.lobby, "leet.server"), lobbyData(info.lobby, "leet.rules"), std::atoi(lobbyData(info.lobby, "leet.count").c_str()), std::max(4, std::atoi(lobbyData(info.lobby, "leet.limit").c_str())), "", "", false};
        if (f.name.empty()) f.name = name + "'s game";
        f.mod = party::cardNote(info.lobby, name);
        f.players = std::max(f.players, il::value(il::callStatic(matchmaking(), "GetNumLobbyMembers", {&info.lobby}), 0));
        if (int seats = il::value(il::callStatic(matchmaking(), "GetLobbyMemberLimit", {&info.lobby}), 0); seats > 0) f.limit = seats;
        auto room = party::roomOf(lobbyData(info.lobby, "lobbyState"), f.players, f.limit);
        f.room = room.text, f.full = room.full;
        next.push_back(f);
    }
    std::stable_sort(next.begin(), next.end(), [](auto& a, auto& b) { return a.full < b.full; });
    std::sort(names.begin(), names.end(), [](auto& a, auto& b) { return a.name < b.name; });
    std::lock_guard g(lock);
    people = std::move(names);
    lobbies = std::move(next);
}

using ClickFn = void (*)(Object*, Object*, Method*);
static ClickFn originalClick, originalSubmit;
static il::Held clone, cloneButton;
static void onClick(Object* self, Object* event, Method* m) {
    if (self == cloneButton.object) shown = true;
    else originalClick(self, event, m);
}
static void onSubmit(Object* self, Object* event, Method* m) {
    if (self == cloneButton.object) shown = true;
    else originalSubmit(self, event, m);
}

static Object* part(Object* object, Class* type) {
    bool hidden = true;
    return object && type ? il::call(object, "GetComponentInChildren", {il::typeOf(type), &hidden}, "Type") : nullptr;
}

static void placeButton() {
    static DWORD tried;
    static int failures;
    Class* text = il::cls("TMPro", "TextMeshProUGUI");
    if (il::alive(clone.object)) {
        Object* label = part(clone.object, text);
        if (il::alive(label) && il::text(il::call(label, "get_text")) != "Servers") il::call(label, "set_text", {il::str("Servers")});
        struct V { float x, y, z; };
        float scale = il::value(il::call(il::call(clone.object, "get_transform"), "get_lossyScale"), V{}).x;
        int height = il::value(il::callStatic(il::cls("UnityEngine", "Screen"), "get_height"), 0);
        if (scale > 0.4f && scale < 6 && height > 300 && scale != canvas) {
            canvasHeight = (float)height;
            canvas = scale;
            logf("servers: game ui scale %.3f at %d", scale, height);
        }
        return;
    }
    button = false;
    if (GetTickCount() - tried < 1000 || failures > 20) return;
    tried = GetTickCount();
    clone.set(nullptr), cloneButton.set(nullptr);
    Object* panel = il::callStatic(il::cls("UnityEngine", "GameObject"), "Find", {il::str("MainMenu/Home/Bank/Panel")});
    Object* parent = il::alive(panel) ? il::call(panel, "get_transform") : nullptr;
    Object* source = parent ? il::call(parent, "Find", {il::str("NewGame")}) : nullptr;
    if (!il::alive(source)) {
        if (++failures == 20) logf("servers: menu button not found, using the corner button");
        return;
    }
    Object* original = il::call(source, "get_gameObject");
    Object* copy = nullptr;
    copy = il::callStatic(il::cls("UnityEngine", "Object"), "Instantiate", {original, parent}, "Object,Transform");
    Object* control = il::alive(copy) ? part(copy, il::cls("UnityEngine.UI", "Button")) : nullptr;
    if (!il::alive(control)) {
        failures = 21;
        logf("servers: could not copy the menu button");
        return;
    }
    if (!originalClick) {
        Class* type = il::cls("UnityEngine.UI", "Button");
        originalClick = (ClickFn)il::swapVirtual(control, il::method(type, "OnPointerClick", 1), (void*)onClick);
        originalSubmit = (ClickFn)il::swapVirtual(control, il::method(type, "OnSubmit", 1), (void*)onSubmit);
    }
    if (!originalClick) {
        il::callStatic(il::cls("UnityEngine", "Object"), "Destroy", {copy}, "Object");
        failures = 21;
        logf("servers: could not catch clicks, using the corner button");
        return;
    }
    bool no = false;
    if (Object* localized = part(copy, il::cls("UnityEngine.Localization.Components", "LocalizeStringEvent")); il::alive(localized)) il::call(localized, "set_enabled", {&no});
    int first = 0, off = 0;
    if (Object* clicked = il::get<Object*>(control, "m_OnClick", nullptr)) il::call(clicked, "SetPersistentListenerState", {&first, &off});
    int index = il::value(il::call(source, "GetSiblingIndex"), 1) + 1;
    il::call(il::call(copy, "get_transform"), "SetSiblingIndex", {&index});
    il::call(copy, "set_name", {il::str("Servers")});
    if (Object* label = part(copy, text); il::alive(label)) il::call(label, "set_text", {il::str("Servers")});
    clone.set(copy), cloneButton.set(control);
    button = true;
    failures = 0;
    logf("servers: menu button added");
}

static void widenLobby() {
    static bool told;
    Object* l = lobbyObject();
    Object* service = l ? il::get<Object*>(l, "_lobbyService", nullptr) : nullptr;
    if (!service) return;
    bool ok = il::growArray(service, "_players", 16, sizeof(uint64_t));
    if (!told) logf("servers: room for 16 lobby members %s", ok ? "ok" : "failed");
    told = true;
}

static void widenTransport(int limit) {
    static il::Held transport;
    static int told = -1;
    if (!il::alive(transport.object)) {
        transport.set(nullptr);
        for (Object* o : il::array(il::callStatic(il::cls("UnityEngine", "Resources"), "FindObjectsOfTypeAll", {il::typeOf(il::cls("FishySteamworks", "FishySteamworks"))}, "Type")))
            if (il::alive(o)) transport.set(o);
        told = -1;
    }
    if (!transport.object) return;
    Object* socket = il::get<Object*>(transport.object, "_server", nullptr);
    bool a = il::write<uint16_t>(transport.object, "_maximumClients", (uint16_t)limit), b = socket && il::write<int>(socket, "_maximumClients", limit);
    if (told != limit) logf("servers: connection limit %d %s", limit, a && b ? "ok" : "failed");
    told = limit;
}

void invite() {
    std::lock_guard g(lock);
    queue.push_back([] {
        if (uint64_t lobby = lobbyId()) il::callStatic(steamFriends(), "ActivateGameOverlayInviteDialog", {&lobby});
    });
}

static std::vector<Object*> players() {
    Object* items = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &items);
    auto out = il::list(items);
    std::erase_if(out, [](Object* p) { return !il::alive(p); });
    return out;
}

static void removePlayer(Object* player, const char* why) {
    Object* connection = il::call(player, "get_Owner");
    Object* manager = il::callStatic(il::cls("FishNet", "InstanceFinder"), "get_ServerManager");
    int16_t reason = 0;
    uint8_t level = 3;
    if (connection && il::alive(manager)) il::call(manager, "Kick", {connection, &reason, &level, il::str(why)}, "NetworkConnection");
    logf("servers: removed a player (%s)", why);
}

static void dismissPlayer(uint64_t id, party::Why why, const char* text) {
    if (il::value(il::callStatic(il::cls("FishNet", "InstanceFinder"), "get_IsServer"), false) || menuNow) party::tell(id, why);
    std::lock_guard g(lock);
    leaving[id] = {text, GetTickCount()};
}

static void sendAway() {
    std::vector<std::pair<uint64_t, const char*>> out;
    {
        std::lock_guard g(lock);
        for (auto it = leaving.begin(); it != leaving.end();) {
            if (GetTickCount() - it->second.second < 1500) { ++it; continue; }
            out.push_back({it->first, it->second.first});
            it = leaving.erase(it);
        }
    }
    for (auto& [id, text] : out)
        for (Object* p : players())
            if (il::text(il::call(p, "get_PlayerCode")) == std::to_string(id)) removePlayer(p, text);
}

static void drain() {
    std::vector<std::function<void()>> actions;
    {
        std::lock_guard g(lock);
        actions.swap(queue);
    }
    for (auto& a : actions) a();
}

void menuTick() {
    static DWORD last, listed;
    static bool refreshed;
    party::tick(false, false);
    if (GetTickCount() - last < 200) return;
    last = GetTickCount();
    Object* l = loader();
    bool now = l && !flag(l, "get_IsGameLoaded") && !flag(l, "get_IsLoading");
    if (!now) {
        menuNow = false;
        shown = false;
        refreshed = false;
        drain();
        return;
    }
    if (!menuNow) current = -1;
    menuNow = true;
    widenLobby();
    placeButton();
    drain();
    sendAway();
    advance();
    if (!shown) refreshed = false;
    else if (!refreshed || GetTickCount() - listed > 4000) {
        if (!refreshed) scanSaves();
        refreshed = true;
        listed = GetTickCount();
        scanFriends();
    }
}

void kick(uint64_t id) {
    later([id] { dismissPlayer(id, party::Why::Kicked, "Kicked by the host"); });
}

void ban(uint64_t id, const std::string& name) {
    if (Server s; pick(current, s)) {
        s.banned[id] = name;
        s.allowed.erase(id);
        update(current, s);
    }
    later([id] { dismissPlayer(id, party::Why::Banned, "Banned from this server"); });
}

using ImpactFn = void (*)(Object*, Object*, Method*);
static ImpactFn originalImpact;
static std::atomic<bool> shield{false};
static void onImpact(Object* self, Object* impact, Method* m) {
    if (shield && impact) {
        Object* source = il::get<Object*>(impact, "ImpactSource", nullptr);
        if (il::alive(source))
            for (Object* p : players())
                if (p != self && il::call(p, "get_NetworkObject") == source) return;
    }
    originalImpact(self, impact, m);
}

void worldTick(void* local, bool hosting) {
    static DWORD last, entered;
    party::tick(true, hosting);
    drain();
    if (!hosting) {
        shield = false;
        return;
    }
    static int known = -1;
    if (known != current) known = current, entered = GetTickCount();
    Server s;
    if (GetTickCount() - last < 1000) return;
    last = GetTickCount();
    sendAway();
    bool serving = pick(current, s);
    if (!worlds::rulesOf(worlds::active(), s) && !serving) {
        shield = false;
        return;
    }
    if (!s.hurt && !originalImpact) {
        originalImpact = (ImpactFn)il::swapVirtual((Object*)local, il::method(il::cls("ScheduleOne.PlayerScripts", "Player"), "ReceiveImpact", 1), (void*)onImpact);
        logf("servers: friendly fire rule %s", originalImpact ? "ok" : "failed");
    }
    shield = !s.hurt && originalImpact;
    if (serving) publish(s), widenTransport(s.limit);
    for (Object* p : players()) {
        if (p == local || !serving) continue;
        std::string code = il::text(il::call(p, "get_PlayerCode"));
        uint64_t id = std::strtoull(code.c_str(), nullptr, 10);
        if (!id) continue;
        if (leaving.count(id)) continue;
        if (s.banned.count(id)) dismissPlayer(id, party::Why::Banned, "Banned from this server");
        else if (s.whitelist && !s.allowed.count(id)) dismissPlayer(id, party::Why::Whitelist, "Not on the whitelist");
    }
    if (s.police != 1)
        if (Object* law = il::singleton(il::cls("ScheduleOne.Law", "LawController"))) {
            float level = s.police ? 1.f : 0.f;
            il::call(law, "SetInternalIntensity", {&level});
        }
    if (serving && s.bonus > 0 && !s.paid && GetTickCount() - entered > 15000) {
        float amount = (float)s.bonus, one = 1;
        bool ok = false;
        il::call(il::singleton(il::cls("ScheduleOne.Money", "MoneyManager")), "CreateOnlineTransaction", {il::str("Starting money"), &amount, &one, il::str("")}, nullptr, &ok);
        if (ok) {
            s.paid = true;
            update(current, s);
        }
    }
}

float uiScale(float height) {
    float seen = canvas;
    return seen > 0 ? seen * height / canvasHeight : height / 1080 * 1.3f;
}

float timeSpeed() {
    return running().time;
}

void demo() {
    static bool given;
    menuNow = true;
    if (given) return;
    given = true;
    shown = GetEnvironmentVariableA("LEET_SERVERS", nullptr, 0) > 0;
    std::lock_guard g(lock);
    saves = {{true, "Hyland Farms", 48200, {}}, {true, "Test world", 900, {}}, {true, "Night Shift", 12500, {}}, {}, {}};
    people = {{11, "Avery"}, {12, "Jordan"}, {13, "Mason"}, {14, "Quinn"}, {15, "Riley"}, {16, "Sam"}};
    lobbies = {{1, "Mason", "Mason's block", "No friendly fire, 2.0x time", 5, 8, "", "5/8   Playing"}, {2, "Riley", "Riley's game", "", 1, 4, "Mod version 9", "1/4   In the menu"}, {3, "Quinn", "Quinn's game", "", 4, 4, "", "4/4   Full", true}};
    Server a;
    a.name = "Friday night", a.whitelist = true, a.time = 2, a.hurt = false;
    a.allowed = {{13, "Mason"}, {15, "Riley"}};
    Server b;
    b.name = "Hardcore", b.slot = 3, b.police = 2;
    all = {a, b};
}
}
