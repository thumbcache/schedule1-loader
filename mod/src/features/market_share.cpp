#include "il2cpp.hpp"
#include "market.hpp"
#include <algorithm>
#include <ctime>
#include <sstream>

namespace market {
static constexpr const char *boardKey = "leet.market", *askKey = "leet.market.ask", *replyKey = "leet.market.reply";
static std::string published, received, lastReply;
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
static std::string lobbyData(uint64_t lobby, const char* key) { return il::text(il::callStatic(lobbies(), "GetLobbyData", {&lobby, il::str(key)})); }
static bool setLobbyData(uint64_t lobby, const char* key, const std::string& value) { return il::value(il::callStatic(lobbies(), "SetLobbyData", {&lobby, il::str(key), il::str(value)}), false); }

uint64_t me() { return lobbyId() ? il::value(il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID"), uint64_t(0)) : 0; }

void share(const Board& b) {
    static uint64_t last;
    uint64_t lobby = lobbyId();
    if (lobby != last) last = lobby, published.clear();
    std::string now = lobby ? pack(b) : "";
    if (now == published) return;
    bool ok = setLobbyData(lobby, boardKey, now);
    static bool said;
    if (!said || !ok) logf("market: shared with the lobby %s, %d letters", ok ? "ok" : "failed", (int)now.size()), said = true;
    if (ok) published = now;
}

static void join(uint64_t lobby) {
    if (!lobby || announced == lobby) return;
    announced = lobby, recent.clear();
    setMemberData(lobby, askKey, "");
    lastReply = lobbyData(lobby, replyKey);
}

bool receive(Board& b) {
    uint64_t lobby = lobbyId();
    join(lobby);
    std::string text = lobby ? lobbyData(lobby, boardKey) : "";
    if (text.empty() || text == received) return false;
    received = text;
    return unpack(text, b);
}

void ask(const std::string& id, float price) {
    static long long number;
    uint64_t lobby = lobbyId();
    if (!lobby) return;
    join(lobby);
    number = std::max(number + 1, (long long)std::time(nullptr) * 100);
    recent.push_back(std::to_string(number) + "|" + id + "|" + std::to_string((int)price));
    if (recent.size() > 6) recent.erase(recent.begin());
    std::string all;
    for (auto& r : recent) all += r + "\n";
    setMemberData(lobby, askKey, all);
}

static void readAsks(uint64_t lobby, uint64_t id, std::vector<Ask>& out) {
    auto [last, fresh] = handled.try_emplace(id, 0);
    std::istringstream all(memberData(lobby, id, askKey));
    int count = 0;
    for (std::string line; std::getline(all, line) && count++ < 6;) {
        auto a = line.find('|'), b = line.rfind('|');
        long long number = std::atoll(line.c_str());
        if (a == std::string::npos || b == a || number <= last->second) continue;
        last->second = number;
        if (!fresh) out.push_back({id, line.substr(a + 1, std::min<size_t>(b - a - 1, 40)), (float)std::atof(line.c_str() + b + 1)});
    }
}

std::vector<Ask> asked() {
    std::vector<Ask> out;
    uint64_t lobby = lobbyId(), self = me();
    int count = lobby ? il::value(il::callStatic(lobbies(), "GetNumLobbyMembers", {&lobby}), 0) : 0;
    for (int i = 0; i < count; i++) {
        uint64_t id = il::value(il::callStatic(lobbies(), "GetLobbyMemberByIndex", {&lobby, &i}), uint64_t(0));
        if (id && id != self) readAsks(lobby, id, out);
    }
    return out;
}

void reply(uint64_t who, const std::string& text) {
    static unsigned number;
    if (uint64_t lobby = lobbyId()) setLobbyData(lobby, replyKey, std::to_string(who) + "|" + std::to_string(++number + (unsigned)std::time(nullptr)) + "|" + text);
}

bool answer(std::string& text) {
    uint64_t lobby = lobbyId();
    std::string now = lobby ? lobbyData(lobby, replyKey) : "";
    if (now.empty() || now == lastReply) return false;
    lastReply = now;
    auto a = now.find('|'), b = now.find('|', a + 1);
    if (b == std::string::npos || b + 2 > now.size() || std::strtoull(now.c_str(), nullptr, 10) != me()) return false;
    text = now.substr(b + 1, 90);
    return true;
}

void clearShare() {
    published.clear(), received.clear(), recent.clear(), handled.clear(), lastReply.clear();
    announced = 0;
}
}
