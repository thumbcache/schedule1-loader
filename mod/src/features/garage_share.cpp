#include "garage.hpp"
#include <algorithm>
#include <ctime>
#include <map>
#include <sstream>

namespace garage {
static constexpr const char *carsKey = "leet.garage", *askKey = "leet.garage.ask", *replyKey = "leet.garage.reply";
static std::string published, received, lastReply;
static std::vector<std::string> recent;
static std::map<uint64_t, long long> handled;
static uint64_t announced;

static uint64_t lobbyId() {
    Object* l = il::singleton(il::cls("ScheduleOne.Networking", "Lobby"));
    return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0;
}
static Class* lobbies() { return il::cls("Steamworks", "SteamMatchmaking"); }
static uint64_t me() { return il::value(il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID"), uint64_t(0)); }
static std::string lobbyData(uint64_t lobby, const char* key) { return il::text(il::callStatic(lobbies(), "GetLobbyData", {&lobby, il::str(key)})); }
static bool setLobbyData(uint64_t lobby, const char* key, const std::string& value) { return il::value(il::callStatic(lobbies(), "SetLobbyData", {&lobby, il::str(key), il::str(value)}), false); }
static void setMemberData(uint64_t lobby, const std::string& value) { il::callStatic(lobbies(), "SetLobbyMemberData", {&lobby, il::str(askKey), il::str(value)}); }

bool shareable() { return lobbyId() != 0; }

void share(const std::string& cars) {
    static uint64_t last;
    uint64_t lobby = lobbyId();
    if (lobby != last) last = lobby, published.clear();
    if (!lobby || cars == published) return;
    bool ok = setLobbyData(lobby, carsKey, cars);
    static bool said;
    if (!said || !ok) said = true, logf("garage: shared with the lobby %s, %d letters", ok ? "ok" : "failed", (int)cars.size());
    if (ok) published = cars;
}

static void join(uint64_t lobby) {
    if (!lobby || announced == lobby) return;
    announced = lobby, recent.clear();
    setMemberData(lobby, "");
    lastReply = lobbyData(lobby, replyKey);
}

bool receive(std::string& cars) {
    uint64_t lobby = lobbyId();
    join(lobby);
    std::string text = lobby ? lobbyData(lobby, carsKey) : "";
    if (text == received) return false;
    cars = received = text;
    return true;
}

void ask(const Ask& a) {
    static long long number;
    uint64_t lobby = lobbyId();
    if (!lobby) return;
    join(lobby);
    number = std::max(number + 1, (long long)std::time(nullptr) * 100);
    std::ostringstream line;
    line << number << ' ' << a.kind << ' ' << a.vehicle << ' ' << a.work << ' ' << a.level << ' ' << (int)a.price;
    recent.push_back(line.str());
    if (recent.size() > 6) recent.erase(recent.begin());
    std::string all;
    for (auto& r : recent) all += r + "\n";
    setMemberData(lobby, all);
}

static void read(uint64_t lobby, uint64_t id, std::vector<Ask>& out) {
    auto [last, fresh] = handled.try_emplace(id, 0);
    std::istringstream all(il::text(il::callStatic(lobbies(), "GetLobbyMemberData", {&lobby, &id, il::str(askKey)})));
    int count = 0;
    for (std::string text; std::getline(all, text) && count++ < 6;) {
        std::istringstream line(text);
        long long number = 0;
        Ask a;
        a.who = id;
        if (!(line >> number >> a.kind >> a.vehicle >> a.work >> a.level >> a.price) || number <= last->second) continue;
        last->second = number;
        if (!fresh) out.push_back(a);
    }
}

std::vector<Ask> asked() {
    std::vector<Ask> out;
    uint64_t lobby = lobbyId(), self = lobby ? me() : 0;
    int count = lobby ? il::value(il::callStatic(lobbies(), "GetNumLobbyMembers", {&lobby}), 0) : 0;
    for (int i = 0; i < count; i++) {
        uint64_t id = il::value(il::callStatic(lobbies(), "GetLobbyMemberByIndex", {&lobby, &i}), uint64_t(0));
        if (id && id != self) read(lobby, id, out);
    }
    return out;
}

void reply(uint64_t who, const std::string& text) {
    static unsigned number;
    if (uint64_t lobby = who ? lobbyId() : 0) setLobbyData(lobby, replyKey, std::to_string(who) + "|" + std::to_string(++number + (unsigned)std::time(nullptr)) + "|" + text);
}

bool answer(std::string& text) {
    uint64_t lobby = lobbyId();
    std::string now = lobby ? lobbyData(lobby, replyKey) : "";
    if (now.empty() || now == lastReply) return false;
    lastReply = now;
    auto a = now.find('|'), b = now.find('|', a + 1);
    if (a == std::string::npos || b == std::string::npos || b + 2 > now.size() || std::strtoull(now.c_str(), nullptr, 10) != me()) return false;
    text = now.substr(b + 1, 90);
    return true;
}

void clearShare() {
    published.clear(), received.clear(), recent.clear(), handled.clear(), lastReply.clear();
    announced = 0;
}
}
