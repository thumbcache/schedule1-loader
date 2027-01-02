#include "ambulance_core.hpp"

namespace ambulance {
static Act go(Run& r, Phase phase, Act act) { return r.phase = phase, r.clock = r.still = 0, act; }

Act step(Run& r, const Eye& e, float dt) {
    if (r.phase == Phase::Over) return Act::End;
    bool afoot = r.phase == Phase::Walk || r.phase == Phase::Treat;
    if (!e.standing || (!e.van && !afoot)) return go(r, Phase::Over, Act::End);
    r.clock += dt;
    r.still = e.speed < 2 ? r.still + dt : 0;
    switch (r.phase) {
        case Phase::Load: return e.aboard ? go(r, Phase::Coming, Act::Drive) : r.clock > 14 ? go(r, Phase::Over, Act::End) : Act::None;
        case Phase::Coming:
            if (!e.patient) return go(r, Phase::Leaving, Act::DriveOff);
            if (e.danger && e.away < 60) return r.clock > 150 ? go(r, Phase::Leaving, Act::DriveOff) : Act::None;
            if ((e.away < 13 || (!e.driving && e.away < 45)) && e.speed < 6) return go(r, Phase::Walk, Act::GetOut);
            if (r.still > 25 || r.clock > 180) return e.away < 60 && e.speed < 6 ? go(r, Phase::Walk, Act::GetOut) : go(r, Phase::Leaving, Act::DriveOff);
            return Act::None;
        case Phase::Walk:
            if (!e.patient || e.danger || r.clock > 60) return go(r, Phase::Back, Act::Return);
            return e.there ? go(r, Phase::Treat, Act::Kneel) : Act::None;
        case Phase::Treat:
            if (!e.patient || e.danger) return go(r, Phase::Back, Act::Return);
            if (r.clock < treatTime) return Act::None;
            if (!r.healed) return r.healed = true, Act::Heal;
            return r.clock > treatTime + 3 ? go(r, Phase::Back, Act::Return) : Act::None;
        case Phase::Back:
            if (e.aboard) return go(r, Phase::Leaving, Act::DriveOff);
            return r.clock > 80 ? go(r, Phase::Over, Act::End) : Act::Board;
        case Phase::Leaving: return (e.hidden && e.watcher > 80) || r.clock > 200 ? go(r, Phase::Over, Act::End) : Act::None;
        default: return Act::End;
    }
}

bool due(const Call& c) { return !c.inside && c.age >= c.delay && c.away < 170; }
float delayOf(unsigned luck) { return 14 + (float)(luck % 17); }
}
