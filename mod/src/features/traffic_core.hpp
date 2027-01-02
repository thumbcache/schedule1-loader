#pragma once
#include <string>
#include <vector>

namespace traffic {
enum class Level { Off, Light, Normal, Busy, Count };
enum class Do { Nothing, Route, Leave, Back, Release, Remove };
constexpr int carsMost = 8;
constexpr float farAway = 330, close = 9, waitMost = 22, stuckMost = 28, boardMost = 12, backMost = 62;

struct Car {
    int legs = 2, backs = 0;
    bool aboard = false, leaving = false;
    float still = 0, idle = 0, age = 0;
};
struct Look {
    bool room = false, alive = true, hidden = false, player = false, driver = true, seated = true, going = true;
    float speed = 0, left = 1e9f, watcher = 0;
};

const std::vector<std::string>& levelNames();
int wanted(Level level, int hour);
Do step(Car& car, const Look& look, float dt);
int pick(const std::vector<int>& weights, unsigned roll);
int weightOf(const std::string& code);
}
