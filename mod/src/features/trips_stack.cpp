#include "trips_stack.hpp"
#include <algorithm>

namespace trips {
unsigned touchedBy(const std::string& name) {
    struct Row { const char* name; unsigned touches; };
    static const Row rows[] = {
        {"WeedInstance", Lids | Eyes | Sound}, {"MethInstance", Lids | Eyes | Pupils | Sound}, {"CocaineInstance", Eyes | Pupils | Sound}, {"ShroomInstance", Eyes | Pupils | Sound},
        {"Athletic", Lids}, {"Energizing", Lids}, {"Sedating", Lids | Droop}, {"BrightEyed", Eyes}, {"Electrifying", Eyes}, {"Zombifying", Eyes}, {"Schizophrenic", Pupils | Sound | Droop}};
    for (const Row& r : rows)
        if (name == r.name) return r.touches;
    return 0;
}

bool Active::has(Key effect) const {
    return std::any_of(effects.begin(), effects.end(), [&](const Part& p) { return p.key == effect; });
}

const Active* Stack::lastOf(Key type) const {
    for (size_t i = doses.size(); type && i--;)
        if (doses[i].type.key == type) return &doses[i];
    return nullptr;
}

bool Stack::touches(Touch what) const {
    return std::any_of(doses.begin(), doses.end(), [&](const Active& d) {
        return (d.type.touches & what) || std::any_of(d.effects.begin(), d.effects.end(), [&](const Part& p) { return p.touches & what; });
    });
}

Taken Stack::take(Active dose) {
    Taken t;
    dose.length = std::max(dose.length, 1);
    if (dose.left <= 0) dose.left = dose.length;
    if (const Active* old = lastOf(dose.type.key)) t.oldType = old->product;
    for (const Part& p : dose.effects)
        if (std::any_of(doses.begin(), doses.end(), [&](const Active& d) { return d.has(p.key); })) t.held.push_back(p.key);
    auto same = std::find_if(doses.begin(), doses.end(), [&](const Active& d) { return d.product == dose.product; });
    if (same != doses.end()) {
        dose.left = std::min(dose.left + same->left, dose.length * mostLengths);
        doses.erase(same);
    }
    dose.serial = t.serial = doses.empty() ? serials = 0 : ++serials;
    doses.push_back(std::move(dose));
    return t;
}

std::vector<Return> Stack::returning(unsigned lost, std::vector<Return> back) const {
    struct Entry { Return who; unsigned touches; };
    std::vector<Entry> order;
    for (const Active& d : doses) {
        bool applied = d.type.key && lastOf(d.type.key) == &d;
        if (applied) order.push_back({{d.product, nullptr, std::find(back.begin(), back.end(), Return{d.product, nullptr, true}) != back.end()}, d.type.touches & ~Sound});
        for (const Part& p : d.effects) order.push_back({{d.product, p.key, false}, p.touches & ~Sound});
    }
    std::vector<bool> chosen(order.size());
    for (size_t i = 0; i < order.size(); i++)
        if (order[i].who.whole) chosen[i] = true, lost |= order[i].touches;
    for (bool more = true; more;) {
        more = false;
        for (unsigned bit : {Lids, Eyes, Pupils, Droop}) {
            if (!(lost & bit)) continue;
            size_t at = order.size();
            while (at && !(order[at - 1].touches & bit)) at--;
            if (!at || chosen[at - 1]) continue;
            chosen[at - 1] = more = true, lost |= order[at - 1].touches;
        }
    }
    back.clear();
    for (size_t i = 0; i < order.size(); i++)
        if (chosen[i]) back.push_back(order[i].who);
    return back;
}

Ended Stack::end(size_t at, bool restore) {
    Ended e;
    bool applied = doses[at].type.key && lastOf(doses[at].type.key) == &doses[at];
    Active gone = std::move(doses[at]);
    doses.erase(doses.begin() + at);
    e.product = gone.product, e.type = applied;
    unsigned lost = applied ? gone.type.touches : 0;
    std::vector<Return> first;
    if (const Active* older = applied ? lastOf(gone.type.key) : nullptr) first.push_back({older->product, nullptr, true});
    for (const Part& p : gone.effects) {
        lost |= p.touches;
        if (std::none_of(doses.begin(), doses.end(), [&](const Active& d) { return d.has(p.key); })) e.effects.push_back(p.key);
    }
    if (restore) e.back = returning(lost, first);
    return e;
}

std::vector<Ended> Stack::step(int minutes) {
    std::vector<Ended> out;
    for (Active& d : doses) d.left -= minutes;
    for (size_t i = 0; i < doses.size();)
        if (doses[i].left <= 0) out.push_back(end(i, true));
        else i++;
    return out;
}

std::vector<Ended> Stack::keepNewest() {
    std::vector<Ended> out;
    while (doses.size() > 1) out.push_back(end(0, true));
    return out;
}

std::vector<Ended> Stack::endAll() {
    std::vector<Ended> out;
    while (!doses.empty()) out.push_back(end(doses.size() - 1, false));
    return out;
}
}
