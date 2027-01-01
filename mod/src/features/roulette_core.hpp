#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace roulette {
inline constexpr int pockets = 37;
inline constexpr int wheel[pockets] = {0, 32, 15, 19, 4, 21, 2, 25, 17, 34, 6, 27, 13, 36, 11, 30, 8, 23, 10, 5, 24, 16, 33, 1, 20, 14, 31, 9, 22, 18, 29, 7, 28, 12, 35, 3, 26};

enum class Kind { Straight, Split, Street, Corner, Line, Column, Dozen, Red, Black, Odd, Even, Low, High };
struct Spot {
    Kind kind = Kind::Straight;
    uint64_t numbers = 0;
    float x = 0, y = 0;
};
const std::vector<Spot>& spots();
int spotAt(float x, float y);
bool red(int number);
int payout(Kind kind);
std::string nameOf(int spot);
inline bool covers(const Spot& s, int number) { return s.numbers >> number & 1; }

inline constexpr int chipKinds = 10, ceiling = 50000000;
struct Limits { int least, most, chips[chipKinds]; };
inline constexpr Limits limits[] = {{10, ceiling, {10, 50, 100, 500, 1000, 5000, 10000, 50000, 100000, 1000000}}, {500, ceiling, {100, 500, 1000, 5000, 10000, 50000, 100000, 500000, 1000000, 10000000}}};

struct Chip { int spot = 0, amount = 0; };
using Slip = std::vector<Chip>;
int sum(const Slip& slip);
int payOf(const Slip& slip, int number);

struct Round {
    bool on = false;
    int number = 0;
    uint64_t seed = 0;
    Slip bets;
};
struct Table {
    int total = 0, owed = 0;
    std::vector<int> history;
    Slip slip, last;
    Round round;
};
struct Answer { bool ok = false; int take = 0; std::string text; };

Answer put(Table& t, const Limits& l, int spot, int amount);
bool takeOff(Table& t, int spot, int amount);
void clear(Table& t);
Answer repeat(Table& t, const Limits& l);
Answer twice(Table& t, const Limits& l);

inline constexpr float callTime = 20, lastCall = 3;
struct Countdown {
    bool on = false;
    float left = 0;
    void changed(int stake, const Limits& l, bool placed);
    bool step(float dt, bool held);
    void stop() { on = false, left = 0; }
};
Answer change(Table& t, const Limits& l, Countdown& c, const std::string& verb, int spot, int amount);
int numberFrom(uint64_t seed);
Answer spin(Table& t, const Limits& l, float cash, uint64_t seed);
int settle(Table& t);
int takeOwed(Table& t);

std::string pack(const Table& t);
bool unpack(const std::string& text, Table& out);

bool openAt(int clock);

struct Sample { float rotor = 0, angle = 0, radius = 0, height = 0; };
struct Path {
    int number = 0;
    float landed = 0, end = 0;
    std::vector<Sample> samples;
    Sample at(float seconds) const;
};
inline constexpr float idleSpeed = 0.45f, sampleStep = 1 / 120.f;
inline constexpr float trackRadius = 0.337f, pocketRadius = 0.196f, ballRadius = 0.0095f;
float bowl(float radius);
Path run(int number, uint64_t seed, float rotor);
int pocketUnder(const Sample& s);
}
