#include "coins_core.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>

namespace coins {
using breakin::Kind;

std::vector<Line> read(const std::string& text) {
    std::vector<Line> out;
    std::istringstream in(text);
    for (std::string row; std::getline(in, row);) {
        std::istringstream s(row);
        Line l;
        std::string kind;
        if (!(s >> l.place >> l.at.x >> l.at.y >> l.at.z >> l.yaw >> kind >> l.was.x >> l.was.y >> l.was.z)) continue;
        if (kind != "jar" && kind != "box" && kind != "drawer" && kind != "none") continue;
        std::string label;
        s >> l.surface >> label, l.tips = label == "tips";
        l.style = kind == "none" ? nothing : kind == "jar" ? breakin::Jar : kind == "box" ? breakin::Box : breakin::CoinDrawer;
        out.push_back(l);
    }
    return out;
}

static bool money(const insides::Take& t) { return !std::strcmp(t.goods->kind, "coins") || !std::strcmp(t.goods->kind, "cashbox"); }

static int keyOf(const insides::Inside& room, int index, V was, V now) {
    for (int i = 0; i < (int)room.takes.size(); i++) {
        auto& take = room.takes[(size_t)i];
        V at{take.at.x, take.at.y, take.at.z};
        if (money(take) && std::min(use::length(at - was), use::length(at - now)) < 0.05f) return insides::keyOf(index, i);
    }
    return 0;
}

V aimAt(const Pot& p) { return p.base + V{0, p.style == breakin::CoinDrawer ? 0 : 0.08f, 0}; }

std::vector<Pot> placed(const std::vector<Line>& lines, const std::vector<insides::Inside>& rooms) {
    std::vector<Pot> out;
    for (auto& l : lines)
        for (int r = 0; r < (int)rooms.size(); r++) {
            auto& room = rooms[(size_t)r];
            if (room.place.id != l.place || l.style == nothing) continue;
            float turn = l.yaw * use::turnsToRadians;
            places::Spot at = places::toWorld(room.place, l.at), was = places::toWorld(room.place, l.was), ahead = places::toWorld(room.place, {l.at.x + std::sin(turn), l.at.y, l.at.z + std::cos(turn)});
            Pot p;
            p.style = l.style, p.base = {at.x, at.y, at.z}, p.yaw = std::atan2(ahead.x - at.x, ahead.z - at.z) / use::turnsToRadians;
            p.plain = !l.tips, p.key = keyOf(room, r, {was.x, was.y, was.z}, aimAt(p));
            if (p.key) out.push_back(p);
        }
    return out;
}

std::vector<int> bare(const std::vector<Pot>& pots, const std::vector<insides::Inside>& rooms) {
    std::vector<int> out;
    for (int r = 0; r < (int)rooms.size(); r++)
        for (int i = 0; i < (int)rooms[(size_t)r].takes.size(); i++) {
            int key = insides::keyOf(r, i);
            if (money(rooms[(size_t)r].takes[(size_t)i]) && std::none_of(pots.begin(), pots.end(), [&](auto& p) { return p.key == key; })) out.push_back(key);
        }
    return out;
}

use::Place placeOf(const Pot& p) { return {p.base, use::around({0, 1, 0}, p.yaw + 180)}; }

breakin::Job jobAt(const Pot& p, float floor) {
    use::Place at = placeOf(p);
    breakin::Job j;
    j.kind = Kind::Coins, j.style = p.style, j.seconds = breakin::coinTime(p.style);
    j.at = at.at + use::turn(at.facing, {0, 0, -gap}), j.at.y = floor;
    j.yaw = std::remainder(p.yaw + 180, 360.f), j.floor = floor - p.base.y, j.reach.grip = {0, p.base.y - floor, gap};
    return j;
}

breakin::Job lying(const Pot& p) {
    breakin::Job j = jobAt(p, p.base.y - 1);
    j.reach.grip = {};
    return j;
}

bool touches(const Pot& p, const breakin::Job& job) {
    if (job.kind != Kind::Coins || job.style != p.style) return false;
    breakin::Job own = jobAt(p, job.at.y);
    return use::length(own.at - job.at) < 0.3f && std::abs(own.floor - job.floor) < 0.3f;
}

bool inFront(const Pot& p, V feet) {
    V away = use::turn(use::inverse(placeOf(p).facing), feet - p.base);
    return away.z < -0.1f && away.z > -1.7f && std::abs(away.x) < 1.1f && away.y < 0.2f && away.y > -1.7f;
}

const char* textOf(int style) { return style == breakin::Jar ? "Empty the coin jar" : style == breakin::Box ? "Empty the cash box" : "Pull out the coin drawer"; }

V fallAt(V from, V to, float time, int n) {
    float u = std::fmod(time * 3.2f + (float)n * 0.37f, 1.f), side = std::sin((float)n * 2.4f) * 0.012f;
    return {from.x + (to.x - from.x) * u + side, from.y + (to.y - from.y) * u * u, from.z + (to.z - from.z) * u + side * 0.7f};
}

std::vector<Beat> beatsOf(int style) {
    if (style == breakin::Jar) return {{0.5f, Cue::Twist}, {1.02f, Cue::Twist}, {1.78f, Cue::LidOff}, {2.5f, Cue::Lift}, {breakin::pourFrom + 0.1f, Cue::Pour}, {4.82f, Cue::SetDown}};
    std::vector<Beat> out{{0.24f, style == breakin::Box ? Cue::Open : Cue::Pull}};
    for (int i = 0; i < breakin::scoops; i++) {
        float from = breakin::scoopFrom + breakin::scoopLong * (float)i;
        out.push_back({from + breakin::scoopLong * 0.32f, Cue::Dig}), out.push_back({from + breakin::scoopLong * 0.72f, Cue::Drop});
    }
    return out;
}
}
