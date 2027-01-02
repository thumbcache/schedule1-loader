#pragma once
#include "loot_types.hpp"
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace robbery {
float flat(Spot a, Spot b);
bool within(Spot a, Spot b, float reach);

struct Shop {
    const char *code, *name;
    const char* clerks[2];
    Spot till, extra, door, low, high;
    int least, most;
    enum Extra { None, Goods, Safe, Keys } kind;
    bool closes;
    float turn = 0;
};
extern const std::vector<Shop> shops;
constexpr int robbedRest = 4, brokenRest = 3, memoryDays = 7, heistRest = 7, hotDays = 4, pins = 5, mostBags = 6, mostGoods = 4, fencePart = 60;
extern const Spot pharmacy, cabinet;

enum class Kind { Till, Break, Heist, Count };
enum Stage { Shock, Empty, Inside, Lock, Bagging, Away };

struct Record { int robbed = -999, broken = -999, angry = -999; };
struct Scene {
    int id = 0;
    Kind kind = Kind::Till;
    int shop = -1, stage = Shock;
    float clock = 0, idle = 0, alarm = -1, next = 0;
    int till = 0, extra = 0, taken = 0;
    int pin = 0, misses = 0, bags = 0, bag = 0;
    bool forced = false, called = false, loud = false;
    std::set<uint64_t> crew, caught;
};
struct Hoard { int id = 0, amount = 0, day = 0; };
struct Board {
    int next = 1, heist = -999;
    std::vector<Record> past;
    std::vector<Scene> scenes;
    std::vector<Hoard> hoards;
    Ledger loot;
    Board();
};

struct Person {
    uint64_t who = 0;
    Spot at;
    int aim = -1;
    bool down = false;
    int stars = 0, hold = 0;
};
struct World {
    int day = 0, minute = 720, stars = 0;
    std::vector<Person> people;
    std::vector<bool> clerk, closed, gone;
    bool tills = true, breaks = true, heists = true, cars = true, homes = true;
    std::vector<Place> places;
    std::function<bool(Spot at)> witness;
};
struct Report { Kind kind; Spot at; int stars; float delay; bool seen; std::set<uint64_t> crew; };
struct Deed {
    std::function<bool(int amount, Spot at)> cash;
    std::function<bool(int amount, uint64_t who)> pay;
    std::function<bool(int shop, Spot at)> goods;
    bool give(int amount, Spot at, uint64_t who) const { return pay ? pay(amount, who) : cash(amount, at); }
    std::function<void(int shop, const std::string& line)> speak;
    std::function<void(const Report& report)> call;
    std::function<void(const std::string& text)> note;
    std::function<int(int n)> dice;
    std::function<bool(int car)> keys;
    std::function<void(int car, const std::string& line, bool flees)> driver;
};
struct Memory {
    std::map<uint64_t, int> inside;
    std::map<uint64_t, float> acted;
    std::map<int, float> held;
    std::vector<float> aimed;
    float time = 0;
    void clear() { *this = {}; }
};

int insideOf(Spot at);
bool rested(const Board& board, int shop, int day);
bool night(int minute);
bool heistOpen(const Board& board, const World& world);
const Scene* sceneAt(const Board& board, int shop);
const Scene* heistNow(const Board& board);
int readyIn(const Hoard& hoard, int day);
int hushedShop(const Board& b, Spot me, const std::vector<bool>& closed, int day);
float holdOf(const std::string& verb, bool tools);

void advance(Board& board, Memory& memory, const World& world, float dt, const Deed& deed);
bool act(Board& board, Memory& memory, const World& world, uint64_t who, const std::string& verb, int n, const Deed& deed);

std::string pack(const Board& board, bool saving);
bool unpack(const std::string& text, Board& board);
}
