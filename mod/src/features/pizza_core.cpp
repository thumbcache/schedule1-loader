#include "pizza_core.hpp"

namespace pizza {
static Act go(Round& r, Phase phase, Act act) { return r = {phase, 0, 0}, act; }

Act step(Round& r, const Eye& e, float dt) {
    if (r.phase == Phase::Over) return Act::End;
    if (!e.standing || (!e.car && r.phase != Phase::Walk && r.phase != Phase::Ring)) return go(r, Phase::Over, Act::End);
    r.clock += dt;
    r.still = e.speed < 2 ? r.still + dt : 0;
    switch (r.phase) {
        case Phase::Load: return e.aboard ? go(r, Phase::Coming, Act::Drive) : r.clock > 12 ? go(r, Phase::Over, Act::End) : Act::None;
        case Phase::Coming:
            if ((e.away < 9 || (!e.driving && e.away < 40)) && e.speed < 6) return go(r, Phase::Walk, Act::GetOut);
            if (r.still > 25 || r.clock > 180) return e.away < 60 && e.speed < 6 ? go(r, Phase::Walk, Act::GetOut) : go(r, Phase::Leaving, Act::DriveOff);
            return Act::None;
        case Phase::Walk: return e.there ? go(r, Phase::Ring, Act::Knock) : r.clock > 70 ? go(r, Phase::Back, Act::Return) : Act::None;
        case Phase::Ring: return r.clock > 9 ? go(r, Phase::Back, Act::Return) : Act::None;
        case Phase::Back:
            if (e.aboard) return go(r, Phase::Leaving, Act::DriveOff);
            return r.clock > 80 ? go(r, Phase::Over, Act::End) : Act::Board;
        case Phase::Leaving: return (e.hidden && e.watcher > 80) || r.clock > 200 ? go(r, Phase::Over, Act::End) : Act::None;
        default: return Act::End;
    }
}

bool open(int clock) { return clock >= 1100 || clock < 100; }
float pause(int clock, unsigned luck) { return (clock >= 1700 && clock < 2200 ? 100.f : 200.f) + (float)(luck % 120); }
}
