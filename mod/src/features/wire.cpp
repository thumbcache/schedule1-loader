#include "wire.hpp"
#include "il2cpp.hpp"
#include "police.hpp"
#include <algorithm>
#include <ctime>
#include <sstream>

static Class* lobbies() { return il::cls("Steamworks", "SteamMatchmaking"); }
static void setMine(uint64_t l, const std::string& key, const std::string& value) { il::callStatic(lobbies(), "SetLobbyMemberData", {&l, il::str(key), il::str(value)}); }

Wire::Wire(const char* name) : board(std::string("leet.") + name), mail(board + ".ask") {}

void Wire::publish(const std::string& text) {
    uint64_t l = crime::lobby();
    if (l != std::exchange(lobby, l)) published = "?";
    if (!l || text == published) return;
    if (il::value(il::callStatic(lobbies(), "SetLobbyData", {&l, il::str(board), il::str(text)}), false)) published = text;
}

void Wire::join(uint64_t l) {
    if (!l || announced == l) return;
    announced = l, recent.clear();
    setMine(l, mail, "");
}

bool Wire::receive(std::string& text) {
    uint64_t l = crime::lobby();
    join(l);
    std::string now = l ? il::text(il::callStatic(lobbies(), "GetLobbyData", {&l, il::str(board)})) : "";
    if (now == received || now.size() > 4000) return false;
    return text = received = now, true;
}

void Wire::ask(const std::string& line) {
    uint64_t l = crime::lobby();
    if (!l || line.size() > 120) return;
    join(l);
    number = std::max(number + 1, (long long)std::time(nullptr) * 100);
    recent.push_back(std::to_string(number) + "|" + line);
    if (recent.size() > 8) recent.erase(recent.begin());
    std::string all;
    for (auto& one : recent) all += one + "\n";
    setMine(l, mail, all);
}

std::vector<std::pair<uint64_t, std::string>> Wire::asked() {
    std::vector<std::pair<uint64_t, std::string>> out;
    uint64_t l = crime::lobby(), self = l ? il::value(il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID"), uint64_t(0)) : 0;
    int count = l ? il::value(il::callStatic(lobbies(), "GetNumLobbyMembers", {&l}), 0) : 0;
    for (int i = 0; i < count; i++) {
        uint64_t id = il::value(il::callStatic(lobbies(), "GetLobbyMemberByIndex", {&l, &i}), uint64_t(0));
        if (!id || id == self) continue;
        auto [last, fresh] = handled.try_emplace(id, 0);
        std::istringstream all(il::text(il::callStatic(lobbies(), "GetLobbyMemberData", {&l, &id, il::str(mail)})));
        int lines = 0;
        for (std::string line; std::getline(all, line) && lines++ < 8;) {
            auto bar = line.find('|');
            long long n = std::atoll(line.c_str());
            if (bar == std::string::npos || n <= last->second) continue;
            last->second = n;
            if (!fresh) out.push_back({id, line.substr(bar + 1, 120)});
        }
    }
    return out;
}

void Wire::clear() { published = "?", received.clear(), recent.clear(), handled.clear(), announced = 0; }
