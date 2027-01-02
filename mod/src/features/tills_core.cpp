#include "tills_core.hpp"
#include <cstring>
#include <sstream>

namespace tills {
using breakin::Kind;

std::vector<Line> read(const std::string& text) {
    std::vector<Line> out;
    std::istringstream in(text);
    for (std::string row; std::getline(in, row);) {
        std::istringstream s(row);
        Line l;
        if (s >> l.place >> l.at.x >> l.at.y >> l.at.z >> l.yaw) out.push_back(l);
    }
    return out;
}

std::vector<Till> placed(const std::vector<Line>& lines, const std::vector<insides::Inside>& rooms) {
    std::vector<Till> out;
    for (auto& l : lines) {
        for (int i = 0; i < (int)robbery::shops.size(); i++)
            if (l.place == robbery::shops[i].code) out.push_back({i, 0, {l.at.x, l.at.y, l.at.z}, l.yaw});
        for (int r = 0; r < (int)rooms.size(); r++) {
            if (rooms[r].place.id != l.place) continue;
            float turn = l.yaw * use::turnsToRadians;
            places::Spot at = places::toWorld(rooms[r].place, l.at), ahead = places::toWorld(rooms[r].place, {l.at.x + std::sin(turn), l.at.y, l.at.z + std::cos(turn)});
            Till t;
            t.base = {at.x, at.y, at.z}, t.yaw = std::atan2(ahead.x - at.x, ahead.z - at.z) / use::turnsToRadians;
            float best = 0.7f;
            for (int i = 0; i < (int)rooms[r].takes.size(); i++) {
                auto& take = rooms[r].takes[i];
                float away = use::length(V{take.at.x, take.at.y, take.at.z} - t.base);
                if (!std::strcmp(take.goods->kind, "till") && away < best) best = away, t.key = (r + 1) * insides::step + i;
            }
            out.push_back(t);
        }
    }
    return out;
}

use::Place placeOf(const Till& t) { return {t.base, use::around({0, 1, 0}, t.yaw)}; }

breakin::Job jobAt(const Till& t, float floor) {
    use::Place at = placeOf(t);
    V target = at.at + use::turn(at.facing, {0, breakin::tillHigh, breakin::tillFront}), out = use::turn(at.facing, {0, 0, 1});
    breakin::Job j;
    j.kind = Kind::Till, j.yaw = breakin::facing(target, out).yaw(), j.at = target + out * breakin::gapOf(Kind::Till), j.at.y = floor;
    j.floor = floor - target.y, j.seconds = breakin::tillTime;
    return j;
}

bool touches(const Till& t, const breakin::Job& job) {
    if (job.kind != Kind::Till) return false;
    breakin::Job own = jobAt(t, job.at.y);
    return use::length(own.at - job.at) < 0.3f && std::abs(own.floor - job.floor) < 0.3f;
}

bool inFront(const Till& t, V feet) {
    V gap = use::turn(use::inverse(placeOf(t).facing), feet - t.base);
    return gap.z > 0.3f && gap.z < 1.7f && std::abs(gap.x) < 1.1f && gap.y < 0.2f && gap.y > -1.6f;
}

int takenAt(float t) {
    int n = 0;
    while (n < breakin::tillCount && t >= breakin::tillLead + breakin::tillEach * (n + 0.9f)) n++;
    return n;
}
}
