#include "bankjob_core.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace bankjob {
const Hand hands[4] = {{Hacker, "Static", "slows the alarm down and opens keypads twice as fast", 4000}, {Cracker, "Gloves", "opens the vault for you", 6000}, {Muscle, "Brick", "takes care of the guards", 5000}, {Driver, "Wheels", "waits outside with a car", 3000}};

static unsigned mix(unsigned v) { return v ^= v >> 16, v *= 0x45d9f3bu, v ^= v >> 16, v *= 0x45d9f3bu, v ^ v >> 16; }
bool indoors(P in) { return std::fabs(in.x) < 5.4f && std::fabs(in.z) < 5.4f && in.y > -0.5f && in.y < 5.3f; }
bool rested(const State& s, int day) { return day - s.day >= rest; }
int costOf(unsigned crew) {
    int all = 0;
    for (auto& h : hands)
        if (crew & h.who) all += h.price;
    return all;
}
bool hire(State& s, int which, int day) {
    if (which < 0 || which > 3 || s.phase != Phase::Idle || !rested(s, day) || (s.crew & hands[which].who)) return false;
    return s.crew |= hands[which].who, true;
}

static bool begin(State& s, const Seen& e) {
    if (s.phase == Phase::Live || s.phase == Phase::Hot) return true;
    if (!rested(s, e.day)) return false;
    unsigned crew = s.crew;
    s = {}, s.crew = crew, s.phase = Phase::Live, s.day = e.day, s.luck = mix((unsigned)e.day * 7919u + 13) % 100000;
    s.piles = (1u << piles) - 1, s.boxes = (1u << boxes) - 1;
    s.alarm = (e.open ? 25.f : 50.f) + (crew & Hacker ? 45.f : 0);
    return true;
}

bool act(State& s, uint64_t who, const std::string& line, const Seen& e) {
    std::istringstream in(line);
    std::string verb;
    int n = -1;
    in >> verb >> n;
    if (verb == "start") return begin(s, e);
    if (verb == "gate") return begin(s, e) && !s.gate && (s.gate = true);
    if (s.phase != Phase::Live && s.phase != Phase::Hot) return false;
    if (verb == "slip") return s.alarm > 0 && (s.alarm = std::max(0.5f, s.alarm - 10), true);
    if (verb == "vault") return s.gate && !s.vault && (s.vault = true);
    if (verb == "crack") return s.gate && !s.vault && s.crack < 0 && (s.crew & Cracker) && (s.crack = 40, true);
    if (verb == "pile") {
        if (n < 0 || n >= piles || !(s.piles >> n & 1) || !(n < 2 ? s.gate : s.vault)) return false;
        return s.piles &= ~(1u << n), s.owner[n] = who, true;
    }
    if (verb == "box") {
        if (n < 0 || n >= boxes || !(s.boxes >> n & 1) || !s.vault) return false;
        return s.boxes &= ~(1u << n), s.owner[piles + n] = who, true;
    }
    return false;
}

Happened step(State& s, const Seen& e, float dt) {
    if (s.phase == Phase::Spent && rested(s, e.day)) {
        int day = s.day;
        s = {}, s.day = day;
    }
    if (s.phase != Phase::Live && s.phase != Phase::Hot) return Happened::Nothing;
    s.empty = e.near ? 0 : s.empty + dt;
    if (s.empty > 25) return s.phase = Phase::Spent, s.crew = 0, s.alarm = s.crack = -1, Happened::Over;
    if (s.crack >= 0 && (s.crack -= dt) < 0) return s.crack = -1, s.vault = true, Happened::VaultOpen;
    if (s.phase == Phase::Live && (s.alarm -= dt) <= 0) return s.alarm = -1, s.phase = Phase::Hot, Happened::Called;
    return Happened::Nothing;
}

int worth(const State& s, int loot) {
    unsigned roll = mix(s.luck * 31 + (unsigned)loot * 101 + 7);
    int all = loot < piles ? 3500 + (int)(roll % 31) * 100 : 400 + (int)(roll % 29) * 100, share = 10;
    for (auto& h : hands) share -= s.crew & h.who ? 1 : 0;
    return all * share / 10;
}
uint64_t mine(const State& s, uint64_t me, uint64_t had) {
    uint64_t got = 0;
    for (int i = 0; i < piles + boxes; i++) {
        bool there = i < piles ? s.piles >> i & 1 : s.boxes >> (i - piles) & 1;
        if (me && s.owner[i] == me && !there && !(had >> i & 1)) got |= uint64_t(1) << i;
    }
    return got;
}

P pileAt(int i) {
    if (i < 2) return {2.55f, i ? 0.51f : 0.17f, 3.0f};
    if (i < 5) return {-4.52f, 0.17f + 0.34f * (float)(i - 2), 4.72f};
    return {(i - 5) % 2 ? -2.45f : -3.45f, 0.32f + 0.5f * (float)((i - 5) / 2), 5.12f};
}
static void boxSlot(const State& s, int i, int& wall, int& row, int& place) {
    wall = i % 2, row = 2 + i / 2;
    place = (int)(mix(s.luck + (unsigned)i * 57) % 9);
    bool open = wall ? (row == 7 && place == 3) || (row == 2 && place == 5) : (row == 4 && place == 2) || (row == 6 && place == 4);
    if (open) place = (place + 1) % 9;
}
P boxAt(const State& s, int i) {
    static constexpr float rows[] = {0.36f, 0.77f, 1.11f, 1.41f, 1.66f, 1.87f, 2.04f, 2.21f};
    int wall, row, place;
    boxSlot(s, i, wall, row, place);
    return wall ? P{-4.758f + 0.343f * (float)place, rows[row], 2.86f} : P{-4.97f, rows[row], 5.137f - 0.306f * (float)place};
}
float boxYaw(const State&, int i) { return i % 2 ? 0.f : 90.f; }

std::string pack(const State& s) {
    std::ostringstream out;
    out << "1 " << (int)s.phase << ' ' << s.day << ' ' << s.crew << ' ' << s.luck << ' ' << s.piles << ' ' << s.boxes << ' ' << s.gate << ' ' << s.vault << ' ' << (int)std::ceil(s.alarm) << ' ' << (int)std::ceil(s.crack);
    for (int i = 0; i < piles + boxes; i++)
        if (s.owner[i]) out << ' ' << i << ':' << s.owner[i];
    return out.str();
}
bool read(const std::string& text, State& out) {
    std::istringstream in(text);
    State s;
    int version = 0, phase = 0, alarm = 0, crack = 0;
    if (!(in >> version >> phase >> s.day >> s.crew >> s.luck >> s.piles >> s.boxes >> s.gate >> s.vault >> alarm >> crack) || version != 1 || phase < 0 || phase > 3 || s.crew > 15 || s.piles >> piles || s.boxes >> boxes) return false;
    s.phase = (Phase)phase, s.alarm = (float)alarm, s.crack = (float)crack;
    for (std::string one; in >> one;) {
        int i = -1;
        unsigned long long who = 0;
        if (sscanf(one.c_str(), "%d:%llu", &i, &who) != 2 || i < 0 || i >= piles + boxes) return false;
        s.owner[i] = who;
    }
    return out = s, true;
}
}
