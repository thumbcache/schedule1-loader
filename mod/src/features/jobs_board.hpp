#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace jobs {
enum class Kind { Delivery, Repo, Race, Hunt };
inline constexpr int kinds = 4;
enum class Why { Done, Late, Lost, Wrecked, GaveUp, Cancelled };
enum DeliveryStage { Collect, Deliver };
enum RepoStage { FindCar, BringCar, LeaveCar };
enum RaceStage { ToLine, Countdown, Running };
enum HuntStage { FindThem, CatchThem };

struct Point { float x = 0, y = 0, z = 0; };
struct Place { const char* name; Point at; float yaw = 0; };
struct Track { const char* name; std::vector<Point> marks; float length; };
struct Car { const char *code, *name; int pay, rank; };
struct Contact { const char *name, *role; };
struct Runaway { const char *name, *deed; bool man; };

extern const std::vector<Place> &places, &spots, &yards;
extern const std::vector<Track>& tracks;
extern const std::vector<Car>& cars;
extern const std::vector<Runaway>& runaways;
extern const Contact contacts[kinds];
extern const char* const kindNames[kinds];

struct Offer {
    int id = 0;
    Kind kind = Kind::Delivery;
    int from = 0, to = 0, car = 0;
    int pay = 0, bonus = 0, xp = 0, limit = 0, quick = 0;
    float age = 0;
};
struct Job : Offer {
    int stage = 0, step = 0, damage = 0, vehicle = -1;
    float left = 0, spent = 0;
    bool full = false;
    uint64_t runner = 0;
    Point trail;
    float grip = 0;
};
struct Result {
    int id = 0;
    Kind kind = Kind::Delivery;
    Why why = Why::Done;
    int pay = 0, xp = 0, time = 0;
};
struct Board {
    int next = 1;
    std::vector<Offer> offers;
    Job job;
    Result last;
    float wait = 45, rest[kinds] = {};
    int done[kinds] = {}, missed[kinds] = {};
    std::vector<int> best;
    bool active() const { return job.id > 0; }
};
struct Runner { uint64_t who = 0; Point at; bool inCar = false; };
struct Target { bool known = false, alive = false, occupied = false, loaded = false; Point at; };
struct Quarry { bool known = false, gone = false, down = false, dead = false; Point at; };
struct World {
    std::vector<Runner> runners;
    Target car;
    int rank = 0, shares = 1;
    bool ownsCar = false, people = false;
    Quarry quarry;
};
using Dice = std::function<int(int)>;

float flat(Point a, Point b);
bool within(Point a, Point b, float radius);
void advance(Board& b, const World& w, float dt, const Dice& dice);
bool take(Board& b, int id, uint64_t who);
void skip(Board& b, int id);
void finish(Board& b, Why why, int shares = 1);
void hurt(Board& b, int amount);
int payNow(const Job& j);
bool fresh(const Result& r, int& settled);

Point goal(const Job& j);
std::string clock(float seconds);
std::string offerText(const Offer& o);
std::string about(const Offer& o);
std::string resultText(const Result& r);
std::string entryText(const Job& j, int stage);
int stagesOf(Kind kind);

std::string pack(const Board& b, bool still = false);
bool unpack(const std::string& text, Board& out);
std::string record(const Board& b);
void readRecord(const std::string& text, Board& b);
}
