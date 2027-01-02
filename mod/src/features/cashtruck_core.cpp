#include "cashtruck_core.hpp"
#include <algorithm>
#include <sstream>

namespace cashtruck {
static Act go(Run& r, Phase phase, Act act) { return r.phase = phase, r.clock = r.still = 0, act; }

Act step(Run& r, const Eye& e, float dt) {
    if (r.phase == Phase::Away) return Act::End;
    if (!e.truck) return go(r, Phase::Away, Act::End);
    r.clock += dt;
    r.still = e.speed < 2 ? r.still + dt : 0;
    bool rolling = r.phase == Phase::Drive || r.phase == Phase::Wait;
    if (rolling && e.standing <= 0) return go(r, Phase::Down, Act::Won);
    if (rolling && e.struck) return go(r, Phase::Fight, Act::GetOut);
    switch (r.phase) {
        case Phase::Load: return e.aboard ? go(r, Phase::Drive, Act::Go) : r.clock > 18 ? go(r, Phase::Away, Act::End) : Act::None;
        case Phase::Drive:
            if ((e.away < 11 || (!e.driving && e.away < 35)) && e.speed < 6) return go(r, Phase::Wait, Act::Stop);
            if (r.still > 30 || r.clock > 240) return go(r, Phase::Leaving, Act::DriveOff);
            return Act::None;
        case Phase::Wait: return r.clock < 28 ? Act::None : e.stops ? go(r, Phase::Drive, Act::Go) : go(r, Phase::Leaving, Act::DriveOff);
        case Phase::Fight:
            if (e.standing <= 0) return go(r, Phase::Down, Act::Won);
            return r.clock > 420 && e.watcher > 90 ? go(r, Phase::Away, Act::End) : Act::None;
        case Phase::Down:
        case Phase::Open: return (r.clock > 60 && e.watcher > 130) || r.clock > 1500 ? go(r, Phase::Away, Act::End) : Act::None;
        case Phase::Leaving:
            if (e.struck) return go(r, Phase::Fight, Act::GetOut);
            return (e.hidden && e.watcher > 80) || r.clock > 220 ? go(r, Phase::Away, Act::End) : Act::None;
        default: return Act::End;
    }
}

bool comes(int day, int clock, int last) {
    if (day < 0 || day == last || day % 2) return false;
    int from = 900 + day * 37 % 7 * 100;
    return clock >= from && clock < from + 300;
}
int bagWorth(int bag, unsigned luck) { return 1200 + (int)((luck / 7 + (unsigned)std::max(bag, 0) * 53) % 27) * 50; }

std::string pack(const Shared& s) {
    std::ostringstream out;
    out << s.truck << ' ' << (int)s.phase << ' ' << s.left << ' ' << s.luck;
    for (uint64_t who : s.owner) out << ' ' << who;
    return out.str();
}
Shared read(const std::string& text) {
    std::istringstream in(text);
    Shared s;
    int phase = 0;
    if (!(in >> s.truck >> phase >> s.left >> s.luck) || phase < 0 || phase > (int)Phase::Leaving || s.left < 0 || s.left >= 1 << bags) return {};
    for (uint64_t& who : s.owner)
        if (!(in >> who)) return {};
    return s.phase = (Phase)phase, s;
}
bool takeBag(Shared& s, int bag, uint64_t who) {
    if (s.phase != Phase::Open || !there(s, bag)) return false;
    return s.left &= ~(1 << bag), s.owner[bag] = who, true;
}
int mine(const Shared& s, uint64_t me, int had) {
    int got = 0;
    for (int i = 0; i < bags; i++)
        if (me && s.owner[i] == me && !there(s, i) && !(had >> i & 1)) got |= 1 << i;
    return got;
}
}
