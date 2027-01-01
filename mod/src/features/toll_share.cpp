#include "il2cpp.hpp"
#include "toll_game.hpp"
#include <ctime>

namespace toll::share {
static constexpr const char* key = "leet.toll";
static std::vector<Friend> friends;
static std::string sent;
static uint64_t room, me;
static float wait;

static Class* lobbies() { return il::cls("Steamworks", "SteamMatchmaking"); }
static uint64_t lobbyId() {
    Object* l = il::singleton(il::cls("ScheduleOne.Networking", "Lobby"));
    return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0;
}
uint64_t self() { return me; }
long long number() {
    static long long last;
    return last = std::max(last + 1, (long long)std::time(nullptr) * 100);
}

static void place(const Frame& f, V mine) {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &all);
    for (auto& friendly : friends) friendly.here = false;
    for (Object* p : il::list(all)) {
        if (!il::alive(p) || p == f.player) continue;
        uint64_t id = strtoull(il::text(il::call(p, "get_PlayerCode")).c_str(), nullptr, 10);
        for (auto& friendly : friends)
            if (friendly.id == id) {
                friendly.here = true, friendly.name = il::text(il::call(p, "get_PlayerName"));
                friendly.at = camera::vec(camera::transformOf(p), "get_position"), friendly.away = use::length(friendly.at - mine);
            }
    }
}

static void readAll() {
    int count = il::value(il::callStatic(lobbies(), "GetNumLobbyMembers", {&room}), 0);
    std::vector<Friend> now;
    for (int i = 0; i < count; i++) {
        uint64_t id = il::value(il::callStatic(lobbies(), "GetLobbyMemberByIndex", {&room, &i}), uint64_t(0));
        if (!id || id == me) continue;
        Friend one;
        one.id = id;
        if (read(il::text(il::callStatic(lobbies(), "GetLobbyMemberData", {&room, &id, il::str(key)})), one.report)) now.push_back(std::move(one));
    }
    friends = std::move(now);
}

std::vector<Friend>& tick(const Frame& f, const Report& mine) {
    if ((wait -= f.dt) > 0) return friends;
    wait = 0.3f;
    uint64_t now = lobbyId();
    if (now != room) room = now, sent.clear(), friends.clear();
    if (!room) return friends;
    if (!me) me = il::value(il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID"), uint64_t(0));
    if (std::string text = write(mine); text != sent) {
        il::callStatic(lobbies(), "SetLobbyMemberData", {&room, il::str(key), il::str(text)});
        if (sent.empty()) logf("toll: shared with the lobby");
        sent = text;
    }
    readAll();
    place(f, camera::vec(camera::transformOf(f.player), "get_position"));
    return friends;
}

void clear() { friends.clear(), sent.clear(), room = 0, wait = 0; }
}
