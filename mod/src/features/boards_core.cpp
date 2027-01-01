#include "boards_core.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <locale>
#include <sstream>
#include <utility>

namespace boards {
static std::string lower(std::string text) {
    for (char& c : text) c = c >= 'A' && c <= 'Z' ? char(c + 32) : c;
    return text;
}

Owner ownerOf(const std::string& path) {
    static const char* things[] = {"vehicle", "/van/", "suv", "sedan", "pickup", "shitbox", "oven", "washing machine", "display cabinet", "display bench", "bus stop", "/fences/"};
    static const std::pair<const char*, const char*> shops[] = {
        {"/hardwardstore/", "handy_hanks"}, {"/hardware store/", "dans_hardware"}, {"/gas station/", "gas_mart_central"}, {"/slums gas station/", "gas_mart_west"},
        {"/boutique store/", "boutique"}, {"/pawn shop/", "pawn_shop"}, {"/barbershop/", "barbershop"}, {"/clothing store with interior/", "clothing"},
        {"/tattoo parlour", "tattoo"}, {"/dealership/", "dealership"},
    };
    std::string low = lower(path);
    for (const char* word : things)
        if (low.find(word) != std::string::npos) return {Kind::Thing, nullptr};
    for (auto& [word, code] : shops)
        if (low.find(word) != std::string::npos) return {Kind::Shop, code};
    return {};
}

bool isDoor(const std::string& path) {
    std::string low = lower(path);
    size_t at = low.find("door");
    while (at != std::string::npos && (low.compare(at, 9, "doorframe") == 0 || low.compare(at, 8, "doorwall") == 0)) at = low.find("door", at + 8);
    return at != std::string::npos;
}

static int clockOf(int now) { return (now % dayLong + dayLong) % dayLong; }
bool daytime(int now) { return clockOf(now) >= dawn && clockOf(now) < dusk; }

int nextMorning(int since) {
    int at = since - clockOf(since) + dawn;
    while (at < since + homeWait) at += dayLong;
    return at;
}

void notice(Pane& pane, const Moment& m) {
    if (pane.stage == Stage::Broken && pane.kind == Kind::Shop && !m.open) pane.shut = true;
}

static bool closing(const Pane& pane, const Moment& m) {
    if (pane.kind == Kind::Home) return m.now >= nextMorning(pane.since) && daytime(m.now);
    int age = m.now - pane.since, clock = clockOf(m.now);
    if (m.open && clock >= 5 * hour && clock < 22 * hour && (pane.shut || age >= shopWait)) return true;
    return age >= dayLong && daytime(m.now);
}

bool due(const Pane& pane, const Moment& m, const Rules& rules) {
    int age = m.now - pane.since;
    if (pane.stage == Stage::Whole || age < 0) return false;
    if (pane.stage == Stage::Boarded) return !rules.on || age >= std::clamp(rules.days, 1, mostDays) * dayLong;
    if (pane.stage == Stage::Cracked || pane.kind == Kind::Thing || !rules.on) return age >= dayLong;
    return closing(pane, m);
}

Stage next(const Pane& pane, const Moment& m, const Rules& rules) {
    if (m.watched || !due(pane, m, rules)) return pane.stage;
    return pane.stage == Stage::Broken && pane.kind != Kind::Thing && rules.on ? Stage::Boarded : Stage::Whole;
}

bool Clock::read(int minutes) {
    calm = known && minutes >= now && minutes - now <= 3 ? std::min(calm + 1, 10) : 0;
    now = minutes, known = true;
    return calm >= 10;
}

void settle(Pane& pane, int now) {
    if (pane.stage != Stage::Whole && pane.since > now) pane.since = now, pane.shut = false;
}

std::string pack(const std::vector<Kept>& all) {
    std::string out = "1";
    size_t count = std::min(all.size(), (size_t)mostKept);
    for (size_t i = 0; i < count; i++) {
        const Kept& k = all[i];
        char text[160];
        snprintf(text, sizeof text, ";%d %.2f %.2f %.2f %d %d %d", k.pane, k.at.x, k.at.y, k.at.z, (int)k.stage, k.since, k.shut ? 1 : 0);
        out += text;
        for (size_t j = 0; j < k.marks.size() && j < 8; j++) {
            snprintf(text, sizeof text, " %d %d %d", k.marks[j].x, k.marks[j].y, k.marks[j].shot ? 1 : 0);
            out += text;
        }
    }
    return out;
}

static bool readOne(const std::string& text, Kept& k) {
    std::istringstream in(text);
    in.imbue(std::locale::classic());
    int stage = 0, shut = 0;
    if (!(in >> k.pane >> k.at.x >> k.at.y >> k.at.z >> stage >> k.since >> shut)) return false;
    if (k.pane < 0 || stage < (int)Stage::Cracked || stage > (int)Stage::Boarded || k.since < 0) return false;
    if (!std::isfinite(k.at.x + k.at.y + k.at.z)) return false;
    k.stage = (Stage)stage, k.shut = shut != 0;
    for (int x, y, shot; k.marks.size() < 8 && in >> x >> y >> shot;) {
        if (x < 0 || x > 63 || y < 0 || y > 63) return false;
        k.marks.push_back({(uint8_t)x, (uint8_t)y, shot != 0});
    }
    return !k.marks.empty();
}

bool unpack(const std::string& text, std::vector<Kept>& all) {
    all.clear();
    if (text != "1" && text.rfind("1;", 0) != 0) return false;
    for (size_t at = 1; at < text.size() && all.size() < (size_t)mostKept;) {
        size_t end = std::min(text.find(';', at + 1), text.size());
        Kept k;
        if (readOne(text.substr(at + 1, end - at - 1), k)) all.push_back(std::move(k));
        at = end;
    }
    return true;
}

static float apart(Spot a, Spot b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

Sight sightOf(float away, bool aims, float facing) {
    if (away < 18) return Sight::Always;
    return away > 140 || (aims && facing < 0.25f) ? Sight::Never : Sight::Free;
}

int locate(const Kept& one, const std::vector<Spot>& panes) {
    if (one.pane < (int)panes.size() && apart(one.at, panes[one.pane]) < 0.1f) return one.pane;
    int best = -1;
    float least = 0.1f;
    for (int i = 0; i < (int)panes.size(); i++)
        if (float d = apart(one.at, panes[i]); d < least) least = d, best = i;
    return best;
}
}
