#include "safes_core.hpp"
#include <cstring>
#include <sstream>

namespace safes {
using breakin::Kind;

std::vector<Line> read(const std::string& text) {
    std::vector<Line> out;
    std::istringstream in(text);
    for (std::string row; std::getline(in, row);) {
        std::istringstream s(row);
        Line l;
        float wide, high, deep;
        if (s >> l.room >> l.at.x >> l.at.y >> l.at.z >> l.yaw >> wide >> high >> deep) {
            float turn = l.yaw * use::turnsToRadians, out_ = (deep - front * 2) / 2;
            l.at.x -= std::sin(turn) * out_, l.at.z -= std::cos(turn) * out_;
            out.push_back(l);
        }
    }
    return out;
}

std::vector<Safe> placed(const std::vector<Line>& lines, const std::vector<insides::Inside>& rooms) {
    std::vector<Safe> out;
    for (auto& l : lines)
        for (int r = 0; r < (int)rooms.size(); r++) {
            if (rooms[r].place.id != l.room) continue;
            float turn = l.yaw * use::turnsToRadians;
            places::Spot at = places::toWorld(rooms[r].place, l.at), ahead = places::toWorld(rooms[r].place, {l.at.x + std::sin(turn), l.at.y, l.at.z + std::cos(turn)});
            Safe s;
            s.room = r, s.floor = {at.x, at.y, at.z}, s.yaw = std::atan2(ahead.x - at.x, ahead.z - at.z) / use::turnsToRadians;
            float best = 1.4f;
            for (int i = 0; i < (int)rooms[r].takes.size(); i++) {
                auto& t = rooms[r].takes[i];
                float away = use::length(V{t.at.x, t.at.y, t.at.z} - s.floor - V{0, 0.4f, 0});
                if (!std::strcmp(t.goods->kind, "safe") && away < best) best = away, s.key = (r + 1) * insides::step + i;
            }
            out.push_back(s);
        }
    return out;
}

use::Place placeOf(const Safe& s) { return {s.floor, use::around({0, 1, 0}, s.yaw)}; }

static V targetOf(Kind kind) {
    switch (kind) {
    case Kind::Grind: return {latchX, 0.44f, front + 0.033f};
    case Kind::Crack: return {dialX, knobY, front + 0.045f};
    case Kind::Open: return {handleX, knobY, front + 0.03f};
    default: return {0, breakin::shelfHigh, front};
    }
}

breakin::Job jobAt(const Safe& s, Kind kind, float floor) {
    use::Place at = placeOf(s);
    V target = at.at + use::turn(at.facing, targetOf(kind)), out = use::turn(at.facing, {0, 0, 1});
    breakin::Doorway way = breakin::facing(target, out);
    breakin::Job j;
    j.kind = kind, j.yaw = way.yaw(), j.at = target + out * breakin::gapOf(kind), j.at.y = floor, j.floor = floor - target.y;
    j.seconds = kind == Kind::Open ? breakin::openTime : kind == Kind::Scoop ? breakin::scoopTime : 12;
    j.reach.deep = handleX - hingeX;
    return j;
}

bool touches(const Safe& s, const breakin::Job& job) {
    if (job.kind != Kind::Grind && job.kind != Kind::Crack && job.kind != Kind::Open && job.kind != Kind::Scoop) return false;
    breakin::Job own = jobAt(s, job.kind, job.at.y);
    return use::length(own.at - job.at) < 0.3f && std::abs(own.floor - job.floor) < 0.3f;
}

float grinderTurns(const breakin::Job& job, float share, float time) {
    float t = share * job.seconds, on = breakin::cutting(job, share);
    if (t < 0.08f || share >= 1 || t > job.seconds - 0.12f) return 0;
    return 1 - on * (0.2f + 0.05f * std::sin(time * 1.9f) + 0.04f * std::sin(time * 5.3f));
}
}
