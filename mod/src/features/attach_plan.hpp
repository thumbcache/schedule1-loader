#pragma once
#include "attach_core.hpp"

namespace attach {
struct Stack {
    std::string id;
    int count = 0, value = 0;
    bool locked = false;
    bool operator==(const Stack&) const = default;
};
struct GunRules {
    int rounds = 0;
    std::string spareId;
    int spareRounds = 0;
};
struct Change { int slot; Stack to; };
struct Plan {
    std::string problem;
    std::vector<Change> changes;
    float price = 0;
};
constexpr int partStack = 10;
Plan plan(const std::vector<Stack>& bags, int gunSlot, const Build& next, const GunRules& rules, float cash);
}
