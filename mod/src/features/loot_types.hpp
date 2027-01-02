#pragma once
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace robbery {
struct Spot { float x = 0, y = 0, z = 0; };

enum class Target { Car, Home, Count };
struct Place {
    Target kind = Target::Car;
    int key = 0;
    Spot at;
    std::string name;
    int wealth = 10;
    bool someone = false, driver = false, slow = true, open = false, seated = false;
    int reach = 0, touch = 0, side = 0;
    Spot hand{}, out{};
};
struct Search {
    int id = 0;
    Target kind = Target::Car;
    int key = 0, left = 0, found = 0, bag = 0, wealth = 10;
    Spot at;
    float alarm = -1, clock = 0, idle = 0, calm = 0;
    bool loud = false, someone = false, woken = false, seen = false, called = false, away = false;
    std::set<uint64_t> crew, caught;
};
struct Ledger {
    std::map<int, int> cars, homes, taken;
    int day = -999, carsToday = 0, homesToday = 0, lot = -999;
    std::vector<Search> running;
};
}
