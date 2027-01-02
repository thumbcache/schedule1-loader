#pragma once
#include "il2cpp.hpp"
#include "game.hpp"
#include <cstdint>
#include <string>

namespace crime {
enum class Kind { Robbery, Burglary, Heist, GangFight, Raid, Count };

struct Report {
    Kind kind = Kind::Robbery;
    Vec3 at{};
    int stars = 1;
    float delay = 0;
    bool seen = false;
    uint64_t who = 0;
};

void report(const Report& what);
void reportAll(Report what, float reach);
int stars();
int bounty();
void addBounty(int amount, const std::string& why);
}

namespace gangs {
struct Attack {
    Vec3 from{}, to{};
    int people = 3;
    int strength = 1;
};
uint64_t attack(const Attack& what);
int alive(uint64_t attack);
void callOff(uint64_t attack);
bool member(uint64_t attack, Object* npc);
}

namespace defence {
void raid(const std::string& property, int strength);
bool raided();
}
