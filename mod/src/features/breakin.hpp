#pragma once
#include "breakin_core.hpp"
#include "glass_break.hpp"
#include "robbery.hpp"

namespace breakin {
enum class Chance { None, More, Now };
struct Look { Chance chance = Chance::None; V lock; };
Look lookAt(const Front* front, const Frame& f);
bool glassGone(const Front* front);

struct Hold {
    std::string verb;
    int n = 0;
    float share = 0, seconds = 1;
    robbery::Spot place, hand, out;
    bool exact = false;
    Object* door = nullptr;
    Object* car = nullptr;
    panes::Body* body = nullptr;
    int site = -1;
    Job job;
    bool calm = false, firm = false, bar = false, mine = false;
    Job live;
};
struct Work { Job job; float share = 0, time = 0; bool self = false; };
std::vector<Work> works();
void hold(const Hold& now);
void tick(const Frame& f);
bool ready();
bool refused();
void clear();
}
