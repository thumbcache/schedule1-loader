#include "weapons.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "inventory_slot.hpp"
#include "module.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>

namespace weapons {
static const char* const version = "guns3+clothes1+drinks1+drugs1+attach3+meds1+goods2";
static std::atomic<bool> on{true}, replaceAsked{false};
static std::mutex lock;
static std::string noteText, whyText;
static DWORD noteAt;
static bool matched = true, settled, selling;
static float worldTime, sinceCheck, unmatched;

void say(const std::string& text) {
    std::lock_guard g(lock);
    noteText = text, noteAt = GetTickCount();
}

static void setWhy(const std::string& why) {
    std::lock_guard g(lock);
    whyText = why;
}

static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-weapons.ini"; }
static void loadOptions() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);)
        if (line == "on=0") on = false;
}
static void saveOptions() { std::ofstream(file()) << "on=" << on.load() << '\n'; }

static Class* lobbies() { return il::cls("Steamworks", "SteamMatchmaking"); }
static uint64_t idFrom(Object* boxed) { return il::value(boxed, uint64_t(0)); }
static uint64_t lobbyId() {
    Object* l = il::singleton(il::cls("ScheduleOne.Networking", "Lobby"));
    return l ? idFrom(il::call(l, "get_LobbyID")) : 0;
}
static std::string memberVersion(uint64_t lobby, uint64_t who) { return il::text(il::callStatic(lobbies(), "GetLobbyMemberData", {&lobby, &who, il::str("leet.content")})); }
static std::string lobbyVersion(uint64_t lobby) { return il::text(il::callStatic(lobbies(), "GetLobbyData", {&lobby, il::str("leet.content")})); }

static int playersHere() {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &all);
    int count = 0;
    for (Object* p : il::list(all)) count += il::alive(p);
    return count;
}

static void publish(uint64_t lobby, uint64_t me) {
    std::string mine = on ? version : "";
    if (memberVersion(lobby, me) != mine) il::callStatic(lobbies(), "SetLobbyMemberData", {&lobby, il::str("leet.content"), il::str(mine)});
    if (idFrom(il::callStatic(lobbies(), "GetLobbyOwner", {&lobby})) != me) return;
    if (lobbyVersion(lobby) != mine) il::callStatic(lobbies(), "SetLobbyData", {&lobby, il::str("leet.content"), il::str(mine)});
}

