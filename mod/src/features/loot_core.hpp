#pragma once
#include "robbery_core.hpp"
#include "touch_core.hpp"

namespace robbery::loot {
constexpr int carRest = 3, homeRest = 6, lotRest = 14, carsADay = 4, homesADay = 2, searches = 4;
enum { Glovebox = 1, Trunk = 2 };
enum { ReachNone, ReachMore, ReachNow };

struct Home { const char* name; Spot door; int wealth; };
extern const std::vector<Home> homes;
struct Prop { const char* name; Spot at; float turn = 0; touch::Box box; };
extern const std::vector<Prop> props;
struct LotCar { const char *code, *name; int share; };
extern const std::vector<LotCar> lot;
constexpr int propKeys = 1000, carKeys = 1 << 24;
int carKey(const std::string& name);

struct Offer { std::string text, verb; int key = 0; };
bool carRested(const Ledger& l, int key, int day);
bool homeRested(const Ledger& l, int key, int day);
bool lotRested(const Ledger& l, int day);
int carsLeft(const Ledger& l, int day);
int homesLeft(const Ledger& l, int day);
const Search* running(const Ledger& l, Target kind, int key);
const Search* mine(const Ledger& l, Spot at, uint64_t who);
Offer offer(const Board& b, const World& w, Spot me, bool tools, bool crouched, int picks = -1);

bool knows(const std::string& verb);
float holdOf(const std::string& verb);
bool act(Board& b, Memory& m, const World& w, const Person& p, const std::string& verb, int key, const Deed& d);
void advance(Board& b, Memory& m, const World& w, float dt, const Deed& d);
int pickCar(int roll);

void pack(const Ledger& l, bool saving, std::string& out);
bool unpack(const std::vector<std::string>& parts, size_t from, Ledger& l);
}
