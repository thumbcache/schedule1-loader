#include "backroom.hpp"
#include "places_build.hpp"
#include <filesystem>
#include <fstream>

namespace backroom {
static places::Place& place = *new places::Place;
static places::Built& built = *new places::Built;
static bool read, good;
static il::Held& block = *new il::Held;

static void hollow(bool on) {
    bool solid = !on;
    if (on && !il::alive(block.object)) {
        Object* wall = il::callStatic(il::cls("UnityEngine", "GameObject"), "Find", {il::str("Map/Hyland Point/Region_Downtown/Casino/casino/LowerWalls")});
        block.set(il::alive(wall) ? il::call(wall, "GetComponent", {il::typeOf(il::cls("UnityEngine", "BoxCollider"))}, "Type") : nullptr);
        logf("backroom: the wall block is %s", il::alive(block.object) ? "opened" : "missing");
    }
    if (il::alive(block.object)) il::call(block.object, "set_enabled", {&solid});
    if (!on) block.set(nullptr);
}

static bool load() {
    if (read) return good;
    read = true;
    std::ifstream in(std::filesystem::path(gameDir()) / L"leet-assets" / L"backroom" / L"backroom.txt");
    good = in && places::parse(in, place);
    logf("backroom: %s", good ? "the room is ready to be built" : "backroom.txt is missing or damaged, the room stays closed");
    return good;
}

bool setTick(bool wanted) {
    if (!wanted) {
        clearSet();
        return false;
    }
    if (!load() || built.failed) return false;
    if (built.done) return places::lamps(place, built, 1), true;
    places::buildStep(place, built);
    if (built.done) hollow(true);
    if (built.done || built.failed) logf("backroom: the room %s", built.done ? "is up" : "could not be built");
    return built.done;
}
bool roomUp() { return built.done; }
void clearSet() {
    if (built.step) hollow(false), places::remove(built);
}

using CardsEnd = void (*)(Object*, int, float, Method*);
using RedBlackEnd = void (*)(Object*, bool, float, Method*);
static CardsEnd originalCards;
static RedBlackEnd originalRedBlack;

static float betOf(Object* game) { return il::value(il::call(game, "get_LocalPlayerBet"), 0.f); }
static void onCards(Object* self, int payout, float delay, Method* m) {
    float bet = betOf(self), profit = payout == 1 ? bet * 1.5f : payout == 2 ? bet : 0;
    originalCards(self, payout, delay, m);
    tableWon(profit);
}
static void onRedBlack(Object* self, bool payout, float delay, Method* m) {
    float profit = payout ? betOf(self) * (il::value(il::call(self, "get_LocalPlayerBetMultiplier"), 1.f) - 1) : 0;
    originalRedBlack(self, payout, delay, m);
    tableWon(profit);
}

void hookTables() {
    Method* cards = il::method(il::cls("ScheduleOne.Casino", "BlackjackGameController"), "RemoveLocalPlayerFromGame", 2);
    Method* red = il::method(il::cls("ScheduleOne.Casino", "RTBGameController"), "RemoveLocalPlayerFromGame", 2);
    bool a = cards && il::detour(il::code(cards), (void*)onCards, (void**)&originalCards);
    bool b = red && il::detour(il::code(red), (void*)onRedBlack, (void**)&originalRedBlack);
    logf("backroom: watching the casino tables %s %s", a ? "ok" : "failed", b ? "ok" : "failed");
}
}
