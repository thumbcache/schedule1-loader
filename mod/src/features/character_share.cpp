#include "character.hpp"
#include "il2cpp.hpp"
#include <cstdlib>

namespace character {
static constexpr const char* key = "leet.look";
static Class* lobbies() { return il::cls("Steamworks", "SteamMatchmaking"); }

static uint64_t lobbyId() {
    Object* l = il::singleton(il::cls("ScheduleOne.Networking", "Lobby"));
    return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0;
}

void shareExtras(const Extras& mine) {
    static uint64_t sentTo;
    static std::string sent;
    uint64_t lobby = lobbyId();
    std::string text = mine.plain() ? "" : packExtras(mine);
    if (lobby == sentTo && text == sent) return;
    sentTo = lobby, sent = text;
    if (lobby) il::callStatic(lobbies(), "SetLobbyMemberData", {&lobby, il::str(key), il::str(text)});
}

Extras sharedBy(const std::string& playerId) {
    char* end = nullptr;
    uint64_t lobby = lobbyId(), who = strtoull(playerId.c_str(), &end, 10);
    if (!lobby || !who || !end || *end) return {};
    return unpackExtras(il::text(il::callStatic(lobbies(), "GetLobbyMemberData", {&lobby, &who, il::str(key)})));
}
}
