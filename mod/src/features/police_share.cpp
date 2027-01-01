#include "police.hpp"
#include <algorithm>
#include <ctime>
#include <map>
#include <sstream>

namespace crime {
static constexpr const char *boardKey = "leet.police", *askKey = "leet.police.ask";
static std::string published, received;
static std::vector<std::string> recent;
static std::map<uint64_t, long long> handled;
static uint64_t announced;

static Class* lobbies() { return il::cls("Steamworks", "SteamMatchmaking"); }
static std::string memberData(uint64_t l, uint64_t who, const char* key) { return il::text(il::callStatic(lobbies(), "GetLobbyMemberData", {&l, &who, il::str(key)})); }
static void setMemberData(uint64_t l, const char* key, const std::string& value) { il::callStatic(lobbies(), "SetLobbyMemberData", {&l, il::str(key), il::str(value)}); }
static uint64_t me() { return il::value(il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID"), uint64_t(0)); }

uint64_t lobby() {
    Object* l = il::singleton(il::cls("ScheduleOne.Networking", "Lobby"));
    return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0;
}

void publish(const Shared& shared) {
    static uint64_t last;
    uint64_t l = lobby();
    if (l != last) last = l, published.clear();
    std::string now = l ? pack(shared) : "";
    if (now == published) return;
    bool ok = il::value(il::callStatic(lobbies(), "SetLobbyData", {&l, il::str(boardKey), il::str(now)}), false);
    static bool said;
    if (!said || !ok) logf("police: shared with the lobby %s", ok ? "ok" : "failed"), said = true;
    if (ok) published = now;
}

static void join(uint64_t l) {
    if (!l || announced == l) return;
    announced = l, recent.clear();
    setMemberData(l, askKey, "");
}

bool receive(Shared& shared) {
    uint64_t l = lobby();
    join(l);
    std::string text = l ? il::text(il::callStatic(lobbies(), "GetLobbyData", {&l, il::str(boardKey)})) : "";
    if (text.empty() || text == received) return false;
    received = text, shared = read(text);
    return true;
}

void request(const Request& r) {
    static long long number;
    uint64_t l = lobby();
    if (!l) return;
    join(l);
    number = std::max(number + 1, (long long)std::time(nullptr) * 100);
    recent.push_back(std::to_string(number) + "|" + pack(r));
    if (recent.size() > 8) recent.erase(recent.begin());
    std::string all;
    for (auto& line : recent) all += line + "\n";
    setMemberData(l, askKey, all);
}

static void hear(uint64_t l, uint64_t id, std::vector<std::pair<std::string, Request>>& out) {
    auto [last, fresh] = handled.try_emplace(id, 0);
    std::istringstream all(memberData(l, id, askKey));
    int count = 0;
    for (std::string line; std::getline(all, line) && count++ < 8;) {
        auto bar = line.find('|');
        long long number = std::atoll(line.c_str());
        if (bar == std::string::npos || number <= last->second) continue;
        last->second = number;
        Request r = ask(line.substr(bar + 1, 120));
        if (!fresh && r.what != Request::None) out.push_back({std::to_string(id), r});
    }
}

std::vector<std::pair<std::string, Request>> requests() {
    std::vector<std::pair<std::string, Request>> out;
    uint64_t l = lobby(), self = l ? me() : 0;
    int count = l ? il::value(il::callStatic(lobbies(), "GetNumLobbyMembers", {&l}), 0) : 0;
    for (int i = 0; i < count; i++) {
        uint64_t id = il::value(il::callStatic(lobbies(), "GetLobbyMemberByIndex", {&l, &i}), uint64_t(0));
        if (id && id != self) hear(l, id, out);
    }
    return out;
}

void clearShare() {
    published = "?", received.clear(), recent.clear(), handled.clear();
    announced = 0;
}
}
