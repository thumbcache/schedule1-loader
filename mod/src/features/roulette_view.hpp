#pragma once
#include "roulette_core.hpp"
#include <iosfwd>
#include <utility>
#include <vector>

namespace roulette {
struct P3 { float x = 0, y = 0, z = 0; };
inline P3 operator+(P3 a, P3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline P3 operator-(P3 a, P3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline P3 operator*(P3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(P3 a, P3 b);
P3 cross(P3 a, P3 b);
float length(P3 a);
P3 unit(P3 a);
P3 mix(P3 a, P3 b, float part);
float ease(float part);

struct Measures {
    float halfLong = 1.3f, halfDeep = 0.65f, turn = 0;
    float clothHigh = 0.9f, clothLeft = -0.28f, clothBack = 0.325f, cell = 0.094f, row = 0.135f;
    float wheelX = -0.80f, wheelZ = 0, wheelHigh = 0.055f, wheelTurn = 0;
    float track = trackRadius, trackHigh = 0.050f, pocket = pocketRadius, pocketHigh = -0.010f;
    float railHigh = 0.075f, croupierX = -0.71f, croupierZ = 0.82f;
};
extern Measures made;
bool readMeasures(std::istream& in, Measures& out);
P3 ballAt(const Sample& s);
inline constexpr float chipRadius = 0.019f, chipHigh = 0.0036f, chipSway = 0.0014f;
P3 onTable(float u, float v);
bool clothUnits(P3 at, float& u, float& v);
P3 spotPlace(int spot);

struct Desk3 {
    P3 at;
    float yaw = 0, scale = 1;
    P3 out(P3 local) const;
    P3 in(P3 world) const;
    P3 wayOut(P3 way) const;
    P3 wayIn(P3 way) const;
};

struct Eye {
    P3 at;
    float yaw = 0, pitch = 0, field = 40;
};
P3 ahead(const Eye& e);
P3 through(const Eye& e, float aspect, float sx, float sy);
bool seen(const Eye& e, float aspect, P3 point, float& sx, float& sy);
Eye between(const Eye& a, const Eye& b, float part);
Eye looking(P3 from, P3 to, float field);
Eye clothEye(float aspect, float top, float bottom);
Eye wheelEye(float aspect, const Sample& ball, float closer);
int spotUnder(const Eye& local, float aspect, float sx, float sy);

struct Signs { bool wanted = false, camera = true, mine = true, healthy = true; };
enum class Ask { Nothing, Take, Move, GiveBack, LetGo };
struct Hold {
    bool on = false, spent = false;
    Ask step(const Signs& s);
};

inline constexpr float leadIn = 1.9f, letGo = 0;
enum class Stage { Betting, Throwing, Rolling, Shown, Clearing };
struct Moment {
    Stage stage = Stage::Betting;
    float part = 0, wheel = 0, sign = 0, marker = 0;
};
Moment momentAt(bool spinning, float since, float landed);
float roundLength(float landed);

struct ChipPose {
    int kind = 0;
    P3 at;
    float turn = 0, lean = 0, size = 1;
};
inline constexpr int kinds = 14, mostChips = 220, tallest = 14;
inline constexpr int worth[kinds] = {10, 50, 100, 500, 1000, 2500, 5000, 10000, 50000, 100000, 500000, 1000000, 5000000, 10000000};
inline constexpr int colours = 6, mostWon = 50, mostPaid = 8, paidTall = 4;
struct Pile {
    int spot = 0, slot = 0, colour = 0, count = 0;
    P3 from;
};
int sideSlots(int spot);
P3 sidePlace(int spot, int slot);
std::vector<P3> standing(int desk, float scale);
P3 croupierPost(float scale);
std::vector<int> split(int amount, const Limits& l, int most = tallest);

struct Flying {
    int kind = 0, spot = -1, level = 0, lane = 0;
    float clock = 0, wait = 0;
    bool away = false;
    P3 from;
};
class Cloth {
public:
    void sync(const Slip& slip, const Limits& l, const std::vector<Pile>& side = {});
    void step(float dt);
    void settle(const Slip& bets, int number, int paid, const Limits& l, const std::vector<Pile>& side = {});
    void reset();
    void rest();
    bool clearing() const { return over; }
    bool busy() const;
    int landedNow() { return std::exchange(clicks, 0); }
    float top(int spot) const;
    void poses(std::vector<ChipPose>& out) const;
    float clearTime = 0;

private:
    struct Stack { std::vector<int> chips; int wanted = 0, colour = -1, paid = 0, lane = 0; bool wins = false; P3 from; };
    std::vector<std::pair<int, Stack>> stacks;
    std::vector<Flying> air;
    std::vector<Stack> won;
    bool over = false;
    int clicks = 0, marked = -1;
    Stack& at(int spot);
    void takeAway(const P3& way);
    void bring(const P3& way, const Limits& l);
    const Stack* find(int spot) const;
};
P3 sway(int spot, int level, float& turn);
inline constexpr float flightTime = 0.42f, clearLength = 3.1f;

struct Arm { P3 upper, fore; };
Arm reach(P3 shoulder, P3 hand, float upper, float fore, P3 elbowWay);
struct Croupier {
    P3 right, left;
    float lean = 0, twist = 0, head = 0;
    bool holds = false;
};
inline constexpr float armLong = 0.5112f, palmLong = 0.09f, mostLean = 48;
P3 shoulderOf(const Croupier& c, float scale, float hand);
Croupier croupierAt(const Moment& m, float since, float throwAngle, float breath, float scale = 1);
P3 ballBefore(float since, float throwAngle, P3 hand, bool held);
P3 trackPoint(float angle);
inline constexpr float throwFrom = 1.85f, throwSpread = 0.22f;

std::vector<int> lit(int spot);
}
