#pragma once
#include "attach_plan.hpp"

namespace attach {
struct Box {
    const char *id, *name, *about, *icon, *ammo, *filled;
    int rounds, each;
    float price;
};
const std::vector<Box>& boxes();
const Box* boxOf(const std::string& id);

struct Fill {
    std::string problem;
    std::vector<Change> refills;
    int makeIn = -1, makeRounds = 0;
    bool onStack = false;
    int used = 0;
    bool any() const { return used > 0; }
};
Fill fill(const std::vector<Stack>& bags, int boxSlot);
}
