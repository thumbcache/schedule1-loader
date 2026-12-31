#include "fines_core.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace fines {
static constexpr float noticeTime = 1.2f, paidGrace = 30, chaseGrace = 20, settleTime = 9;
static constexpr int mostCount = 6;

int amountOf(float abv, bool drinking, int count, float factor) {
    if (factor <= 0) return 0;
    float base = 20 + 1.6f * std::clamp(abv, 0.f, 100.f);
    float all = base * (drinking ? 1.25f : 1) * (1 + 0.75f * std::clamp(count, 0, mostCount)) * factor;
    return std::max(5, (int)std::lround(all / 5) * 5);
}

int countOn(const Record& r, int day) { return day - r.day >= forgetDays || day < r.day ? 0 : r.count; }

static void clear(Case& c, float grace) { c.phase = Phase::Clear, c.notice = c.left = 0, c.grace = grace; }

static Event flee(Case& c) {
    c.phase = Phase::Fleeing, c.since = 0;
    return Event::Flee;
}

static Event watch(Case& c, const Sight& s, int day, float factor, float dt) {
    bool offence = factor > 0 && s.open && s.abv > 0 && s.seen && !s.wanted && s.distance < sightRange && c.grace <= 0;
    float speed = offence ? (1.5f - s.distance / sightRange) * (s.drinking ? 1.5f : 1) : -0.5f;
    c.notice = std::clamp(c.notice + speed * dt / noticeTime, 0.f, 1.f);
    c.phase = c.notice > 0 ? Phase::Noticed : Phase::Clear;
    if (c.notice < 1) return Event::None;
    c.amount = amountOf(s.abv, s.drinking, countOn({c.count, c.day}, day), factor);
    c.count = countOn({c.count, c.day}, day) + 1, c.day = day;
    c.phase = Phase::Stopped, c.left = patience, c.serial++;
    return Event::Stop;
}

Event step(Case& c, const Sight& s, float moved, int day, float factor, float dt) {
    c.grace = std::max(0.f, c.grace - dt);
    if (c.phase == Phase::Clear || c.phase == Phase::Noticed) return watch(c, s, day, factor, dt);
    if (c.phase == Phase::Stopped) {
        if (s.wanted || factor <= 0) return clear(c, paidGrace), Event::Over;
        c.left -= dt;
        return moved > runAway || c.left <= 0 ? flee(c) : Event::None;
    }
    c.since += dt;
    if (s.wanted || c.since < settleTime) return Event::None;
    clear(c, chaseGrace);
    return Event::Over;
}

Event answer(Case& c, bool paid) {
    if (c.phase != Phase::Stopped) return Event::None;
    if (!paid) return flee(c);
    clear(c, paidGrace);
    return Event::Paid;
}

std::string pack(const std::vector<Notice>& notices) {
    std::ostringstream out;
    for (auto& n : notices) out << n.code << ' ' << (int)n.phase << ' ' << n.serial << ' ' << n.amount << ' ' << n.abv << '\n';
    return out.str();
}

std::vector<Notice> unpack(const std::string& text) {
    std::vector<Notice> all;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line) && all.size() < 32;) {
        std::istringstream row(line);
        Notice n;
        int phase = 0;
        if (!(row >> n.code >> phase >> n.serial >> n.amount >> n.abv)) continue;
        if (phase < 0 || phase > (int)Phase::Fleeing || n.amount < 0 || n.amount > 100000) continue;
        n.phase = (Phase)phase;
        all.push_back(n);
    }
    return all;
}

Bill split(int amount, float cash, float bank) {
    Bill b;
    b.cash = std::min((float)amount, std::max(0.f, std::floor(cash)));
    b.bank = amount - b.cash;
    b.ok = b.bank <= std::max(0.f, bank);
    return b;
}

std::string encode(const Book& book) {
    std::ostringstream out;
    for (auto& [who, r] : book)
        if (r.count > 0) out << who << ' ' << r.count << ' ' << r.day << '\n';
    return out.str();
}

Book decode(const std::string& text) {
    Book book;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        std::istringstream row(line);
        std::string who;
        Record r;
        if (row >> who >> r.count >> r.day && r.count > 0 && r.day >= 0) book[who] = {std::min(r.count, 99), r.day};
    }
    return book;
}
}
