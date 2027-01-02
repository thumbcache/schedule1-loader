#pragma once
#include <string>
#include <vector>

namespace races {
struct Gate { float x, y, z, yaw; bool leg; };
struct Course { const char* name; int laps; float lap; std::vector<Gate> gates; };
const std::vector<Course>& courses();

constexpr int rivals = 3;
constexpr float gateReach = 11;
bool night(int day);
bool open(int day, int clock);
int courseOf(int day);

struct Racer { int passed = 0; float left = 0, time = 0, still = 0; bool home = false, out = false; };
int whole(const Course& c);
const Gate& nextGate(const Course& c, int passed);
bool advance(Racer& r, const Course& c, float x, float z, float speed, float dt);
float done(const Racer& r, const Course& c);
int placeOf(const std::vector<Racer>& all, size_t who, const Course& c);
int target(const Course& c, int passed);

struct Side { float x, z; };
Side grid(const Gate& line, int slot);
bool inBox(const Gate& line, float x, float z);
float paceOf(int rival, float ahead);
int winnings(int stake, int place);
std::string ordinal(int place);

enum class Phase { Off, Meet, Line, Count, Race, Over };
struct Shared {
    Phase phase = Phase::Off;
    int course = 0, count = 0;
    std::vector<Racer> field;
};
std::string pack(const Shared& s);
bool read(const std::string& text, Shared& out);
}
