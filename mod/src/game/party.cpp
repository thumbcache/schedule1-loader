#include "party.hpp"
#include "prologue.hpp"
#include "common.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include "style.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <atomic>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <shellapi.h>
#include <thread>

namespace party {
static constexpr const char *cardKey = "leet.party", *modKey = "leet.mod", *noticeKey = "leet.out.";
static std::mutex lock, logLock;
static View shown;
static std::string statusText, hostName;
static std::atomic<bool> skipPrologue{false}, modded{true};
static Joiner joiner;
static bool lostLink, inWorldNow;
static double bailing = -1, stopping = -1, holding = -1;
static int noticeTurn;

static double now() { return GetTickCount64() / 1000.0; }
static std::filesystem::path optionFile() { return std::filesystem::path(gameDir()) / L"leet-party.ini"; }
static std::filesystem::path logFile() { return std::filesystem::path(gameDir()) / L"leet-multiplayer.log"; }

static Class* matchmaking() { return il::cls("Steamworks", "SteamMatchmaking"); }
static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Object* lobbyObject() { return il::singleton(il::cls("ScheduleOne.Networking", "Lobby")); }
static Object* loader() { return il::singleton(il::cls("ScheduleOne.Persistence", "LoadManager")); }
static bool flag(Object* o, const char* getter) { return o && il::value(il::call(o, getter), false); }
static uint64_t lobbyId() { Object* l = lobbyObject(); return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0; }
static uint64_t myId() { return il::value(il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID"), uint64_t(0)); }
static std::string lobbyData(uint64_t lobby, const std::string& key) { return il::text(il::callStatic(matchmaking(), "GetLobbyData", {&lobby, il::str(key)})); }
static void setLobbyData(uint64_t lobby, const std::string& key, const std::string& value) { il::callStatic(matchmaking(), "SetLobbyData", {&lobby, il::str(key), il::str(value)}); }
static std::string memberData(uint64_t lobby, uint64_t who, const char* key) { return il::text(il::callStatic(matchmaking(), "GetLobbyMemberData", {&lobby, &who, il::str(key)})); }
static std::string nameOf(uint64_t id) { return id ? il::text(il::callStatic(il::cls("Steamworks", "SteamFriends"), "GetFriendPersonaName", {&id})) : ""; }
static std::string gameVersion() { return il::text(il::callStatic(unity("Application"), "get_version")); }

static uint64_t realHost(uint64_t lobby) {
    uint64_t told = std::strtoull(lobbyData(lobby, "owner").c_str(), nullptr, 10);
    return told ? told : il::value(il::callStatic(matchmaking(), "GetLobbyOwner", {&lobby}), uint64_t(0));
}

static std::vector<uint64_t> membersOf(uint64_t lobby) {
    int count = std::min(il::value(il::callStatic(matchmaking(), "GetNumLobbyMembers", {&lobby}), 0), 32);
    std::vector<uint64_t> out;
    for (int i = 0; i < count; i++)
        if (uint64_t id = il::value(il::callStatic(matchmaking(), "GetLobbyMemberByIndex", {&lobby, &i}), uint64_t(0))) out.push_back(id);
    return out;
}

static const char* systemName() {
    HMODULE base = GetModuleHandleW(L"ntdll.dll");
    return base && GetProcAddress(base, "wine_get_version") ? "Linux" : "Windows";
}

void log(const std::string& line) {
    std::string safe = withoutIds(line);
    logf("party: %s", safe.c_str());
    std::lock_guard g(logLock);
    static std::ofstream file;
    if (!file.is_open()) {
        std::error_code e;
        auto old = logFile();
        old.replace_filename(L"leet-multiplayer-old.log");
        std::filesystem::rename(logFile(), old, e);
        file.open(logFile(), std::ios::trunc);
        file << "Multiplayer log. No names and no Steam ids are written here.\nmod " << versionText(modVersion) << (game::plain() ? ", friend build, " : ", full build, ") << systemName() << '\n';
    }
    char when[16];
    std::time_t t = std::time(nullptr);
    std::strftime(when, sizeof when, "%H:%M:%S", std::localtime(&t));
    file << when << ' ' << safe << std::endl;
}

static void logStage() {
    static Stage last = Stage::Idle;
    if (joiner.stage == last) return;
    last = joiner.stage;
    log(std::string("joining: ") + logName(last) + (last == Stage::Failed ? std::string(", ") + logName(joiner.why) : ""));
}

void load() {
    std::ifstream f(optionFile());
    for (std::string line; std::getline(f, line);)
        if (line == "skip=1") skipPrologue = true;
}

static void saveOptions() { std::ofstream(optionFile()) << "skip=" << skipPrologue << '\n'; }

static void say(const std::string& text) {
    std::lock_guard g(lock);
    statusText = text;
}

std::string status() { std::lock_guard g(lock); return statusText; }
View view() { std::lock_guard g(lock); return shown; }
bool everyoneHasMod() { return modded; }

static void sweepSignIns() {
    int removed = 0;
    for (Object* o : il::array(il::callStatic(unity("Resources"), "FindObjectsOfTypeAll", {il::typeOf(il::cls("ScheduleOne.Networking", "FishNetSteamAuthenticator"))}, "Type"))) {
        if (!il::alive(o)) continue;
        il::callStatic(unity("Object"), "Destroy", {o}, "Object");
        removed++;
    }
    if (!removed) return;
    Object* server = il::callStatic(il::cls("FishNet", "InstanceFinder"), "get_ServerManager");
    if (il::alive(server)) il::call(server, "set_Authenticator", {nullptr});
    log("removed " + std::to_string(removed) + " old sign in parts");
}

static bool calm() {
    Object* l = loader();
    return l && !flag(l, "get_IsLoading") && !flag(l, "get_IsGameLoaded") && bailing < 0;
}

void prepareHost() {
    joiner.dismiss();
    if (calm()) sweepSignIns();
    log("hosting: starting");
}

bool strangersLobby() {
    uint64_t lobby = lobbyId();
    return lobby && realHost(lobby) != myId();
}

static void closeCurtain() {
    if (Object* l = loader()) il::write(l, "<LoadStatus>k__BackingField", 0);
    Object* screen = il::singleton(il::cls("ScheduleOne.UI", "LoadingScreen"));
    if (flag(screen, "get_IsOpen")) il::call(screen, "Close");
}

static void leaveLobby() {
    Object* l = lobbyObject();
    if (!l) return;
    if (flag(l, "get_IsInLobby")) il::call(l, "LeaveLobby");
    il::write(l, "<IsLobbyJoinInProgress>k__BackingField", false);
    lostLink = false;
    if (calm()) closeCurtain();
}

static void disconnect() {
    Object* client = il::callStatic(il::cls("FishNet", "InstanceFinder"), "get_ClientManager");
    if (il::alive(client)) il::call(client, "StopConnection");
}

static void raise(Object* owner, const char* event) {
    if (Object* e = owner ? il::get<Object*>(owner, event, nullptr) : nullptr) il::call(e, "Invoke");
}

static void bail() {
    Object* l = loader();
    if (!l || bailing >= 0) return;
    if (flag(l, "get_IsGameLoaded")) return;
    log("stopping the load and going back to the menu");
    bailing = now(), stopping = -1;
    il::call(l, "StopAllCoroutines");
    raise(l, "onPreSceneChange");
    disconnect();
    sweepSignIns();
    bool ok = false;
    il::callStatic(il::cls("UnityEngine.SceneManagement", "SceneManager"), "LoadScene", {il::str("Menu")}, "String", &ok);
    if (!ok) log("the menu could not be opened");
}

static void finishBail() {
    if (bailing < 0 || now() - bailing < 1) return;
    bool menu = il::alive(il::callStatic(unity("GameObject"), "Find", {il::str("MainMenu")}));
    if (!menu && now() - bailing < 30) return;
    Object* l = loader();
    if (!l) return;
    raise(l, "onSceneChangeDone");
    il::callStatic(il::classOf(l), "CleanUp");
    il::call(l, "RefreshSaveInfo");
    il::write(l, "<IsLoading>k__BackingField", false);
    bailing = -1;
    closeCurtain();
    log(menu ? "back in the menu" : "the menu did not come back");
}

static void abortLoad() {
    Object* l = loader();
    bool signing = l && il::get<int>(l, "<LoadStatus>k__BackingField", 0) == 6;
    if (!signing) return bail();
    log("stopping the sign in");
    stopping = now();
    disconnect();
}

static void finishStop() {
    if (stopping < 0) return;
    if (!flag(loader(), "get_IsLoading")) return stopping = -1, closeCurtain();
    if (now() - stopping > 4) bail();
}

static void perform(Act act) {
    if (act == Act::None) return;
    if (act == Act::Abort) abortLoad();
    leaveLobby();
}

static void popup(const std::string& text) {
    if (Object* l = lobbyObject()) il::call(l, "LobbyJoinFailed", {il::str(text)});
}

bool join(uint64_t lobby) {
    if (bailing >= 0 || stopping >= 0 || (!calm() && !inWorldNow)) return false;
    if (!joiner.ask(lobby, now())) return false;
    Object* l = lobbyObject();
    if (!l) return joiner.fail(Why::Steam, now()), false;
    leaveLobby();
    sweepSignIns();
    if (std::string name = nameOf(std::strtoull(lobbyData(lobby, "owner").c_str(), nullptr, 10)); !name.empty()) hostName = name;
    bool ok = false;
    il::call(il::get<Object*>(l, "_lobbyService", nullptr), "JoinLobby", {il::str(std::to_string(lobby))}, nullptr, &ok);
    if (!ok) joiner.fail(Why::Steam, now());
    logStage();
    return ok;
}

void cancel() {
    log("cancelled by the player");
    perform(joiner.cancel(now()));
    if (lobbyId() && calm()) leaveLobby();
}

void retry() { if (joiner.lobby) join(joiner.lobby); }
void dismiss() { joiner.dismiss(); }

void tell(uint64_t id, Why why) {
    uint64_t lobby = lobbyId();
    if (!lobby || realHost(lobby) != myId()) return;
    noticeTurn = std::max(noticeTurn + 1, int(std::time(nullptr) % 100000000));
    setLobbyData(lobby, noticeKey + std::to_string(id), pack(Notice{why, noticeTurn}));
    log(std::string("told a player: ") + logName(why));
}

Card cardOf(uint64_t lobby) {
    Card card;
    if (unpack(lobbyData(lobby, modKey), card)) return card;
    bool older = !lobbyData(lobby, "leet.content").empty() || !lobbyData(lobby, "leet.server").empty();
    return {older ? olderMod : 0, false, Stage::Idle, 0};
}

std::string cardNote(uint64_t lobby, const std::string& host) {
    std::string theirs = lobbyData(lobby, "version");
    if (!theirs.empty() && theirs != gameVersion()) return "Other game version";
    Card card = cardOf(lobby);
    if (!card.version || card.version == modVersion || host.empty()) return "";
    return "Mod " + versionText(card.version);
}

struct Entered { uint64_t lobby; uint32_t rights; bool locked; uint32_t answer; };
struct Asked { uint64_t lobby, by; };
using EnteredFn = void (*)(Object*, Entered*, Method*);
using AskedFn = void (*)(Object*, Asked*, Method*);
using StartFn = void (*)(Object*, Object*, bool, Method*);
using ExitFn = void (*)(Object*, Method*);
using ErrorFn = void (*)(Object*, Object*, Method*);
using StateFn = void (*)(Object*, int, Method*);
static EnteredFn originalEntered;
static AskedFn originalAsked;
static StartFn originalStart;
static ExitFn originalExit;
static ErrorFn originalError;
static StateFn originalState;

static void refuse(uint64_t lobby, bool inside) {
    if (inside) il::callStatic(matchmaking(), "LeaveLobby", {&lobby});
    logStage();
    popup(whyText(joiner.why, hostName));
}

static void onEntered(Object* self, Entered* r, Method* m) {
    uint64_t lobby = r->lobby, host = realHost(lobby);
    if (r->answer == 1 && host && host == myId()) return log("own lobby is open"), originalEntered(self, r, m);
    log("steam answered " + std::to_string(r->answer));
    if (!joiner.entered(lobby, (int)r->answer, now())) {
        if (r->answer == 1 && lobbyId() != lobby) il::callStatic(matchmaking(), "LeaveLobby", {&lobby});
        return;
    }
    if (std::string name = nameOf(host); !name.empty()) hostName = name;
    if (joiner.stage == Stage::Failed) return refuse(lobby, false);
    if (lobbyData(lobby, "version") != gameVersion()) return joiner.fail(Why::GameVersion, now()), refuse(lobby, true);
    lostLink = false;
    il::write(self, "<CurrentLobbyState>k__BackingField", hostStateOf(lobbyData(lobby, "lobbyState")));
    logStage();
    originalEntered(self, r, m);
}

static void onAsked(Object* self, Asked* r, Method* m) {
    log("invite accepted in steam");
    if (bailing >= 0 || stopping >= 0) return;
    if (r->lobby == lobbyId() || !joiner.ask(r->lobby, now())) return log("already in that lobby");
    if (calm()) sweepSignIns();
    logStage();
    originalAsked(self, r, m);
}

static bool hostingFriends() {
    Object* l = lobbyObject();
    return flag(l, "get_IsInLobby") && flag(l, "get_IsHost");
}

static void onStart(Object* self, Object* info, bool direct, Method* m) {
    Object* data = info ? il::get<Object*>(info, "MetaData", nullptr) : nullptr;
    bool shared = hostingFriends(), prologue = data && il::get<bool>(data, "PlayTutorial", false);
    bool skipped = shared && prologue && skipPrologue && il::write(data, "PlayTutorial", false);
    if (shared) sweepSignIns(), log(std::string("hosting: world starts, prologue ") + (skipped ? "skipped" : prologue ? "on" : "not needed"));
    originalStart(self, info, direct, m);
}

static void onExit(Object* self, Method* m) {
    Object* l = loader();
    bool hosting = il::value(il::callStatic(il::cls("FishNet", "InstanceFinder"), "get_IsServer"), false);
    if (!hosting && flag(l, "get_IsGameLoaded") && !flag(l, "get_IsLoading")) lostLink = true, log("the connection to the host ended");
    originalExit(self, m);
}

static void onError(Object* self, Object* text, Method* m) {
    static int lines;
    if (lines++ < 40) log("network error: " + il::text(text));
    originalError(self, text, m);
}

static void onState(Object* self, int next, Method* m) {
    holding = -1;
    if (next != InGame || !hostingFriends() || weapons::readyForFriends()) return originalState(self, next, m);
    holding = now();
    log("friends wait until the custom items are put away");
}

static void releaseFriends() {
    if (holding < 0) return;
    bool gone = !flag(loader(), "get_IsGameLoaded") && !flag(loader(), "get_IsLoading");
    if (gone || !hostingFriends()) return void(holding = -1);
    bool late = now() - holding > 30;
    if (!late && !weapons::readyForFriends()) return;
    holding = -1;
    log(late ? "friends may join, the wait took too long" : "friends may join");
    int next = InGame;
    originalState(lobbyObject(), next, il::method(il::cls("ScheduleOne.Networking", "Lobby"), "SetLobbyState", 1));
}

template <class F> static void hook(const char* what, Class* type, const char* name, int args, F* replacement, F** original) {
    Method* m = type ? il::method(type, name, args) : nullptr;
    bool ok = m && il::detour(il::code(m), (void*)replacement, (void**)original);
    logf("party: %s %s", what, ok ? "ok" : "failed");
}

static void hookAll() {
    static bool done;
    if (done || !loader() || !lobbyObject()) return;
    done = true;
    Class* service = il::cls("ScheduleOne.Networking", "SteamLobbyService");
    hook("lobby answer hook", service, "LobbyEntered", 1, onEntered, &originalEntered);
    hook("invite hook", service, "LobbyJoinRequested", 1, onAsked, &originalAsked);
    hook("world start hook", il::cls("ScheduleOne.Persistence", "LoadManager"), "StartGame", 2, onStart, &originalStart);
    hook("lobby state hook", il::cls("ScheduleOne.Networking", "Lobby"), "SetLobbyState", 1, onState, &originalState);
    hook("host exit hook", il::cls("ScheduleOne.PlayerScripts", "Player"), "RpcLogic___HostExitedGame_2166136261", 0, onExit, &originalExit);
    hook("network error hook", il::cls("FishNet.Managing", "NetworkManager"), "LogError", 1, onError, &originalError);
    prologue::hook();
}

static bool strangerTo(uint64_t host) {
    int kind = 4;
    return !il::value(il::callStatic(il::cls("Steamworks", "SteamFriends"), "HasFriend", {&host, &kind}), true);
}

static Seen look(uint64_t lobby, uint64_t host, uint64_t me) {
    Seen s;
    Object* l = loader();
    bool own = il::value(il::callStatic(il::cls("FishNet", "InstanceFinder"), "get_IsServer"), false);
    s.lobby = lobby, s.lost = lostLink;
    s.loading = flag(l, "get_IsLoading"), s.loaded = flag(l, "get_IsGameLoaded") && !own;
    s.status = l ? il::get<int>(l, "<LoadStatus>k__BackingField", 0) : 0;
    if (!lobby) return s;
    auto all = membersOf(lobby);
    s.hostHere = all.empty() || std::find(all.begin(), all.end(), host) != all.end();
    s.stranger = host && strangerTo(host);
    s.hostState = hostStateOf(lobbyData(lobby, "lobbyState"));
    s.told = noticeIn(lobbyData(lobby, noticeKey + std::to_string(me)));
    return s;
}

static void repairState(uint64_t lobby, bool world) {
    static double wrong = -1;
    Object* l = loader();
    bool tutorial = il::value(il::callStatic(il::cls("ScheduleOne.DevUtilities", "GameManager"), "get_IS_TUTORIAL"), false);
    int want = world ? InGame : InMenu, has = hostStateOf(lobbyData(lobby, "lobbyState"));
    if (!l || holding >= 0 || flag(l, "get_IsLoading") || flag(l, "get_IsGameLoaded") != world || (world && tutorial) || has == want) {
        wrong = -1;
        return;
    }
    if (wrong < 0) wrong = now();
    if (now() - wrong < 5) return;
    wrong = -1;
    log(std::string("the lobby said the wrong thing, now it says ") + (world ? "in game" : "in the menu"));
    il::call(lobbyObject(), "SetLobbyState", {&want});
}

static Card myCard(bool hosting, bool world) {
    static Card mine{modVersion, false, Stage::Idle, 0};
    Stage stage = hosting ? (world ? Stage::Joined : Stage::Waiting) : joiner.stage;
    if (stage != mine.stage) mine.stage = stage, mine.turn++;
    mine.full = !game::plain();
    return mine;
}

static void shareCard(uint64_t lobby, uint64_t me, bool hosting, const Card& mine) {
    std::string text = pack(mine);
    if (memberData(lobby, me, cardKey) != text) il::callStatic(matchmaking(), "SetLobbyMemberData", {&lobby, il::str(cardKey), il::str(text)});
    Card general = mine;
    general.stage = Stage::Idle, general.turn = 0;
    if (hosting && lobbyData(lobby, modKey) != pack(general)) setLobbyData(lobby, modKey, pack(general));
}

static std::set<std::string> playersHere() {
    Object* items = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &items);
    std::set<std::string> out;
    for (Object* p : il::list(items))
        if (il::alive(p)) out.insert(il::text(il::call(p, "get_PlayerCode")));
    return out;
}

static std::vector<Member> readMembers(uint64_t lobby, uint64_t host, uint64_t me, bool world) {
    static std::map<uint64_t, std::pair<Card, double>> cards;
    auto here = world ? playersHere() : std::set<std::string>{};
    std::vector<Member> out;
    bool all = true;
    auto ids = membersOf(lobby);
    std::erase_if(cards, [&](auto& c) { return std::find(ids.begin(), ids.end(), c.first) == ids.end(); });
    for (uint64_t id : ids) {
        auto& [card, since] = cards.try_emplace(id, Card{}, now()).first->second;
        Card next;
        if (unpack(memberData(lobby, id, cardKey), next)) card = fresher(card, next) ? next : card;
        else if (!memberData(lobby, id, "leet.content").empty() || !memberData(lobby, id, "leet.menu").empty()) card.version = olderMod;
        bool known = card.version > 0, early = !known && now() - since < 10;
        all = all && (known || early || id == me);
        out.push_back({id, nameOf(id), card, known || early || id == me, id == host, id == me, id == me ? world : here.count(std::to_string(id)) > 0});
    }
    modded = all;
    return out;
}

static void logMembers(const std::vector<Member>& all) {
    static std::string last;
    std::string text = std::to_string(all.size()) + " in the lobby:";
    for (auto& m : all) text += std::string(m.host ? " host" : " friend") + (m.me ? " (me)" : "") + " " + (m.card.version ? versionText(m.card.version) + (m.card.full ? " full" : " friend build") : m.me ? "this version" : "no version") + ", " + logName(m.card.stage) + ";";
    if (all.empty()) text = "not in a lobby";
    if (text != last && !(last.empty() && all.empty())) log(text);
    last = text;
}

static void publish(uint64_t lobby, uint64_t host, uint64_t me, bool world) {
    View next;
    bool hosting = lobby && host == me;
    Card mine = myCard(hosting, world);
    std::vector<Member> all;
    if (lobby) shareCard(lobby, me, hosting, mine), all = readMembers(lobby, host, me, world);
    logMembers(all);
    next.inLobby = lobby != 0, next.host = hosting, next.world = world;
    next.busy = !hosting && joiner.busy(), next.failed = joiner.stage == Stage::Failed, next.retry = joiner.canRetry();
    next.shown = lobby || next.busy || next.failed;
    if (!hosting && joiner.stage != Stage::Joined) next.line = stageText(joiner, hostName, now());
    else if (hosting && !world) next.line = all.size() > 1 ? "Start the world and everyone here comes along." : "Invite friends. They wait here until you start.";
    next.notes = differences(mine, all);
    next.limit = lobby ? il::value(il::callStatic(matchmaking(), "GetLobbyMemberLimit", {&lobby}), 0) : 0;
    bool open = hosting ? world : hostStateOf(lobby ? lobbyData(lobby, "lobbyState") : "") == InGame;
    for (auto& m : all) next.rows.push_back({m.id, m.name.empty() ? "Player" : m.name, rowText(m, open) + "   " + shortVersion(m), hosting && !m.me, !m.me && (!m.known || (m.card.version && m.card.version != modVersion))});
    say(!hosting && joiner.stage != Stage::Joined ? next.line : "");
    std::lock_guard g(lock);
    shown = std::move(next);
}

void tick(bool world, bool) {
    static double last = -1, told = -1;
    if (now() - last < 0.2) return;
    last = now(), inWorldNow = world;
    hookAll();
    finishBail(), finishStop(), releaseFriends();
    uint64_t lobby = lobbyId(), me = lobby ? myId() : 0, host = lobby ? realHost(lobby) : 0;
    if (host && host != me)
        if (std::string name = nameOf(host); !name.empty()) hostName = name;
    if (lobby && host == me) {
        if (joiner.stage != Stage::Idle) joiner.dismiss();
        repairState(lobby, world);
    } else perform(joiner.see(look(lobby, host, me), now()));
    logStage();
    prologue::tick(lobby != 0, lobby && host == me, nameOf);
    if (now() - told < 0.5) return;
    told = now();
    lobby = lobbyId();
    publish(lobby, lobby ? host : 0, me, world);
}

void openLog() {
    log("log opened");
    std::wstring what = L"/select,\"" + logFile().wstring() + L"\"";
    std::thread([what] { ShellExecuteW(nullptr, L"open", L"explorer.exe", what.c_str(), nullptr, SW_SHOWNORMAL); }).detach();
}

void settings() {
    bool skip = skipPrologue;
    if (ui::gameTick("Skip the prologue when you play with friends", skip)) skipPrologue = skip, saveOptions();
    ui::hintText("Otherwise everyone starts the prologue at the same time in their own copy and sees how far the others are. The first one to finish takes everyone into the town. The host's choice counts.");
    ImGui::Dummy({1, 4 * ui::G});
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 10 * ui::G);
    if (ui::gameButton("Show multiplayer log", {330 * ui::G, 32 * ui::G}, 0x707070, 0x4D4D4D, 15)) openLog();
    ui::hintText("If joining goes wrong, both of you can send leet-multiplayer.log by hand. It has no names or Steam ids. Nothing is sent by itself.");
}

void demo(const View& sample) {
    std::lock_guard g(lock);
    shown = sample;
    statusText = sample.line;
}
}

extern const Module partyModule;
const Module partyModule{.name = "Multiplayer", .settings = party::settings};
