#pragma once
#include <string>

namespace farm {
constexpr int beds = 8, crops = 4, plotPrice = 15000, batch = 10, yield = 8, most = 999;
struct Crop { const char *name, *seed, *makes; int price, hours; };
extern const Crop crop[crops];

struct Bed { int crop = -1; float grown = 0, water = 0, care = 1; bool ripe() const { return crop >= 0 && grown >= 1; } };
struct Bench { int crop = -1; bool fine = false; float left = 0; int ready = 0; };
struct Farm {
    bool owned = false;
    Bed bed[beds];
    int store[crops][2] = {};
    Bench bench;
};
enum class Todo { None, Plant, Water, Wait, Harvest };

void advance(Farm& f, float minutes);
Todo todo(const Bed& b);
bool plant(Farm& f, int bed, int kind);
bool water(Farm& f, int bed);
int harvest(Farm& f, int bed, unsigned luck);
int nextFor(const Farm& f, int after);
bool start(Farm& f, int kind);
int collect(Farm& f, int room);
struct Ask { int number = 0; char verb = 0; int at = -1, crop = -1; };
std::string askText(const Ask& a);
bool askFrom(const std::string& text, Ask& a);
bool obey(Farm& f, const Ask& a, unsigned luck);
std::string left(float minutes);
std::string pack(const Farm& f);
bool unpack(const std::string& text, Farm& f);
}
