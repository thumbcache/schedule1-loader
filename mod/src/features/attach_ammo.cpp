#include "attach_ammo.hpp"
#include <algorithm>

namespace attach {
const std::vector<Box>& boxes() {
    static const std::vector<Box> all = {
        {"leet_box_pistol", "Box of Pistol Rounds", "70 loose rounds in a steel can. Hold it and click to fill your magazines, or load new ones.", "pistol", "m1911mag", "magazines", 70, 7, 150},
        {"leet_box_revolver", "Box of Revolver Rounds", "36 loose rounds. Hold it and click to fill your cylinders, or load new ones.", "revolver", "revolvercylinder", "cylinders", 36, 6, 45},
        {"leet_box_shells", "Box of Shotgun Shells", "25 shells in a carton. Hold it and click to take shells out.", "shells", "shotgunshell", "shells", 25, 1, 95},
    };
    return all;
}

const Box* boxOf(const std::string& id) {
    for (auto& b : boxes())
        if (id == b.id) return &b;
    return nullptr;
}

static int refill(const std::vector<Stack>& bags, const Box& box, int left, std::vector<Change>& out) {
    int used = 0;
    for (int i = 0; i < (int)bags.size() && left > used; i++) {
        const Stack& s = bags[i];
        if (s.locked || s.id != box.ammo || s.count != 1 || s.value < 0 || s.value >= box.each) continue;
        int add = std::min(box.each - s.value, left - used);
        out.push_back({i, {s.id, 1, s.value + add, false}});
        used += add;
    }
    return used;
}

Fill fill(const std::vector<Stack>& bags, int slot) {
    Fill f;
    const Box* box = slot >= 0 && slot < (int)bags.size() ? boxOf(bags[slot].id) : nullptr;
    if (!box || bags[slot].locked) return f.problem = "That box can not be opened right now", f;
    if (bags[slot].count != 1) return f.problem = "Take one box out of the stack first", f;
    int left = bags[slot].value;
    if (left <= 0) return f.problem = "The box is empty", f;
    if (box->each > 1) f.used = refill(bags, *box, left, f.refills);
    if (f.used) return f;
    for (int i = 0; box->each == 1 && i < (int)bags.size() && f.makeIn < 0; i++)
        if (!bags[i].locked && bags[i].id == box->ammo && bags[i].count > 0 && bags[i].count < partStack) f.makeIn = i, f.onStack = true;
    for (int i = 0; i < (int)bags.size() && f.makeIn < 0; i++)
        if (!bags[i].locked && bags[i].id.empty()) f.makeIn = i;
    if (f.makeIn < 0) return f.problem = "No room for more ammo", f;
    int room = box->each > 1 ? box->each : f.onStack ? partStack - bags[f.makeIn].count : partStack;
    f.makeRounds = f.used = std::min(left, room);
    return f;
}
}