static std::string mismatch() {
    if (!on) return "Custom guns and tools are turned off in the settings.";
    uint64_t lobby = lobbyId();
    int players = playersHere();
    if (!lobby) return players > 1 ? "Custom guns and tools only work with friends who joined through Steam." : "";
    uint64_t me = idFrom(il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID"));
    if (!me) return "Custom guns and tools are off because Steam did not answer.";
    publish(lobby, me);
    if (lobbyVersion(lobby) != version) return "Custom guns and tools are off because the host does not have the same version.";
    int count = il::value(il::callStatic(lobbies(), "GetNumLobbyMembers", {&lobby}), 0);
    for (int i = 0; i < count; i++) {
        uint64_t id = idFrom(il::callStatic(lobbies(), "GetLobbyMemberByIndex", {&lobby, &i}));
        if (!id || memberVersion(lobby, id) == version) continue;
        std::string name = il::text(il::callStatic(il::cls("Steamworks", "SteamFriends"), "GetFriendPersonaName", {&id}));
        return "Custom guns and tools are off because " + (name.empty() ? "a player" : name) + " does not have the same version.";
    }
    return players > count ? "Custom guns and tools are off because a player is not in the Steam lobby." : "";
}

bool contentOpen() { return selling; }
bool readyForFriends() { return (settled && !matched) || mismatch().empty(); }

bool allow(const std::string& id) {
    if (!donorOf(id)) return true;
    std::string why = mismatch();
    if (why.empty() && !savesReady()) why = "Your save is still being copied to leet-backups. Try again in a moment.";
    if (why.empty()) return true;
    say(why);
    return false;
}

static void menu() {
    static DWORD last;
    if (GetTickCount() - last < 250) return;
    last = GetTickCount();
    hookNames();
    registerItems();
    buildNext();
    if (uint64_t lobby = lobbyId())
        if (uint64_t me = idFrom(il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID"))) publish(lobby, me);
}

static void enter(const Frame& f) {
    worldTime = sinceCheck = unmatched = 0;
    matched = true, settled = false;
    setWhy("");
    forgetGun();
    savesEnter(f.host);
}

static void check(float dt) {
    registerItems();
    buildNext();
    Object* loader = il::singleton(il::cls("ScheduleOne.Persistence", "LoadManager"));
    settled = worldTime > 6 && loader && il::value(il::call(loader, "get_IsGameLoaded"), false);
    std::vector<Object*> pack;
    settled = settled && (worldTime > 25 || inv::backpack(pack));
    std::string why = mismatch();
    unmatched = why.empty() ? 0 : unmatched + dt;
    bool now = why.empty() || (matched && unmatched < 2.5f);
    if (now != matched) {
        logf("weapons: custom items %s", now ? "on" : "off");
        if (!now && on) say(why);
    }
    matched = now;
    setWhy(why);
    savesTick(matched, settled);
    selling = settled && matched && why.empty();
    if (settled) stockShop(selling);
}

static void tick(const Frame& f) {
    worldTime += f.dt, sinceCheck += f.dt;
    animateGun(f.gun, f.dt);
    if (replaceAsked.exchange(false)) {
        int count = replaceForGood();
        say(count ? "Replaced " + std::to_string(count) + " custom items. Save the game to keep it that way." : "There were no custom items to replace.");
    }
    if (sinceCheck < 0.5f) return;
    check(sinceCheck);
    sinceCheck = 0;
}

static void leave() {
    selling = settled = false;
    forgetGun();
    forgetShop();
    savesLeave();
}

static void drawNote() {
    std::string text;
    DWORD at;
    {
        std::lock_guard g(lock);
        text = noteText, at = noteAt;
    }
    float age = (GetTickCount() - at) / 1000.f;
    if (text.empty() || age > 6) return;
    float alpha = std::min({1.f, age * 5, (6 - age) * 2});
    ImGuiIO& io = ImGui::GetIO();
    ui::G = std::max(io.DisplaySize.y / 1080, 0.6f);
    float px = 18, pad = 16 * ui::G;
    ImVec2 size = ui::measure(text.c_str(), px);
    ImVec2 from{std::floor((io.DisplaySize.x - size.x) / 2 - pad), std::floor(io.DisplaySize.y * 0.16f)}, to{from.x + size.x + pad * 2, from.y + size.y + pad * 1.4f};
    ImGui::SetNextWindowPos(from);
    ImGui::SetNextWindowSize({to.x - from.x, to.y - from.y});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::Begin("##weapons note", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::GetWindowDrawList()->AddRectFilled(from, to, ui::tone(0x000000, 0.82f * alpha), 4 * ui::G);
    ui::write({from.x + pad, (from.y + to.y) / 2}, text.c_str(), px, ui::tone(0xFFFFFF, alpha));
    ImGui::End();
    ImGui::PopStyleVar();
}

static void settings() {
    static DWORD asked;
    bool value = on;
    if (ui::gameTick("Custom guns and tools", value)) on = value, saveOptions();
    std::string why;
    {
        std::lock_guard g(lock);
        why = whyText;
    }
    ui::hintText(why.empty() ? "In multiplayer everyone needs the same version of this mod." : why.c_str());
    ImGui::Dummy({1, 4 * ui::G});
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 10 * ui::G);
    bool sure = asked && GetTickCount() - asked < 4000;
    if (ui::gameButton(sure ? "Press again to replace them" : "Replace custom items with vanilla ones", {330 * ui::G, 32 * ui::G}, 0x707070, 0x4D4D4D, 15)) {
        if (sure) replaceAsked = true, asked = 0;
        else asked = GetTickCount();
    }
}

static std::atomic<int> demoMode{0};
static void draw() {
    drawNote();
    if (demoMode != 1) return;
    ui::G = 1.5f;
    if (ui::gamePanel("weapons", "Settings", 700, 360, 1)) {
        static const char* tabs[] = {"Mods"};
        static int tab;
        ui::gameTabs(tabs, 1, tab);
        ui::gameContent("weapons", 660, 260);
        settings();
        ui::endGameContent();
    }
    ui::endGamePanel();
}

static bool covers() { return demoMode == 1; }
static void close() { demoMode = 0; }

static void demo() {
    static bool begun;
    if (begun) return;
    begun = true;
    char text[16] = "";
    GetEnvironmentVariableA("LEET_WEAPONS", text, sizeof text);
    demoMode = std::string(text) == "settings";
    if (*text) say("Custom guns and tools are off because Mason does not have the same version.");
}
}

extern const Module weaponsModule;
const Module weaponsModule{.name = "weapons", .load = weapons::loadOptions, .save = weapons::saveOptions, .menu = weapons::menu, .enter = weapons::enter, .tick = weapons::tick, .leave = weapons::leave, .draw = weapons::draw, .settings = weapons::settings, .covers = weapons::covers, .close = weapons::close, .demo = weapons::demo};
