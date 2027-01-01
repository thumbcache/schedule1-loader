#include "gangs.hpp"
#include "il2cpp.hpp"
#include <cstdio>

namespace gangs {
static constexpr const char* key = "leet.gangs";
static std::string published, received;

static uint64_t lobbyId() {
    Object* l = il::singleton(il::cls("ScheduleOne.Networking", "Lobby"));
    return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0;
}
static Class* lobbies() { return il::cls("Steamworks", "SteamMatchmaking"); }

static std::string packAll(const Board& b, const Battle& f) {
    char tail[48];
    snprintf(tail, sizeof tail, "\n%d %d %d %d %d", f.on, f.gang, f.street, f.standing, f.total);
    return pack(b) + tail;
}

void publish(const Board& b, const Battle& battle) {
    static uint64_t last;
    static DWORD tried;
    uint64_t lobby = lobbyId();
    if (lobby != last) last = lobby, published.clear();
    if (!lobby || GetTickCount() - tried < 1000) return;
    tried = GetTickCount();
    std::string text = packAll(b, battle);
    if (text == published || text.size() > 8000) return;
    bool ok = il::value(il::callStatic(lobbies(), "SetLobbyData", {&lobby, il::str(key), il::str(text)}), false);
    static bool said;
    if (!said || !ok) said = true, logf("gangs: streets shared with the lobby %s", ok ? "ok" : "failed");
    if (ok) published = text;
}

static bool readBattle(const std::string& text, Battle& f) {
    int on = 0;
    Battle n;
    if (sscanf(text.c_str(), "%d %d %d %d %d", &on, &n.gang, &n.street, &n.standing, &n.total) != 5) return false;
    if (n.gang < 0 || n.gang >= crews || n.street < 0 || n.street >= (int)streets.size()) return false;
    n.on = on != 0;
    f = n;
    return true;
}

bool receive(Board& b, Battle& battle) {
    uint64_t lobby = lobbyId();
    std::string text = lobby ? il::text(il::callStatic(lobbies(), "GetLobbyData", {&lobby, il::str(key)})) : "";
    if (text.empty() || text == received) return false;
    received = text;
    size_t line = text.find('\n');
    if (line == std::string::npos || !unpack(text.substr(0, line), b) || !readBattle(text.substr(line + 1), battle)) return logf("gangs: the host's streets could not be read"), false;
    return true;
}

void clearShare() { published.clear(), received.clear(); }
}
