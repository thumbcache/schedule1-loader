#include "il2cpp.hpp"
#include "jobs.hpp"
#include <ctime>
#include <map>
#include <sstream>

namespace jobs {
static constexpr const char *boardKey = "leet.jobs", *askKey = "leet.jobs.ask", *hereKey = "leet.jobs.on";
static std::string published, received;
static std::vector<std::string> recent;
static std::map<uint64_t, long long> handled;
static uint64_t announced;

static uint64_t lobbyId() {
    Object* l = il::singleton(il::cls("ScheduleOne.Networking", "Lobby"));
    return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0;
}
static Class* cLobbies() { return il::cls("Steamworks", "SteamMatchmaking"); }
static std::string memberData(uint64_t lobby, uint64_t who, const char* key) { return il::text(il::callStatic(cLobbies(), "GetLobbyMemberData", {&lobby, &who, il::str(key)})); }
static void setMemberData(uint64_t lobby, const char* key, const std::string& value) { il::callStatic(cLobbies(), "SetLobbyMemberData", {&lobby, il::str(key), il::str(value)}); }

uint64_t me() {
    return lobbyId() ? il::value(il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID"), uint64_t(0)) : 0;
}

bool partner(uint64_t id) {
    uint64_t lobby = lobbyId();
    return lobby && id && memberData(lobby, id, hereKey) == "1";
}

void publish(const Board& b) {
    static uint64_t last;
    static DWORD sent;
    uint64_t lobby = lobbyId();
    if (lobby != last) last = lobby, published.clear();
    std::string still = pack(b, true);
    if (!lobby || (still == published && (!b.active() || GetTickCount() - sent < 10000))) return;
    bool ok = il::value(il::callStatic(cLobbies(), "SetLobbyData", {&lobby, il::str(boardKey), il::str(pack(b))}), false);
    static bool said;
    if (!said || !ok) logf("jobs: board shared with the lobby %s", ok ? "ok" : "failed"), said = true;
    if (ok) published = still;
    sent = GetTickCount();
}

static void announce(uint64_t lobby) {
    if (!lobby || announced == lobby) return;
    announced = lobby;
    recent.clear();
    setMemberData(lobby, askKey, "");
    setMemberData(lobby, hereKey, "1");
}

bool receive(Board& b) {
    uint64_t lobby = lobbyId();
    announce(lobby);
    std::string text = lobby ? il::text(il::callStatic(cLobbies(), "GetLobbyData", {&lobby, il::str(boardKey)})) : "";
    if (text == received) return false;
    received = text;
    if (text.empty() || unpack(text, b)) return true;
    logf("jobs: the host's board could not be read");
    return false;
}

void request(const std::string& line) {
    static long long number;
    uint64_t lobby = lobbyId();
    if (!lobby) return;
    announce(lobby);
    number = std::max(number + 1, (long long)std::time(nullptr) * 100);
    recent.push_back(std::to_string(number) + "|" + line);
    if (recent.size() > 12) recent.erase(recent.begin());
    std::string all;
    for (auto& r : recent) all += r + "\n";
    setMemberData(lobby, askKey, all);
}

static void read(uint64_t lobby, uint64_t id, std::vector<std::pair<uint64_t, std::string>>& out) {
    auto [last, fresh] = handled.try_emplace(id, 0);
    std::istringstream asked(memberData(lobby, id, askKey));
    int count = 0;
    for (std::string line; std::getline(asked, line) && count++ < 12;) {
        auto bar = line.find('|');
        long long number = std::atoll(line.c_str());
        if (bar == std::string::npos || number <= last->second) continue;
        last->second = number;
        if (!fresh) out.push_back({id, line.substr(bar + 1, 40)});
    }
}

std::vector<std::pair<uint64_t, std::string>> requests() {
    std::vector<std::pair<uint64_t, std::string>> out;
    uint64_t lobby = lobbyId(), self = me();
    int count = lobby ? il::value(il::callStatic(cLobbies(), "GetNumLobbyMembers", {&lobby}), 0) : 0;
    for (int i = 0; i < count; i++) {
        uint64_t id = il::value(il::callStatic(cLobbies(), "GetLobbyMemberByIndex", {&lobby, &i}), uint64_t(0));
        if (id && id != self) read(lobby, id, out);
    }
    return out;
}

void clearShare() {
    published.clear(), received.clear(), recent.clear(), handled.clear();
    announced = 0;
}
}
