#include "gangs_trouble.hpp"
#include <algorithm>

namespace gangs {
static constexpr int restHoldup = 20, restChase = 26, quietStart = 8, waitHours = 5;

int priceFor(float cash) {
    if (cash < 100) return 0;
    return std::clamp((int)(cash * 0.4f) / 5 * 5, 50, 750);
}

static Move turn(Holdup& h, Demand to, Move what) {
    h.stage = to, h.clock = 0;
    return what;
}

static Move asking(Holdup& h, const HoldupEye& e, float dt) {
    if (e.paid) return turn(h, Demand::Leaving, Move::Take);
    if (e.busy) return Move::None;
    if (e.away > runAt || (h.clock += dt) > askTime) return turn(h, Demand::Fighting, Move::Attack);
    if (!e.gun) return h.drawn = 0, Move::None;
    bool first = h.drawn == 0;
    if ((h.drawn += dt) > 1.6f) return turn(h, Demand::Fighting, Move::Attack);
    return first ? Move::Warn : Move::None;
}

Move step(Holdup& h, const HoldupEye& e, float dt) {
    if (h.stage == Demand::Over) return Move::None;
    if (!e.standing || (h.taken && !e.holder)) return turn(h, Demand::Over, Move::Beaten);
    if (h.stage == Demand::Leaving) return e.away > 60 || (h.clock += dt) > 90 ? turn(h, Demand::Over, Move::End) : Move::None;
    if (e.down) return h.stage == Demand::Fighting ? turn(h, Demand::Leaving, Move::Take) : turn(h, Demand::Leaving, Move::Go);
    if (h.stage == Demand::Fighting) return e.away > 60 || (h.clock += dt) > 120 ? turn(h, Demand::Leaving, Move::Go) : Move::None;
    if (e.hurt) return turn(h, Demand::Fighting, Move::Attack);
    if (h.stage == Demand::Asking) return asking(h, e, dt);
    if (e.away < askAt && !e.busy) return turn(h, Demand::Asking, Move::Ask);
    return e.away > 55 || (h.clock += dt) > 40 ? turn(h, Demand::Leaving, Move::Go) : Move::None;
}

static Move done(Chase& c, Move how) {
    c.over = true;
    return how;
}

static Move onFoot(Chase& c, const ChaseEye& e, float dt) {
    c.apart = e.away > 65 ? c.apart + dt : 0;
    if (e.down) return done(c, Move::End);
    return c.apart > 6 || (c.clock += dt) > 150 ? done(c, Move::Escaped) : Move::None;
}

Move step(Chase& c, const ChaseEye& e, float dt) {
    if (c.over) return Move::None;
    if (!e.standing) return done(c, Move::Beaten);
    if (c.foot) return onFoot(c, e, dt);
    if (e.down) return done(c, Move::End);
    c.clock += dt;
    c.apart = e.away > 130 ? c.apart + dt : 0;
    c.stuck = e.theirs < 3 && e.away > 18 ? c.stuck + dt : 0;
    c.caught = e.away < 18 && (!e.driving || e.speed < 6) ? c.caught + dt : 0;
    if (c.apart > 6 || c.stuck > 8 || c.clock > 180) return done(c, Move::Escaped);
    if (c.caught > 2) return c.foot = true, c.clock = c.apart = 0, Move::GetOut;
    if (e.busy || e.away > 26 || (c.reload -= dt) > 0) return Move::None;
    c.reload = 1.8f;
    return Move::Shoot;
}

void plan(Planner& p, const World& w, const Mood& m, const Dice& dice) {
    if (p.hour < 0 || w.hour < p.hour) p = {w.hour, w.hour + quietStart, w.hour + quietStart, -1, -1};
    if (w.hour == p.hour) return;
    p.hour = w.hour;
    if (!w.awake || w.rate <= 0) return void(p.holdupUntil = p.chaseUntil = -1);
    int clock = w.hour % 24;
    bool night = clock >= 20 || clock < 6;
    float cartel = w.cartel ? 0.5f : 1;
    if (!m.holdups) p.holdupUntil = -1;
    else if (w.hour >= p.holdupFrom && w.hour > p.holdupUntil && dice() < (night ? 0.12f : 0.04f) * (m.hostile ? 1.5f : 1) * w.rate * cartel) p.holdupUntil = w.hour + waitHours;
    if (!m.chases || !m.hostile) p.chaseUntil = -1;
    else if (w.hour >= p.chaseFrom && w.hour > p.chaseUntil && dice() < 0.1f * w.rate * cartel) p.chaseUntil = w.hour + waitHours;
}
bool wantsHoldup(const Planner& p) { return p.hour >= p.holdupFrom && p.hour <= p.holdupUntil; }
bool wantsChase(const Planner& p) { return p.hour >= p.chaseFrom && p.hour <= p.chaseUntil; }
void happened(Planner& p, bool chase) {
    p.holdupFrom = std::max(p.holdupFrom, p.hour + (chase ? 8 : restHoldup)), p.chaseFrom = std::max(p.chaseFrom, p.hour + (chase ? restChase : 8));
    p.holdupUntil = p.chaseUntil = -1;
}
}
