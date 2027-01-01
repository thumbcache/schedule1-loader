#include "il2cpp.hpp"
#include "robbery.hpp"
#include <ctime>
#include <map>
#include <sstream>

namespace robbery {
static constexpr const char *boardKey = "leet.robbery", *saidKey = "leet.robbery.said", *askKey = "leet.robbery.ask";
static std::string published, publishedSaid, received, receivedSaid;
static std::vector<std::string> recent;
static std::map<uint64_t, long long> handled;
static uint64_t announced, hosted;
static long long heard = -1;

static uint64_t lobbyId() {
    Object* l = il::singleton(il::cls("ScheduleOne.Networking", "Lobby"));
    return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0;
}
static Class* lobbies() { return il::cls("Steamworks", "SteamMatchmaking"); }
static std::string lobbyData(uint64_t lobby, const char* key) { return il::text(il::callStatic(lobbies(), "GetLobbyData", {&lobby, il::str(key)})); }
static bool setLobbyData(uint64_t lobby, const char* key, const std::string& value) { return il::value(il::callStatic(lobbies(), "SetLobbyData", {&lobby, il::str(key), il::str(value)}), false); }
static void setMemberData(uint64_t lobby, const std::string& value) { il::callStatic(lobbies(), "SetLobbyMemberData", {&lobby, il::str(askKey), il::str(value)}); }

static void put(uint64_t lobby, const char* key, const std::string& text, std::string& last) {
    if (text == last) return;
    bool ok = setLobbyData(lobby, key, text);
    static bool said;
    if (!said || !ok) said = true, logf("robbery: shared with the lobby %s", ok ? "ok" : "failed");
    if (ok) last = text;
}

void share(const std::string& board, const std::vector<Said>& said) {
    static long long number = 0;
    uint64_t lobby = lobbyId();
    if (lobby != hosted) hosted = lobby, published.clear(), publishedSaid.clear();
    if (!lobby) return;
    put(lobby, boardKey, board, published);
    if (said.empty()) return;
    std::string all;
    for (auto& s : said) number = std::max(number + 1, (long long)std::time(nullptr) * 100), all += std::to_string(number) + "|" + std::to_string(s.shop) + "|" + s.text + "\n";
    put(lobby, saidKey, all, publishedSaid);
}

static void join(uint64_t lobby) {
    if (!lobby || announced == lobby) return;
    announced = lobby, recent.clear();
    setMemberData(lobby, "");
}

static void hear(const std::string& text, std::vector<Said>& out) {
    std::istringstream in(text);
    long long last = heard < 0 ? 0 : heard;
    for (std::string line; std::getline(in, line);) {
        auto a = line.find('|'), b = line.find('|', a + 1);
        long long number = std::atoll(line.c_str());
        if (a == std::string::npos || b == std::string::npos || number <= last) continue;
        last = number;
        if (heard >= 0) out.push_back({line.substr(b + 1, 160), std::atoi(line.c_str() + a + 1)});
    }
    heard = last;
}

bool receive(std::string& board, std::vector<Said>& said) {
    uint64_t lobby = lobbyId();
    join(lobby);
    std::string text = lobby ? lobbyData(lobby, boardKey) : "", lines = lobby ? lobbyData(lobby, saidKey) : "";
    if (lines != receivedSaid || heard < 0) receivedSaid = lines, hear(lines, said);
    if (text == received) return false;
    board = received = text;
    return true;
}

void request(const std::string& line) {
    static long long number;
    uint64_t lobby = lobbyId();
    if (!lobby) return;
    join(lobby);
    number = std::max(number + 1, (long long)std::time(nullptr) * 100);
    recent.push_back(std::to_string(number) + "|" + line);
    if (recent.size() > 12) recent.erase(recent.begin());
    std::string all;
    for (auto& r : recent) all += r + "\n";
    setMemberData(lobby, all);
}

static void read(uint64_t lobby, uint64_t id, std::vector<std::pair<uint64_t, std::string>>& out) {
    auto [last, fresh] = handled.try_emplace(id, 0);
    std::istringstream asked(il::text(il::callStatic(lobbies(), "GetLobbyMemberData", {&lobby, &id, il::str(askKey)})));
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
    uint64_t lobby = lobbyId();
    if (!lobby) return out;
    uint64_t self = il::value(il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID"), uint64_t(0));
    int count = il::value(il::callStatic(lobbies(), "GetNumLobbyMembers", {&lobby}), 0);
    for (int i = 0; i < count; i++) {
        uint64_t id = il::value(il::callStatic(lobbies(), "GetLobbyMemberByIndex", {&lobby, &i}), uint64_t(0));
        if (id && id != self) read(lobby, id, out);
    }
    return out;
}

void clearShare() {
    published.clear(), publishedSaid.clear(), received.clear(), receivedSaid.clear(), recent.clear(), handled.clear();
    announced = hosted = 0, heard = -1;
}
}
