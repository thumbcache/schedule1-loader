#include "roulette_view.hpp"
#include <algorithm>
#include <cmath>

namespace roulette {
static constexpr float turnRound = 6.2831853f, cruise = 0.12f, lane = 0.007f, gap = 0.05f;
static constexpr int lanes = 2 * tallest;
static constexpr P3 comesFrom{0.05f, 0.05f, -1.05f};
static constexpr int slotsMost = 8;
static constexpr float sideFrom = 1.2f, sideTime = 0.6f;
static constexpr float rakeTime = 1.0f, payFrom = 0.9f, payTime = 0.75f, takeFrom = 2.3f, takeTime = 0.8f;

static uint32_t scatter(uint32_t v) {
    v = (v ^ (v >> 16)) * 0x7feb352du;
    v = (v ^ (v >> 15)) * 0x846ca68bu;
    return v ^ (v >> 16);
}
P3 sway(int spot, int level, float& turn) {
    uint32_t r = scatter((uint32_t)spot * 977u + (uint32_t)level * 31u + 5);
    float a = (float)(r & 1023) / 1024 * turnRound, d = std::sqrt((float)(r >> 10 & 1023) / 1024) * chipSway;
    turn = (float)(r >> 20 & 1023) / 1024 * 360;
    return {std::cos(a) * d, 0, std::sin(a) * d};
}

std::vector<int> split(int amount, const Limits& l, int most) {
    std::vector<int> out;
    for (int k = kinds - 1; k >= 0; k--) {
        bool here = worth[k] >= 1000 || std::find(std::begin(l.chips), std::end(l.chips), worth[k]) != std::end(l.chips);
        while (here && amount >= worth[k] && (int)out.size() < most) out.push_back(k), amount -= worth[k];
    }
    return out;
}

Cloth::Stack& Cloth::at(int spot) {
    for (auto& s : stacks)
        if (s.first == spot) return s.second;
    return stacks.emplace_back(spot, Stack{}).second;
}
const Cloth::Stack* Cloth::find(int spot) const {
    for (auto& s : stacks)
        if (s.first == spot) return &s.second;
    return nullptr;
}
float Cloth::top(int spot) const {
    const Stack* s = find(spot);
    return s ? (float)s->chips.size() * chipHigh : 0;
}
bool Cloth::busy() const { return !air.empty() || over; }

static int plain() { return (int)spots().size(); }
static int spotOf(int id) { return id < plain() ? id : (id - plain()) / slotsMost; }
static P3 placeOf(int id) { return id < plain() ? spotPlace(id) : sidePlace(spotOf(id), (id - plain()) % slotsMost); }
static int idOf(const Pile& p) { return plain() + p.spot * slotsMost + p.slot; }
static int worthOf(int kind) { return kind < kinds ? worth[kind] : 1; }
static int valueOf(const std::vector<int>& chips) {
    int sum = 0;
    for (int k : chips) sum += worthOf(k);
    return sum;
}

void Cloth::takeAway(const P3& way) {
    float landed = 0, lastOut = -gap, allGone = 0;
    int lowest = lanes, deepest = 0;
    for (auto& f : air) {
        if (!f.away) landed = std::max(landed, f.wait + flightTime - f.clock);
        else lastOut = std::max(lastOut, f.wait - f.clock), allGone = std::max(allGone, f.wait + flightTime - f.clock), lowest = std::min(lowest, f.lane);
    }
    float started = std::max(landed, lastOut + gap);
    std::vector<Flying> leaving;
    for (auto& [spot, s] : stacks) {
        if (s.from.x != way.x || s.from.z != way.z) continue;
        int had = valueOf(s.chips), before = 0;
        for (; had > s.wanted && !s.chips.empty(); s.chips.pop_back()) {
            int kind = s.chips.back(), level = (int)s.chips.size() - 1;
            had -= worthOf(kind);
            auto waiting = std::find_if(air.begin(), air.end(), [&, at = spot](const Flying& o) { return !o.away && o.wait > 0 && o.spot == at && o.level == level; });
            if (waiting != air.end()) air.erase(waiting);
            else leaving.push_back({kind, spot, level, before++, 0, 0, true, s.from});
        }
        deepest = std::max(deepest, before);
    }
    if (lowest < deepest) lowest = lanes, started = std::max(started, allGone);
    for (auto& f : leaving) f.wait = started + gap * (float)f.lane, f.lane = lowest - 1 - f.lane, air.push_back(f);
}

void Cloth::bring(const P3& way, const Limits& l) {
    float lastIn = -gap, allIn = 0, allGone = 0;
    int highest = 0;
    for (auto& f : air) {
        if (f.away) allGone = std::max(allGone, f.wait + flightTime - f.clock);
        else lastIn = std::max(lastIn, f.wait - f.clock), allIn = std::max(allIn, f.wait + flightTime - f.clock), highest = std::max(highest, f.lane + 1);
    }
    float started = std::max(allGone, lastIn + gap);
    if (highest + tallest > lanes) highest = 0, started = std::max(started, allIn);
    for (auto& [spot, s] : stacks) {
        if (s.from.x != way.x || s.from.z != way.z) continue;
        std::vector<int> more = s.colour < 0 ? split(s.wanted - valueOf(s.chips), l, 99) : std::vector<int>((size_t)std::max(0, s.wanted - (int)s.chips.size()), kinds + s.colour);
        if (s.chips.size() + more.size() > (size_t)tallest) {
            s.chips = split(s.wanted, l);
            std::erase_if(air, [at = spot](const Flying& f) { return f.spot == at; });
            continue;
        }
        for (int step = 0; step < (int)more.size(); step++) {
            air.push_back({more[(size_t)step], spot, (int)s.chips.size(), highest + step, 0, started + gap * (float)step, false, s.from});
            s.chips.push_back(more[(size_t)step]);
        }
    }
}

void Cloth::sync(const Slip& slip, const Limits& l, const std::vector<Pile>& side) {
    if (over) return;
    for (auto& s : stacks) s.second.wanted = 0;
    for (auto& c : slip) {
        Stack& s = at(c.spot);
        s.wanted = c.amount, s.from = comesFrom;
    }
    for (auto& p : side) {
        Stack& s = at(idOf(p));
        s.wanted = p.count, s.colour = p.colour, s.from = p.from;
    }

    std::vector<P3> ways;
    auto comes = [](const P3& a, const P3& b) { return a.x == b.x && a.z == b.z; };
    for (auto& [spot, s] : stacks)
        if (std::none_of(ways.begin(), ways.end(), [&, from = s.from](const P3& w) { return comes(w, from); })) ways.push_back(s.from);
    std::stable_partition(ways.begin(), ways.end(), [&](const P3& w) { return comes(w, comesFrom); });
    for (auto& w : ways) takeAway(w);
    for (auto& w : ways) bring(w, l);
    std::erase_if(stacks, [](auto& s) { return s.second.chips.empty(); });
}

void Cloth::rest() { air.clear(); }
void Cloth::reset() { stacks.clear(), air.clear(), won.clear(), over = false, clearTime = 0, marked = -1; }

void Cloth::step(float dt) {
    for (auto& f : air) {
        float wait = std::min(f.wait, dt);
        f.wait -= wait, f.clock += dt - wait;
        if (f.clock >= flightTime && !f.away) clicks++;
    }
    std::erase_if(air, [](const Flying& f) { return f.clock >= flightTime; });
    if (over) clearTime += dt;
}

void Cloth::settle(const Slip& bets, int number, int paid, const Limits& l, const std::vector<Pile>& side) {
    if (over) return;
    sync(bets, l, side), rest();
    over = true, clearTime = 0, marked = number;
    int staked = 0, lanesPaid = 0;
    for (auto& [spot, s] : stacks) {
        const Spot& field = spots()[(size_t)spotOf(spot)];
        s.wins = covers(field, number);
        if (s.wins && s.colour < 0) staked += s.wanted;
        if (s.wins && s.colour >= 0 && lanesPaid < mostPaid) s.paid = std::min(paidTall, payout(field.kind) * (int)s.chips.size()), s.lane = lanesPaid++;
    }
    std::vector<int> all = split(std::max(0, paid - staked), l, mostWon);
    for (size_t i = 0; i < all.size(); i++) {
        if (i % 10 == 0) won.emplace_back();
        won.back().chips.push_back(all[i]);
    }
}

static P3 flight(P3 to, float clock, int track, float high, P3 from) {
    float t = std::clamp(clock / flightTime, 0.f, 1.f), go = ease(t / 0.74f), drop = std::clamp((t - 0.76f) / 0.24f, 0.f, 1.f);
    P3 at = to + from * (1 - go);
    float over = cruise + lane * (float)track;
    at.y = over + from.y * (1 - go) + (high - over) * drop * drop;
    return at;
}

void Cloth::poses(std::vector<ChipPose>& out) const {
    out.clear();
    auto add = [&](ChipPose p) {
        if ((int)out.size() < mostChips && p.size > 0.01f) out.push_back(p);
    };
    auto pile = [&](int spot, const Stack& s) {
        P3 base = placeOf(spot);
        bool lifted = false;
        float size = 1;
        if (over && !s.wins) {
            for (auto& [other, w] : stacks) {
                P3 o = placeOf(other);
                lifted |= w.wins && o.x < base.x + 0.05f && std::fabs(o.z - base.z) < 0.13f;
            }
            P3 mark = spotPlace(marked);
            lifted |= mark.x < base.x + 0.05f && std::fabs(mark.z - base.z) < 0.13f;
            float p = std::clamp((clearTime - 0.22f) / (rakeTime - 0.22f), 0.f, 1.f);
            P3 by = P3{-1.45f, 0, 0.09f} * (p * p * (1.6f - 0.6f * p));
            base = base + by;
            if (lifted) base.y += 0.13f * ease(clearTime / 0.2f);
            size = std::clamp((base.x - made.clothLeft + 0.03f) / 0.05f, 0.f, 1.f);
        }
        if (over && s.wins) {
            float t = (clearTime - takeFrom) / takeTime;
            P3 way = s.colour < 0 ? P3{0, 0, -1.1f} : s.from - onTable(6, 2);
            way = way * ease((t - 0.25f) / 0.75f), way.y = (s.colour < 0 ? 0.12f : 0.2f + 0.04f * (float)s.colour) * ease(t / 0.3f);
            base = base + way;
            size = 1 - ease((t - 0.8f) / 0.2f);
        }
        for (int i = 0; i < (int)s.chips.size(); i++) {
            if (std::any_of(air.begin(), air.end(), [&, at = spot](const Flying& f) { return !f.away && f.spot == at && f.level == i; })) continue;
            ChipPose p{s.chips[(size_t)i], base, 0, 0, size};
            P3 off = sway(spot, i, p.turn);
            p.at = p.at + off, p.at.y += (float)i * chipHigh;
            add(p);
        }
        float in = std::clamp((clearTime - sideFrom - gap * (float)s.lane) / sideTime, 0.f, 1.f);
        for (int i = 0; over && in > 0 && i < s.paid; i++) {
            float drop = std::clamp((in - 0.76f) / 0.24f, 0.f, 1.f), lane = 0.26f + 0.025f * (float)s.lane + (float)i * chipHigh;
            int level = (int)s.chips.size() + i;
            ChipPose p{kinds + s.colour, mix({made.clothLeft + 0.02f, 0, 0.405f}, base, ease(in / 0.74f)), 0, 0, std::min(size, ease(in * 5))};
            P3 off = sway(spot, level, p.turn);
            p.at = p.at + off, p.at.y = lane + (base.y + (float)level * chipHigh - lane) * drop * drop;
            add(p);
        }
    };
    for (auto& [spot, s] : stacks)
        if (s.colour < 0) pile(spot, s);
    for (auto& f : air) {
        if (!f.away && f.wait > 0) continue;
        if (f.away && f.wait > 0 && std::any_of(air.begin(), air.end(), [&](const Flying& o) { return !o.away && o.wait <= 0 && o.spot == f.spot && o.level == f.level; })) continue;
        ChipPose p{f.kind, placeOf(f.spot), 0, 0, 1};
        P3 off = sway(f.spot, f.level, p.turn);
        p.at = p.at + off, p.at.y = (float)f.level * chipHigh;
        float t = f.clock / flightTime;
        if (!f.away) {
            p.at = flight(p.at, f.clock, f.lane, p.at.y, f.from);
            p.lean = 16 * (1 - ease(t / 0.8f)), p.turn += 240 * (1 - ease(t)), p.size = ease(t * 5);
        } else if (f.wait <= 0) p.at = flight(p.at, flightTime - f.clock, f.lane, p.at.y, f.from), p.size = 1 - ease((t - 0.8f) / 0.2f);
        add(p);
    }
    for (size_t k = 0; over && k < won.size(); k++) {
        float in = (clearTime - payFrom) / payTime, away = (clearTime - takeFrom) / takeTime;
        if (in <= 0) continue;
        P3 bank{made.clothLeft + 0.02f, 0, 0.405f}, rest{0.12f, 0, -0.372f};
        P3 base = mix(bank, rest, ease(in)) + P3{(float)k * 0.046f, 0.20f * std::sin(turnRound / 2 * std::clamp(in, 0.f, 1.f)), 0};
        base = base + P3{0, 0.12f * ease(away / 0.3f), -1.1f * ease((away - 0.25f) / 0.75f)};
        for (int i = 0; i < (int)won[k].chips.size(); i++) {
            ChipPose p{won[k].chips[(size_t)i], base, 0, 0, ease(in * 5) * (1 - ease((away - 0.8f) / 0.2f))};
            P3 off = sway(200 + (int)k, i, p.turn);
            p.at = p.at + off, p.at.y += (float)i * chipHigh;
            add(p);
        }
    }
    for (auto& [spot, s] : stacks)
        if (s.colour >= 0) pile(spot, s);
}
}
