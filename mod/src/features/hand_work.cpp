#include "hand_work.hpp"
#include <algorithm>
#include <cmath>

namespace handwork {
using breakin::Kind;
using use::clamp01;
using use::ramp;
constexpr float strike = 0.2f, rebound = 0.5f, reachIn = 0.46f, searched = 0.58f, onLatch = 0.62f, turned = 0.7f;

Move moveOf(const Verb& v) {
    if (v.panel) return Move::Once;
    if (v.name == "snip") return Move::Squeeze;
    if (v.name == "smash") return Move::Swing;
    if (v.name == "reach" || v.name == "unlatch") return Move::Feel;
    bool door = v.name == "door" || v.name == "pry" || v.roomDoor;
    if (door) return v.bar ? Move::Lever : Move::Throw;
    return v.name == "kick" ? Move::Throw : Move::Once;
}
bool needsMouse(Move m) { return m >= Move::Squeeze; }

void Hand::begin(Move how, Kind what, float time, unsigned seed) {
    *this = {};
    move = how, kind = what, seconds = std::max(time, 0.1f);
    breakin::Job job;
    job.kind = kind, job.seconds = seconds;
    hits = breakin::blows(job);
    float angle = float(seed % 628) * 0.01f, far_ = 0.65f + 0.3f * float(seed / 628 % 100) * 0.01f;
    spot = {std::cos(angle) * handWide * far_, std::sin(angle) * handHigh * far_, 0};
}

void Hand::squeeze(const Input& in, float most) {
    float each = 1.f / squeezes, from = each * (float)done;
    bool final_ = done == squeezes - 1;
    float bitten = final_ ? 1 : from + each * 0.65f;
    if (!away) {
        share = in.left ? std::min(bitten, share + most) : std::max(from, share - most * 1.5f);
        if (share >= bitten && !final_) away = true, heard |= Bite;
    } else if (!in.left) share = std::min(from + each, share + most);
    press = away ? 1 - (share - bitten) / (each * 0.35f) : clamp01((share - from) / (each * 0.65f));
    if (away && share >= from + each - 1e-5f) away = false, done++, press = 0, heard |= Opened;
}

void Hand::swing(const Input& in, float most) {
    if (done >= (int)hits.size()) return void(share = std::min(1.f, share + most));
    float before = done ? hits[done - 1].at : 0, back = done ? before + rebound / seconds : 0, hit = hits[done].at, cocked = hit - strike / seconds;
    if (share < back) share = std::min(back, share + most), press = 0;
    else if (share < cocked) share = std::clamp(share + std::clamp(-in.y / 260 * (cocked - back), -most, most), back, cocked);
    else {
        bool thrown = share > cocked + strike / seconds * 0.3f;
        share = std::min(hit, share + (thrown ? most : std::clamp(in.y / 140 * (hit - cocked), 0.f, most)));
    }
    if (share >= back) press = clamp01((share - back) / (cocked - back)) * (1 - ramp(share, cocked, hit));
    if (share >= hit - 1e-6f) share = hit, done++, press = 0;
}

void Hand::lever(const Input& in, float most, float dt) {
    press = std::clamp(press + std::clamp(-in.y / 220, -dt * 7, dt * 7), 0.f, 1.f);
    if (share >= seated) {
        float pull = in.y < 0 ? -in.y / 1000 : in.y > 0 ? -most * 2 : 0;
        share = std::clamp(share + std::min(pull, most), seated, 1.f);
        return;
    }
    if (in.y == 0 || std::fabs(in.y) <= std::fabs(in.x) * 0.5f) return;
    bool other = last != 0 && (in.y > 0) != (last > 0);
    if (other && std::fabs(last) > 60) heard |= Creak;
    last = other || last == 0 ? in.y : last + in.y;
    if (std::fabs(last) < 260) share = std::min(seated, share + std::min(std::fabs(in.y) / 900, most));
}

void Hand::feel(const Input& in, float most, float dt) {
    kick = std::max(0.f, kick - dt * 6);
    if (share < reachIn) return void(share = std::clamp(share + std::clamp(in.y / 300 * reachIn, -most, most), 0.f, reachIn));
    if (share >= turned) {
        share = std::min(1.f, share + most), press = 1 - ramp(share, 0.71f, 0.76f);
        return;
    }
    if (share >= onLatch) {
        turn = std::clamp(turn + in.x / 220, -1.f, 1.f);
        float goal = onLatch + (turned - onLatch) * std::fabs(turn);
        share = goal > share ? std::min(goal, share + most) : std::max({goal, onLatch, share - most});
        press = clamp01((share - onLatch) / (turned - onLatch));
        return;
    }
    x = std::clamp(x + in.x * 0.00008f, -handWide, handWide), y = std::clamp(y + in.y * 0.00008f, -handHigh, handHigh);
    if (float out = std::hypot(x / handWide, y / handHigh); out > 1) x /= out, y /= out;
    float gap = std::hypot(x - spot.x, y - spot.y);
    bool there = gap < latchNear, moving = std::fabs(in.x) + std::fabs(in.y) > 0.3f;
    if (there && held <= 0) kick = 1, heard |= Touch;
    else if (moving && gap < latchNear * 2.2f) heard |= Scrape;
    held = there ? held + dt : 0;
    if (held >= latchHold) share = std::min(onLatch, share + most);
    else if (moving) share = std::min(searched, share + most);
}

void Hand::step(const Input& in, float dt) {
    heard = 0;
    if (move == Move::None || over()) return;
    dt = std::clamp(dt, 0.f, 0.1f);
    float most = dt / seconds;
    switch (move) {
    case Move::Squeeze: return squeeze(in, most);
    case Move::Throw: return swing(in, most);
    case Move::Lever: return lever(in, most, dt);
    case Move::Feel: return feel(in, most, dt);
    default: share = std::min(1.f, share + most);
    }
}

Line Hand::line() const {
    if (over()) return {};
    if (move == Move::Squeeze) return away ? Line{"Let go: the jaws open"} : Line{"Squeeze: left mouse", true};
    if (move == Move::Throw) {
        if (done >= (int)hits.size()) return {};
        bool back = share < hits[done].at - strike / seconds, foot = kind == Kind::Kick;
        return {back ? foot ? "Pull the foot back: mouse down" : "Lean back: mouse down" : foot ? "Kick: mouse up" : "Throw your shoulder: mouse up"};
    }
    if (move == Move::Lever) return {share < seated ? "Work the bar in: mouse up and down" : "One long pull: mouse down"};
    if (move == Move::Feel) return {share < reachIn ? "Reach in: mouse up" : share < onLatch ? held > 0 ? "That is the latch: keep still" : "Feel for the latch: move the mouse" : share < turned ? "Turn it: mouse to one side" : ""};
    return {};
}

void Hand::show(breakin::Job& job) const {
    if (!needsMouse(move)) return;
    job.own = true, job.press = press, job.kick = kick, job.handX = x, job.handY = y;
}

void Session::begin(Move how, Kind what, float time, unsigned seed) { hand.begin(how, what, time, seed), on = how != Move::None, let = false; }
void Session::again() { hand.begin(hand.move, hand.kind, hand.seconds, 0), on = true; }
End Session::step(const Signs& s, const Input& in, float dt) {
    if (!on) return End::Idle;
    if (!s.use) let = true;
    if ((let && s.use) || !s.inReach || !s.free || !s.same || s.menu || s.hurt || s.escape || s.refused) return stop(), End::Stopped;
    hand.step(in, dt);
    if (!hand.over()) return End::Working;
    return stop(), End::Done;
}
}
