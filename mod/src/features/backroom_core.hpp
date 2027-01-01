#pragma once
#include <string>
#include <vector>

namespace backroom {
inline constexpr int handsPerNight = 10, nightStop = 15000, wonEnough = 2000, rankEnough = 4;
inline constexpr int bets[] = {500, 1000, 2500, 5000};

enum class Phase { None, Playing, Done };
enum class Result { None, Natural, Win, Push, Lose, Bust };

struct Hand {
    unsigned seed = 0;
    int drawn = 0, bet = 0, staked = 0;
    Phase phase = Phase::None;
    std::vector<int> mine, house;
};
struct Table {
    int night = -1, hands = 0, profit = 0, total = 0, won = 0, owed = 0;
    Hand hand;
};
struct Answer { bool ok = false; int take = 0; std::string text; };

bool openAt(int clock);
int nightOf(int day, int clock);
void newNight(Table& t, int night);
bool invited(const Table& t, int rank);
void wonOutside(Table& t, float profit);

int worth(const std::vector<int>& cards, bool* soft = nullptr);
Result resultOf(const Hand& h);
int payOf(const Hand& h);
const char* wordFor(Result r);

Answer deal(Table& t, int bet, float cash, unsigned seed);
bool hit(Table& t);
bool stand(Table& t);
bool canDouble(const Table& t);
Answer twice(Table& t, float cash);
int settle(Table& t);
int takeOwed(Table& t);

std::string pack(const Table& t);
bool unpack(const std::string& text, Table& out);
}
