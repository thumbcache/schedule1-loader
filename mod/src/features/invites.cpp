#include "invites.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include "party.hpp"
#include "style.hpp"
#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>

namespace invites {
using namespace ui;
struct Pal { uint64_t id = 0; std::string name; int state = 0; bool playing = false, here = false; };
struct Sent { DWORD at = 0; bool ok = false; };
static std::atomic<bool> shown{false}, fresh{false}, wantSteam{false}, room{false};
static std::mutex lock;
static auto& pals = *new std::vector<Pal>;
static auto& asked = *new std::vector<uint64_t>;
static auto& sent = *new std::map<uint64_t, Sent>;
static std::string note;

static Class* friends() { return il::cls("Steamworks", "SteamFriends"); }
static Class* matchmaking() { return il::cls("Steamworks", "SteamMatchmaking"); }
static Object* lobbyObject() { return il::singleton(il::cls("ScheduleOne.Networking", "Lobby")); }
static uint64_t lobbyId() {
    Object* l = lobbyObject();
    return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0;
}

void open() { shown = fresh = true; }

static void scan() {
    struct GameInfo { uint64_t game; uint32_t ip; uint16_t port, query; uint64_t lobby; };
    int flags = 4, count = il::value(il::callStatic(friends(), "GetFriendCount", {&flags}), 0);
    std::vector<Pal> next;
    auto rows = party::view().rows;
    for (int i = 0; i < count && i < 500; i++) {
        Pal p;
        p.id = il::value(il::callStatic(friends(), "GetFriendByIndex", {&i, &flags}), uint64_t(0));
        if (!p.id) continue;
        p.name = il::text(il::callStatic(friends(), "GetFriendPersonaName", {&p.id}));
        p.state = il::value(il::callStatic(friends(), "GetFriendPersonaState", {&p.id}), 0);
        GameInfo info{};
        p.playing = il::value(il::callStatic(friends(), "GetFriendGamePlayed", {&p.id, &info}), false) && (info.game & 0xFFFFFF) == 3164500;
        p.here = std::any_of(rows.begin(), rows.end(), [&](auto& r) { return r.id == p.id; });
        next.push_back(std::move(p));
    }
    auto rank = [](const Pal& p) { return p.playing ? 0 : p.state ? 1 : 2; };
    std::sort(next.begin(), next.end(), [&](auto& a, auto& b) { return rank(a) != rank(b) ? rank(a) < rank(b) : a.name < b.name; });
    std::lock_guard g(lock);
    pals = std::move(next);
}

static void work() {
    static DWORD last, making;
    if (!shown) return;
    uint64_t lobby = lobbyId();
    std::vector<uint64_t> now;
    {
        std::lock_guard g(lock);
        now.swap(asked);
    }
    Object* l = lobbyObject();
    bool world = il::value(il::call(il::singleton(il::cls("ScheduleOne.Persistence", "LoadManager")), "get_IsGameLoaded"), false);
    if (!lobby && l && !world && GetTickCount() - making > 15000) {
        making = GetTickCount();
        party::prepareHost();
        il::call(l, "CreateLobby");
    }
    room = lobby != 0;
    for (uint64_t id : now) {
        bool ok = lobby && il::value(il::callStatic(matchmaking(), "InviteUserToLobby", {&lobby, &id}), false);
        party::log(ok ? "invite sent from the list" : lobby ? "steam did not send an invite" : "no lobby to invite to");
        std::lock_guard g(lock);
        sent[id] = {GetTickCount(), ok};
    }
    if (wantSteam.exchange(false) && lobby) il::callStatic(friends(), "ActivateGameOverlayInviteDialog", {&lobby});
    {
        std::lock_guard g(lock);
        note = lobby ? "Your friend gets the invite in the Steam chat and has to accept it there." : world ? "This world was started alone. Start it from Servers so that friends can join." : "Opening your lobby";
    }
    if (!fresh.exchange(false) && GetTickCount() - last < 3000) return;
    last = GetTickCount();
    scan();
}

static void menu() { work(); }
static void tick(const Frame&) { work(); }
static bool covers() { return shown; }
static void close() { shown = false; }

static void draw() {
    static float t;
    if (!shown && t == 0) return;
    t += ((shown ? 1.f : 0.f) - t) * std::min(1.f, ImGui::GetIO().DeltaTime * 13);
    if (!shown && t < 0.01f) t = 0;
    if (t == 0) return;
    std::vector<Pal> all;
    std::map<uint64_t, Sent> done;
    std::string line;
    {
        std::lock_guard g(lock);
        all = pals, done = sent, line = note;
    }
    if (gamePanel("invites", "Invite friends", 520, 430, t)) {
        ImGui::SetCursorScreenPos(inside(400, 17));
        if (gameButton("Back", {100 * G, 26 * G}, 0x707070, 0x4D4D4D, 14)) shown = false;
        ImGui::SetCursorScreenPos(inside(20, 60));
        gameContent("list", 480, 300);
        if (all.empty()) hintText("No Steam friends found. Check that Steam is online.");
        for (auto& p : all) {
            ImGui::PushID((void*)(uintptr_t)p.id);
            ImVec2 at = gameRow(p.name.c_str(), 30);
            float right = at.x + ImGui::GetContentRegionAvail().x;
            const char* state = p.here ? "In your lobby" : p.playing ? "In Schedule I" : p.state ? "Online" : "Offline";
            write({right - 200 * G, at.y + 15 * G}, state, 12, tone(p.playing || p.here ? 0x4AFF0A : p.state ? 0xFFFFFF : 0xA0A0A0));
            auto it = done.find(p.id);
            bool recent = it != done.end() && GetTickCount() - it->second.at < 6000;
            if (!p.here) {
                ImGui::SetCursorScreenPos({right - 92 * G, at.y + 4 * G});
                ImGui::BeginDisabled(!room || recent);
                if (gameButton(recent ? it->second.ok ? "Sent" : "Failed" : "Invite", {80 * G, 22 * G}, 0x278218, 0x3BB727, 12, room ? 1 : 0.3f, semiItalic)) {
                    std::lock_guard g(lock);
                    asked.push_back(p.id);
                }
                ImGui::EndDisabled();
            }
            ImGui::SetCursorScreenPos({at.x, at.y + 30 * G});
            ImGui::Dummy({1, 0});
            ImGui::PopID();
        }
        endGameContent();
        write(inside(20, 378), line.c_str(), 12, tone(0xA8A8A8));
        ImGui::SetCursorScreenPos(inside(20, 394));
        if (gameButton("Use the Steam window", {170 * G, 24 * G}, 0x707070, 0x4D4D4D, 12)) wantSteam = true;
    }
    endGamePanel();
}

static void demo() {
    static bool given;
    if (given || !GetEnvironmentVariableA("LEET_INVITES", nullptr, 0)) return;
    given = true;
    std::lock_guard g(lock);
    pals = {{1, "Alex", 1, true, true}, {2, "Sam", 1, true, false}, {3, "Robin", 1, false, false}, {4, "Kim", 0, false, false}};
    sent[3] = {GetTickCount(), true};
    note = "Your friend gets the invite in the Steam chat and has to accept it there.";
    shown = room = true;
}
}

extern const Module invitesModule;
const Module invitesModule{.name = "invites", .menu = invites::menu, .tick = invites::tick, .draw = invites::draw, .covers = invites::covers, .close = invites::close, .demo = invites::demo};
