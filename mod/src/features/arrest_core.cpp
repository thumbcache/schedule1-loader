#include "arrest_core.hpp"
#include <algorithm>
#include <cmath>

namespace arrest {
const std::vector<std::string> basics = {"tshirt", "jeans", "sneakers"};

Taking takes(rules::Arrest rule) { return {rule == rules::Arrest::Carried || rule == rules::Arrest::Everything, rule == rules::Arrest::Everything}; }
bool mayRespawn(rules::Death rule) { return rule == rules::Death::Respawn || rule == rules::Death::RespawnLoseCarried; }
bool losesCarried(rules::Death rule, bool arrested) { return rule == rules::Death::RespawnLoseCarried && !arrested; }

void add(std::vector<Loss>& out, const std::string& name, int count) {
    if (count <= 0) return;
    for (auto& l : out)
        if (l.name == name) return void(l.count += count);
    out.push_back({name, count});
}

void seize(const inv::Slots& from, const Name& name, const std::vector<std::string>& spare, std::vector<Loss>& out) {
    for (inv::Slot* s : from) {
        if (!s->held() || !s->canGive() || std::find(spare.begin(), spare.end(), s->id()) != spare.end()) continue;
        std::string what = name(*s);
        int count = s->count();
        s->clear();
        if (!s->held()) add(out, what, count);
    }
}

Shed shed(const inv::Slots& from, const inv::Spawn& spawn) {
    Shed out;
    for (inv::Slot* s : from) {
        if (!s->held()) continue;
        if (s->canGive() && inv::dropFrom(*s, s->count(), spawn).empty()) out.dropped++;
        else out.kept++;
    }
    return out;
}

std::vector<std::string> notice(const std::vector<Loss>& losses, float cash, int most) {
    std::vector<std::string> out;
    if (cash > 0) out.push_back("$" + std::to_string((long long)std::llround(cash)) + " cash confiscated");
    int room = std::max(1, most - (int)out.size()), total = (int)losses.size();
    int shown = total <= room ? total : room - 1;
    for (int i = 0; i < shown; i++)
        out.push_back(losses[i].name + (losses[i].count > 1 ? " x" + std::to_string(losses[i].count) : "") + " confiscated");
    if (shown < total) out.push_back("and " + std::to_string(total - shown) + " more kinds of item");
    return out;
}
}
