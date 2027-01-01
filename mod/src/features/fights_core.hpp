#pragma once
#include <functional>
#include <string>
#include <vector>

namespace fights {
struct Fighter {
    const char *name, *about, *line;
    bool man;
    float health, punch;
    int strength, fee, prize;
    unsigned seed;
};
extern const std::vector<Fighter>& ladder;

inline constexpr int boutsPerNight = 3, mostBet = 50000000, leastBet = 20;
inline constexpr float fitEnough = 60, downAt = 20, wakesWith = 40, longest = 180, hurryTime = 25, ringWide = 4.4f;

enum class Kind { None, Mine, Theirs };
enum class Stage { Idle, Corners, Count, Fighting, After };
enum class End { None, Won, Lost, Left, Foul, Draw, Void };

struct Card { int a = 0, b = 1; float first = 0.5f; };
struct Bout {
    int id = 0;
    Kind kind = Kind::None;
    int a = 0, b = 0, stake = 0, bet = 0, owed = 0;
    bool firstWins = false;
};
struct Board {
    int next = 1, night = -1, beaten = 0, fought = 0, betted = 0, won = 0, lost = 0, made = 0;
    Card card;
    Bout bout;
    int refund = 0;
    bool champion() const;
};
struct Answer { bool ok = false; std::string text; int take = 0; };
struct Settled { int pay = 0; std::string title, line; };
using Dice = std::function<float()>;

bool openAt(int clock);
int nightOf(int day, int clock);
bool newNight(Board& b, int night, const Dice& dice);
int nextUp(const Board& b);
bool allowed(const Board& b, int fighter);
int prizeOf(const Board& b, int fighter);
float ownOdds(const Board& b, int fighter);
int paysOn(int bet, float odds);
float oddsOf(const Card& c, bool first);
Answer enter(Board& b, int fighter, int bet, float cash, float health);
Answer wager(Board& b, bool first, int bet, float cash, const Dice& dice);
Settled settle(Board& b, End how, const Dice& dice);
int takeBack(Board& b);

struct Eye {
    float health = 100, away = 0;
    bool ready = false, mineDown = false, aDown = false, bDown = false, killed = false, armed = false, broken = false, hold = false;
};
struct Ring {
    Stage stage = Stage::Idle;
    Kind kind = Kind::None;
    float clock = 0, outside = 0;
    int count = 0;
};
void begin(Ring& r, Kind kind);
End step(Ring& r, const Eye& e, float dt);

std::string pack(const Board& b);
bool unpack(const std::string& text, Board& out);
}
