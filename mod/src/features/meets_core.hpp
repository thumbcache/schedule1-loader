#pragma once
#include <array>
#include <string>
#include <vector>

namespace meets {
struct Slot { float x, y, z, yaw; };
struct Site { const char *name, *title; std::vector<Slot> slots; };
const std::vector<Site>& sites();

bool night(int day);
bool open(int day, int clock);
int siteOf(int day);
const char* carAt(int slot, int day);
int paintAt(int slot, int day, int paints);

struct Entry { float worth = 0, damage = 0; int tuned = 0; bool painted = false, rims = false; };
float scoreOf(const Entry& e);
constexpr int rivals = 5, fee = 250;
std::array<float, rivals> field(int day);
int placeOf(float score, int day);
int prizeOf(int place);
std::string verdict(int place, const Entry& e);

struct Show { float foot = 0, wait = 3; int car = -1, blips = 0; unsigned luck = 1; };
bool step(Show& s, int cars, float dt);
struct Spot { float x, z, yaw; int slot; };
std::vector<Spot> crowd(const Site& site, int day);
}
