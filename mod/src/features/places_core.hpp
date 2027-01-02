#pragma once
#include <cmath>
#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>

namespace places {
struct Spot { float x = 0, y = 0, z = 0; };
struct Turn { float x = 0, y = 0, z = 0, w = 1; };
struct Level { std::string mesh; float share = 0; std::vector<std::string> materials; };
struct Solid { Spot at, size; Turn turn; };
struct Target { Spot at; int metres = 0; };
struct Lamp { Spot at, way; float range = 0, angle = 0, strength = 0, r = 1, g = 1, b = 1; };
struct Area { Spot at, size; };

struct Stand { Spot at; float yaw = 0; };

struct Place {
    std::string id, name;
    Spot at;
    float yaw = 0;
    std::vector<Level> levels;
    std::vector<Solid> solids;
    std::vector<Target> targets;
    std::vector<Lamp> lamps;
    Area button, block;
    Spot sign, safe;
    float stall[5] = {}, lane[4] = {};
    std::vector<Spot> clear, fell;
    std::vector<Stand> bays;
};

bool parse(std::istream& in, Place& out);
Spot toWorld(const Place& p, Spot local);
float groundLimit(const Place& p, const Spot& world, float edge);
float groundCut(const Place& p, const Spot& world);
Spot toLocal(const Place& p, Spot world);
struct Gap { Spot at; float yaw = 0, wide = 0, high = 0; };
std::vector<Solid> carve(const Solid& wall, const std::vector<Gap>& gaps);
Spot wayToLocal(const Place& p, Spot way);
Turn turnOf(const Place& p);
bool within(const std::vector<Spot>& outline, float u, float v);
bool inStall(const Place& p, Spot local);
bool stuck(const Place& p, Spot feet, Spot& better);

inline constexpr size_t lampsLit = 8, lampsMost = 16;
void glowing(const std::vector<Lamp>& lamps, Spot feet, float dt, std::vector<float>& levels);

inline constexpr float plateHigh = 0.95f, plateWide = 0.15f;
float plateMiss(const Target& t, Spot from, Spot way, float& distant);
int struck(const Place& p, const std::vector<bool>& up, Spot from, Spot way, float slack, float& distant);

struct Shot { bool gunshot = false, mine = false, paid = false, steered = false; Spot from, way; };
bool hushed(const Place& p, const std::vector<bool>& up, const Shot& s);

inline constexpr int fee = 20;
inline constexpr float roundTime = 45, showTime = 3.4f, readyTime = 3;

struct Round {
    bool on = false;
    float ready = 0, left = 0, next = 0;
    int score = 0, hits = 0, shown = 0, best = 0, last = -1;
    uint32_t seed = 1;
    std::vector<float> up;
};
int roll(uint32_t& seed, int n);
void begin(Round& r, int targets, uint32_t seed);
bool step(Round& r, float dt);
int hit(Round& r, int target, int metres);
}
