#pragma once
#include "raid_core.hpp"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace defence {
enum class Gear { Alarm, Door, Guard, Camera, Training, Count };
enum class Often { Off, Rare, Normal, Count };
enum class Stage { Quiet, Warned, Fight };
enum class End { None, Held, Robbed, Spared };
constexpr int gears = (int)Gear::Count, guardsMost = 3, gradeMost = 3, lotsMost = 3, dayMinutes = 1440;
constexpr float shareMost = 0.15f, worthMost = 3000, warnTime = 180;

struct Offer { const char *name, *about; float price; };
extern const Offer offers[gears];

struct Site {
    std::string code;
    bool alarm = false, door = false, camera = false, safehouse = false;
    int guards = 0, down = 0, grade = 1;
    int standing() const { return guards > down ? guards - down : 0; }
};
struct Raid {
    int id = 0;
    std::string site;
    Stage stage = Stage::Quiet;
    int strength = 1, people = 2, luck = 0;
    float left = 0, inside = 0, away = 0;
    bool live = false;
    heist::Phase phase = heist::Phase::None;
    int standing = 0, bags = 0, planned = 0;
    float x = 0, y = 0, z = 0, clock = 0;
    std::string lost;
    bool active() const { return stage != Stage::Quiet; }
};
struct Result {
    int id = 0;
    std::string site;
    End end = End::None;
    bool live = false;
    int lots = 0;
    std::string lost;
    int extra = 0;
};
struct Goods {
    std::string site, id, packaging, name;
    int quality = 0, count = 0, holder = -1;
};
struct Charge {
    int number = 0, day = 0;
    std::string what, site;
    float price = 0, before = 0;
};
struct State {
    unsigned seed = 1;
    int next = 1, bill = 1, due = -1, rest = 0, paidDay = -1;
    std::vector<Site> sites;
    Raid raid;
    Result last;
    Charge charge;
    int held = 0, alone = 0, streak = 0, hardest = 0, robbed = 0;
    std::string crew;
    int colour = 0;
    std::vector<std::string> walls, shelves;
    std::vector<Goods> bags, owed;
};

struct Now {
    bool calm = false, able = false, present = false, failed = false;
    heist::Phase phase = heist::Phase::None;
    heist::How how = heist::How::Open;
    int standing = 0, planned = 0;
    float door = 0;
};
struct Answer { bool ok = false; std::string text; };
struct Stack { int index = 0, count = 0; float worth = 0; };
struct Loss { int index = 0, count = 0; };

Site* siteOf(State& s, const std::string& code);
const Site* siteOf(const State& s, const std::string& code);
Site& place(State& s, const std::string& code);

int strengthFor(int owned, float stock);
bool schedule(State& s, Often often, int minute, bool worth);
bool dueNow(const State& s, Often often, int minute);
Answer start(State& s, Often often, const std::string& code, int strength, int minute, int people = 0);
bool step(State& s, const Now& now, float dt);
float breakIn(const Site& site);
int power(const Site& site);
int lotsAlone(const Raid& raid, const Site& site);
const char* odds(const Site& site);
void cancel(State& s);
void carry(State& s, const Goods& goods);
bool dropped(State& s, int holder);
bool lostTo(State& s, int holder);
bool gaveBack(State& s, size_t index, int count);
std::vector<Loss> losses(const std::vector<Stack>& stock, int lots, unsigned seed);

Answer buy(State& s, const std::string& what, const std::string& code, float balance, int day);
float priceOf(const Site& site, Gear gear);
int wageOf(int grade);
float healthOf(int grade);
std::string aboutGuards(int grade);
std::string aboutTraining(int grade);
std::string billOf(const Charge& c);
bool paid(State& s);
void unpaid(State& s);
bool resolve(State& s, float balance, int day);
bool newDay(State& s, float balance, int day);
void guardDown(State& s, const std::string& code);
bool dismiss(State& s, const std::string& code);

struct Trophy { const char *name, *how; bool won; };
std::vector<Trophy> trophies(const State& s);
bool mark(State& s, const std::string& shelf, bool wall);
bool isWall(const State& s, const std::string& shelf);
bool isTrophyShelf(const State& s, const std::string& shelf);

constexpr int colours = 8;
extern const unsigned palette[colours];
std::string cleanName(const std::string& name);

std::string pack(const State& s, bool sharing = false);
bool unpack(const std::string& text, State& out);
}
