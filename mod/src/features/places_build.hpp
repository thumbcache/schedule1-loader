#pragma once
#include <utility>
#include "game.hpp"
#include "il2cpp.hpp"
#include "places_core.hpp"
#include "garden_core.hpp"

namespace places {
struct Lawn { il::Held data, was; int x = 0, z = 0, wide = 0, deep = 0; };

struct Built {
    il::Held root, prompt, label;
    std::vector<std::pair<int, float>> felled;
    bool inForest = false;
    std::vector<il::Held> plates, lamps, rustles, walls, pieces;
    size_t gaps = 0;
    std::vector<int> dark, lifted;
    Lawn lawn, ground;
    int step = 0;
    float glow = -1;
    std::vector<float> levels, powers;
    bool failed = false, done = false;
};

Object* transformOf(Object* o);
Vec3 vec(Object* t, const char* getter);
inline Spot spot(Vec3 v) { return {v.x, v.y, v.z}; }
inline Vec3 vec(Spot s) { return {s.x, s.y, s.z}; }
void buildStep(const Place& p, Built& b);
void remove(Built& b);
void sink(const Place& p, Built& b);
void pierce(const Place& p, Built& b, const std::vector<Gap>& gaps);
void snuff(Built& b, int lamp, bool out);
void lift(Built& b, int solid, bool gone);
bool tend(const garden::Plan& p, Built& b);
void untend(Built& b);
void lamps(const Place& p, Built& b, float strength, bool bulbs = true);
void lampsNear(const Place& p, Built& b, float strength, Spot feet, float dt);
void tilt(Built& b, int plate, float degrees);
float nightAt(int clock);
Object* chalk();
Object* paint(const std::string& name);
}
