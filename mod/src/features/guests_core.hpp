#pragma once
#include "roulette_core.hpp"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace guests {
enum class Amount { Few, Normal, Many };
enum class Post { Wheel, Slots, Cards, Bar, Wall, High };
struct Place {
    Post post;
    float x, z, yaw;
    const char* name;
    bool lean = false;
};
inline constexpr int placeCount = 24, wheelPlaces = 5, highFirst = 21, highWheel = 2;
extern const Place places[placeCount];
inline constexpr float floorHigh = 0.9f, bodyWide = 0.28f, guardX = 21.95f, guardZ = 91.56f, guardYaw = 25;
bool within(float x, float z);
bool yields(int place);
bool inLane(float x, float z);

enum class Mood { Angry, Annoyed, Calm, Pleased, Thrilled };
enum class Stuff { None, Mellow, Wired, Dreamy };
enum class Stage { Walking, Busy, Dozing, Rowing, Fighting, Leaving, Gone, Down };
enum class Act { None, Bet, Pull, Tap, Cheer, ThrowHands, Slam, ShakeHead, Sip, Smoke, Giggle, Point, Shove, Stagger, Count };
float lengthOf(Act act);

struct Guest {
    int id = 0;
    unsigned seed = 0;
    bool rich = false, glass = false, joint = false, wantsOut = false, thrown = false, scared = false, tipped = false, treated = false, told = false;
    float thirst = 0, temper = 0, habit = 0;
    Stuff stuff = Stuff::None;
    int purse = 0, brought = 0, staked = 0, paidOut = 0, spent = 0, given = 0, best = 0;
    float mood = 0, aim = 0, drunk = 0, belly = 0, high = 0, rising = 0;
    Stage stage = Stage::Walking;
    int place = -1, tries = 0;
    float since = 0, stay = 0, left = 0, trip = 0;
    float x = 0, z = 0;
    int sips = 0, drinks = 0, puffs = 0, round = 0;
    roulette::Slip plan, slip;
    float next = 0, sip = 0, quiet = 0, outburst = 0, crowded = 0, ask = 0;
    Act act = Act::None;
    float actTime = 0;
    int lookAt = 0;
    float looking = 0;
};
Mood moodOf(const Guest& g);
bool there(const Guest& g);

struct Say { int guest = 0; std::string text; float seconds = 3.2f; };
inline constexpr int guardId = -1, playerId = -2;

enum class Turn { Words, Shoved, Fight, Over };
struct Row {
    int a = 0, b = 0;
    Turn turn = Turn::Over;
    float time = 0, words = 0;
    int said = 0, until = 0;
};
struct Guard {
    int target = 0;
    bool here = false, close = false;
    float time = 0;
};

enum class Phase { Closed, Open, Spinning, Settled };
struct Wheel {
    bool live = false;
    Phase phase = Phase::Closed;
    int round = 0, number = -1;
    float left = 0;
};

struct Counts { int arrived = 0, rows = 0, shoves = 0, fights = 0, stormed = 0, sent = 0, bets = 0, refused = 0, lines = 0; };
struct Evening {
    bool on = false, lane = false;
    int day = -1, lastId = 0;
    uint64_t luck = 1;
    std::vector<Guest> guests;
    Row row;
    Guard guard;
    Wheel own;
    float clock = 0, arrival = 0, hush = 0;
    Say line;
    float lineLeft = 0;
    int streak = 0, tips = 0, sold = 0;
    Counts counts;
};

struct Now {
    int clock = 1200;
    bool open = false, bodies = false, heard = false, highUp = false, highSeen = false, canFight = false;
    Amount amount = Amount::Normal;
    float x = 0, z = 0;
    int facing = 0, talking = 0;
    Wheel wheel[2];
    std::function<bool(int desk, int guest, int place, int spot, int amount)> bet;
    std::function<void(int desk, int guest)> away;
};

int wantedAt(int clock, Amount amount);
int eveningOf(int day, int clock);
void begin(Evening& e, int day, uint64_t seed, const Now& now);
void step(Evening& e, const Now& now, float dt);
void arrived(Evening& e, int id);
void lost(Evening& e, int id, bool down);
void violence(Evening& e);
void makeWay(Evening& e, int id);
void finish(Evening& e, const Now& now);
Guest* find(Evening& e, int id);

void playerWon(Evening& e, bool won, float x, float z);

inline constexpr int drinkPrice = 15, tipSize = 20, mostTips = 100, mostSold = 3;
bool thirsty(const Guest& g);
bool buys(const Evening& e, const Guest& g);
bool generous(const Evening& e, const Guest& g);
std::string treat(Evening& e, int id);
std::string tipped(Evening& e, int id);
std::string sold(Evening& e, int id, int price);
int thank(Evening& e, int id);
std::string greeting(Evening& e, const Guest& g);

enum class Line {
    Hello, HelloHappy, HelloCross, HelloDrunk, HelloMellow, HelloWired, HelloDreamy, HelloRich, Won, WonBig, Lost, Angry, Storm, Drunk, Mellow, Wired, Dreamy,
    RowFirst, RowBack, Shoved, Guard, GuardFight, GuardDoze, Luck, Order, Thanks, ThanksTip, Bought, Give, Closing, Count
};
const std::vector<const char*>& linesOf(Line line);
std::string slurred(const std::string& text, float drunk, uint64_t& luck);
}
