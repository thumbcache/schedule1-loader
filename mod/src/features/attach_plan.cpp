#include "attach_plan.hpp"
#include <algorithm>

namespace attach {
struct Bags {
    std::vector<Stack> now;
    bool take(const std::string& id) {
        for (auto& s : now)
            if (!s.locked && s.id == id && s.count > 0) return --s.count ? true : (s = {}, true);
        return false;
    }
    bool give(const std::string& id, int value, bool stacks) {
        for (auto& s : now)
            if (stacks && !s.locked && s.id == id && s.count < partStack) return s.count++, true;
        for (auto& s : now)
            if (!s.locked && s.id.empty()) return s = {id, 1, value}, true;
        return false;
    }
};

static std::string spare(Bags& bags, Stack& gun, const GunRules& rules) {
    int left = gun.value - rules.rounds;
    if (left <= 0) return "";
    if (rules.spareId.empty() || rules.spareRounds <= 0) return "Shoot some rounds first, they do not fit any more";
    gun.value = rules.rounds;
    for (; left > 0; left -= rules.spareRounds)
        if (!bags.give(rules.spareId, std::min(left, rules.spareRounds), false)) return "Make room for the spare rounds first";
    return "";
}

Plan plan(const std::vector<Stack>& before, int gunSlot, const Build& next, const GunRules& rules, float cash) {
    if (gunSlot < 0 || gunSlot >= (int)before.size() || before[gunSlot].count != 1) return {"That gun is not there any more", {}, 0};
    if (before[gunSlot].locked) return {"That gun is in use right now", {}, 0};
    Build old = read(before[gunSlot].id);
    if (old.gun != next.gun || !valid(next) || !valid(old)) return {"These parts do not fit this gun", {}, 0};
    Bags bags{before};
    Plan result;
    Stack gun = before[gunSlot];
    gun.id = write(next);
    for (int s = 0; s < SlotCount; s++) {
        if (old.has[s] == next.has[s] || next.has[s] == '0') continue;
        const Part* p = partOf((Slot)s, next.has[s]);
        if (s == Finish) result.price += p->price;
        else if (!bags.take(p->id)) return {std::string("You do not have the ") + p->name, {}, 0};
    }
    if (result.price > cash) return {"You do not have enough cash", {}, 0};
    for (int s = 0; s < Finish; s++) {
        if (old.has[s] == next.has[s] || old.has[s] == '0') continue;
        if (!bags.give(partOf((Slot)s, old.has[s])->id, -1, true)) return {"Make room for the parts you take off", {}, 0};
    }
    if (std::string problem = spare(bags, gun, rules); !problem.empty()) return {problem, {}, 0};
    bags.now[gunSlot] = gun;
    for (int i = 0; i < (int)before.size(); i++)
        if (!(bags.now[i] == before[i])) result.changes.push_back({i, bags.now[i]});
    std::stable_sort(result.changes.begin(), result.changes.end(), [&](auto& a, auto& b) { return (a.slot == gunSlot) < (b.slot == gunSlot); });
    return result;
}
}
