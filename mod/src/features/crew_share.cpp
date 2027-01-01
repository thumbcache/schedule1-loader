#include "defence.hpp"
#include "il2cpp.hpp"
#include <ctime>
#include <map>
#include <sstream>

namespace defence::crew {
static constexpr const char *stateKey = "leet.crew", *askKey = "leet.crew.ask", *hereKey = "leet.crew.on";
static std::string published, received, shown;
static std::vector<std::string> recent;
static std::map<uint64_t, long long> handled;
static uint64_t announced;

static uint64_t lobbyId() {
    Object* l = il::singleton(il::cls("ScheduleOne.Networking", "Lobby"));
    return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0;
}
static Class* lobbies() { return il::cls("Steamworks", "SteamMatchmaking"); }
static std::string memberData(uint64_t lobby, uint64_t who, const char* key) { return il::text(il::callStatic(lobbies(), "GetLobbyMemberData", {&lobby, &who, il::str(key)})); }
static void setMemberData(uint64_t lobby, const char* key, const std::string& value) { il::callStatic(lobbies(), "SetLobbyMemberData", {&lobby, il::str(key), il::str(value)}); }
static uint64_t me() { return il::value(il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID"), uint64_t(0)); }

static std::vector<uint64_t> others(uint64_t lobby) {
    std::vector<uint64_t> out;
    uint64_t self = lobby ? me() : 0;
    int count = lobby ? il::value(il::callStatic(lobbies(), "GetNumLobbyMembers", {&lobby}), 0) : 0;
    for (int i = 0; i < count; i++)
        if (uint64_t id = il::value(il::callStatic(lobbies(), "GetLobbyMemberByIndex", {&lobby, &i}), uint64_t(0)); id && id != self) out.push_back(id);
    return out;
}

static void join(uint64_t lobby) {
    if (!lobby || announced == lobby) return;
    announced = lobby, recent.clear(), shown.clear();
    setMemberData(lobby, askKey, "");
}

void publish(const std::string& state) {
    static uint64_t last;
    uint64_t lobby = lobbyId();
    if (lobby != last) last = lobby, published.clear();
    if (!lobby || state == published || state.size() > 7500) return;
    bool ok = il::value(il::callStatic(lobbies(), "SetLobbyData", {&lobby, il::str(stateKey), il::str(state)}), false);
    static bool said;
    if (!said || !ok) said = true, logf("crew: shared with the lobby %s, %d letters", ok ? "ok" : "failed", (int)state.size());
    if (ok) published = state;
}

bool receive(std::string& state) {
    uint64_t lobby = lobbyId();
    join(lobby);
    std::string now = lobby ? il::text(il::callStatic(lobbies(), "GetLobbyData", {&lobby, il::str(stateKey)})) : "";
    if (now.empty() || now == received) return false;
    state = received = now;
    return true;
}

void ask(const std::string& line) {
    static long long number;
    uint64_t lobby = lobbyId();
    if (!lobby) return;
    join(lobby);
    number = std::max(number + 1, (long long)std::time(nullptr) * 100);
    recent.push_back(std::to_string(number) + "|" + line);
    if (recent.size() > 6) recent.erase(recent.begin());
    std::string all;
    for (auto& r : recent) all += r + "\n";
    setMemberData(lobby, askKey, all);
}

static void read(uint64_t lobby, uint64_t id, std::vector<std::string>& out) {
    auto [last, fresh] = handled.try_emplace(id, 0);
    std::istringstream all(memberData(lobby, id, askKey));
    int count = 0;
    for (std::string line; std::getline(all, line) && count++ < 6;) {
        auto bar = line.find('|');
        long long number = std::atoll(line.c_str());
        if (bar == std::string::npos || number <= last->second) continue;
        last->second = number;
        if (!fresh) out.push_back(line.substr(bar + 1, 80));
    }
}

std::vector<std::string> asked() {
    std::vector<std::string> out;
    uint64_t lobby = lobbyId();
    for (uint64_t id : others(lobby)) read(lobby, id, out);
    return out;
}

void busy(bool now) {
    uint64_t lobby = lobbyId();
    std::string value = now ? "busy" : "here";
    join(lobby);
    if (!lobby || value == shown) return;
    shown = value;
    setMemberData(lobby, hereKey, value);
}

bool anyoneBusy() {
    uint64_t lobby = lobbyId();
    for (uint64_t id : others(lobby))
        if (memberData(lobby, id, hereKey) != "here") return true;
    return false;
}

std::vector<std::string> members() {
    std::vector<std::string> out;
    uint64_t lobby = lobbyId();
    for (uint64_t id : others(lobby))
        if (!memberData(lobby, id, hereKey).empty()) out.push_back(il::text(il::callStatic(il::cls("Steamworks", "SteamFriends"), "GetFriendPersonaName", {&id})));
    return out;
}

void clear() {
    if (uint64_t lobby = lobbyId(); lobby && announced == lobby) setMemberData(lobby, hereKey, "away");
    published.clear(), received.clear(), shown.clear(), recent.clear(), handled.clear();
    announced = 0;
}
}
