#pragma once
#include "toll_core.hpp"
#include <vector>

namespace trips {
using substances::Dose;
using substances::Kind;
using substances::Way;

constexpr int kinds = (int)Kind::Count;

struct Screen {
    float roll = 0, sway = 0, blur = 0, warm = 0;
    float sharp = 0, tunnel = 0, pulse = 0, harsh = 0;
    float glow = 0, lift = 0, breathe = 0, pattern = 0;
    float hue = 0, trails = 0, melt = 0, fold = 0;
    float dim = 0, away = 0, twin = 0, black = 0;
    float ache = 0, depth = 0, flood = 0, calm = 0;
    bool any() const;
};
struct Body {
    float yaw = 0, pitch = 0, speed = 1;
    float heart = 0, beat = 1;
    bool muffled = false;
};

struct Hit {
    Kind kind = Kind::Weed;
    float power = 0, age = 0, wait = 0, rise = 1, hold = 0, fall = 1;
};

bool isDrink(Kind kind);
float envelope(const Hit& hit);

class Trip {
public:
    void take(const Dose& dose);
    void step(float dt);
    void clear();
    void clearHits() { hits.clear(); }
    void slept(float minutes);
    float level(Kind kind) const;
    float drunk() const;
    float hangover() const;
    bool sober() const;
    Screen screen(float strength, bool gentle) const;
    Body body(float strength, bool gentle) const;
    float now() const { return clock; }
    toll::Loads loads;

private:
    std::vector<Hit> hits;
    float blackout = 0, blackRest = 0, clock = 0, rush = 0;
};
void warn(Screen& screen, Body& body, const toll::Signs& signs, float strength, bool gentle);
}
