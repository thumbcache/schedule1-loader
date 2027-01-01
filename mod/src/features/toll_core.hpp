#pragma once
#include "toll.hpp"
#include "use_math.hpp"
#include <vector>

namespace toll {
using substances::Dose;
using substances::Kind;
using substances::Way;
using use::V;

enum class Group { Alcohol, Downers, Uppers, Psychedelics, Cannabis, Count };
constexpr int groups = (int)Group::Count;
enum Speed { Quick, Drunk, Late, SpeedCount };

constexpr float mostUnits = 24, blackoutAt = 8.8f;
constexpr float shieldTime = 60;

Group groupOf(Kind kind);
float unitsOf(const Dose& dose);

struct Loads {
    float in[groups] = {}, waiting[groups][SpeedCount] = {};
    float worst = 0, ache = 0, shield = 0;

    float of(Group g) const { return in[(int)g]; }
    float coming(Group g) const;
    void add(const Dose& dose);
    void step(float minutes);
    void pass(float minutes);
    void sleepOff(float hours);
    void water();
    void vomit(float keep = 0.6f);
    void treat();
    bool any() const;
    float drunk() const;
    float hangover() const;
};
Stage stageOf(float units);

struct Rules {
    enum Mode { Off, PassOut, Full };
    int mode = Full;
    float strength = 1;
};
struct Risk {
    float alcohol = 0, downers = 0, uppers = 0;
    float deadly = 0, mind = 0;
};
Risk riskOf(const Loads& loads, const Rules& rules);
Risk riskAfter(Loads loads, const Dose& dose, const Rules& rules);
bool couldKill(const Loads& loads, const Dose& dose, const Rules& rules);
float lethal(float deadly);

enum class Phase { Calm, Signs, Last, Down, Panic };
enum class Event { None, Warned, LastCall, Fell, Eased, Woke, Died, PassedOut, Panicked, PanicOver };
struct Around { bool friends = false, people = false, busy = false; float roll = 0.5f; };
enum class Answer { None, Works, Stretches, NoNeed, Already, TooLate, Away };

class Crisis {
public:
    static constexpr float signsLeast = 10, longest = 38, shortest = 24, alone = 7, reachable = 40, extra = 22, panicTime = 90, restTime = 150, mostPause = 16;
    Event step(const Loads& loads, const Rules& rules, const Around& around, float dt);
    Answer inject(Loads& loads, const Rules& rules, bool self);
    void resume();
    void clear() { *this = {}; }
    Phase phase = Phase::Calm;
    float time = 0, left = 0, fate = 1, rest = 0, paused = 0;
    bool stretched = false;
    long long number = 0;

private:
    void to(Phase next) { phase = next, time = paused = 0; }
    Event last(const Risk& risk, const Rules& rules, const Around& around, float dt);
};

struct Signs {
    float tunnel = 0, dim = 0, blur = 0, twin = 0, pulse = 0, black = 0, roll = 0, trails = 0;
    float heart = 0, beat = 1, breath = 0;
};
Signs signsOf(const Crisis& crisis, const Risk& risk);

std::string pack(const Loads& loads, const Crisis& crisis);
bool unpack(const std::string& text, Loads& loads, Crisis& crisis);

struct Gait {
    V wish;
    float speed = 0, dt = 0;
    bool sprint = false, crouch = false, allowed = false;
};
constexpr float mostWeave = 0.42f;
float weaveOf(const Loads& loads, float time);
class Walk {
public:
    V step(const Loads& loads, const Gait& gait, float amount);
    void begin(float seed) { *this = {}, clock = seed; }

private:
    float clock = 0, gate = 0;
    V lag;
    bool walking = false;
};

enum class Fit { None, Hiccup, Stumble, Fall, Sick };
class Fits {
public:
    Fit step(Stage stage, bool moving, bool sprint, float dt, float roll);

private:
    float hiccup = 25, stumble = 7, sick = 50;
};

int wakeTime(int now, float hours);
float cashLost(float cash, float roll);
float steerTo(float angle, float aim, float rate, float dt);
}
