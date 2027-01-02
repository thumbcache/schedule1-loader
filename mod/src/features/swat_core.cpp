#include "swat_core.hpp"
#include <algorithm>

namespace swat {
bool Alarm::step(int level, float dt) {
    wait = std::max(0.f, wait - dt);
    heat = level >= fullLevel ? heat + dt : 0;
    if (heat < patience || wait > 0) return false;
    heat = 0, wait = rest;
    return true;
}

static Act go(Squad& s, Phase phase, Act act) {
    s = {};
    s.phase = phase;
    return act;
}

static Act coming(Squad& s, const Eye& e, float dt) {
    if (!e.wanted) return go(s, Phase::Leaving, Act::DriveOff);
    bool flees = e.driving && e.target > 15;
    s.still = e.speed < 2 ? s.still + dt : 0;
    if (!flees && (e.away < 22 || (s.still > 8 && e.away < 90))) return go(s, Phase::Out, Act::GetOut);
    if (s.clock > 150 && !flees) return e.away < 130 ? go(s, Phase::Out, Act::GetOut) : go(s, Phase::Leaving, Act::DriveOff);
    if (s.clock > 300) return go(s, Phase::Leaving, Act::DriveOff);
    if ((s.asked += dt) < 3) return Act::None;
    s.asked = 0;
    return Act::Drive;
}

static Act back(Squad& s, const Eye& e) {
    if (e.aboard < e.standing && s.clock < 25) return Act::None;
    if (!e.aboard) return go(s, Phase::Over, Act::End);
    return e.wanted ? go(s, Phase::Coming, Act::Drive) : go(s, Phase::Leaving, Act::DriveOff);
}

Act step(Squad& s, const Eye& e, float dt) {
    if (s.phase == Phase::Over) return Act::End;
    if (!e.standing) return go(s, Phase::Over, Act::End);
    s.clock += dt;
    if (!e.van && s.phase != Phase::Out) return go(s, Phase::Over, Act::End);
    switch (s.phase) {
        case Phase::Load:
            if (e.aboard < e.standing && s.clock < 12) return Act::None;
            return e.aboard ? go(s, Phase::Coming, Act::Drive) : go(s, Phase::Over, Act::End);
        case Phase::Coming: return coming(s, e, dt);
        case Phase::Out:
            if (!e.wanted) return e.van ? go(s, Phase::Back, Act::GoBack) : go(s, Phase::Over, Act::End);
            s.lost = e.driving && e.away > 60 ? s.lost + dt : 0;
            return s.lost > 8 && e.van ? go(s, Phase::Back, Act::GoBack) : Act::None;
        case Phase::Back: return back(s, e);
        case Phase::Leaving: return (e.hidden && e.watcher > 90) || s.clock > 240 ? go(s, Phase::Over, Act::End) : Act::None;
        default: return Act::End;
    }
}

int vans(int bounty, int room, int seats) {
    if (seats < 2) return 0;
    int men = std::min(seats, menMost), wanted = bounty >= 1500 ? vansMost : 1;
    return std::clamp(room / men, 0, wanted);
}
}
