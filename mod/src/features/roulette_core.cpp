#include "roulette_core.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace roulette {
static uint64_t bit(int n) { return uint64_t(1) << n; }

bool red(int n) {
    if (n < 1 || n > 36) return false;
    bool odd = n % 2, flipped = (n >= 11 && n <= 18) || n >= 29;
    return odd != flipped;
}

static void outside(std::vector<Spot>& out) {
    for (int c = 0; c < 3; c++) {
        uint64_t m = 0;
        for (int n = 3 - c; n <= 36; n += 3) m |= bit(n);
        out.push_back({Kind::Column, m, 12.5f, (float)c + 0.5f});
    }
    for (int d = 0; d < 3; d++) out.push_back({Kind::Dozen, 0xFFFull << (1 + 12 * d), 2.f + 4 * (float)d, 3.4f});
    uint64_t low = 0, even = 0, reds = 0, all = 0;
    for (int n = 1; n <= 36; n++) {
        all |= bit(n);
        if (n <= 18) low |= bit(n);
        if (n % 2 == 0) even |= bit(n);
        if (red(n)) reds |= bit(n);
    }
    const std::pair<Kind, uint64_t> halves[] = {{Kind::Low, low}, {Kind::Even, even}, {Kind::Red, reds}, {Kind::Black, all & ~reds}, {Kind::Odd, all & ~even}, {Kind::High, all & ~low}};
    float x = 1;
    for (auto& [kind, m] : halves) out.push_back({kind, m, x, 4.2f}), x += 2;
}

static std::vector<Spot> build() {
    std::vector<Spot> out;
    out.push_back({Kind::Straight, bit(0), -0.5f, 1.5f});
    for (int n = 1; n <= 36; n++) out.push_back({Kind::Straight, bit(n), (float)((n - 1) / 3) + 0.5f, 2.5f - (float)((n - 1) % 3)});
    for (int n = 1; n <= 36; n++) {
        float x = (float)((n - 1) / 3), y = 2 - (float)((n - 1) % 3);
        if (n <= 33) out.push_back({Kind::Split, bit(n) | bit(n + 3), x + 1, y + 0.5f});
        if (n % 3) out.push_back({Kind::Split, bit(n) | bit(n + 1), x + 0.5f, y});
        if (n % 3 && n <= 32) out.push_back({Kind::Corner, bit(n) | bit(n + 1) | bit(n + 3) | bit(n + 4), x + 1, y});
        if (n % 3 == 1) out.push_back({Kind::Street, 7ull << n, x + 0.5f, 3});
        if (n % 3 == 1 && n <= 31) out.push_back({Kind::Line, 63ull << n, x + 1, 3});
    }
    for (int n = 1; n <= 3; n++) out.push_back({Kind::Split, bit(0) | bit(n), 0, 3.5f - (float)n});
    out.push_back({Kind::Street, bit(0) | bit(1) | bit(2), 0, 2});
    out.push_back({Kind::Street, bit(0) | bit(2) | bit(3), 0, 1});
    out.push_back({Kind::Corner, 15, 0, 3});
    outside(out);
    return out;
}
const std::vector<Spot>& spots() {
    static const std::vector<Spot>& all = *new std::vector<Spot>(build());
    return all;
}

static int nearest(float x, float y) {
    for (size_t i = 0; i < spots().size(); i++)
        if (std::fabs(spots()[i].x - x) < 0.01f && std::fabs(spots()[i].y - y) < 0.01f) return (int)i;
    return -1;
}

static float snap(float v, float edge, float low, float high) {
    float line = std::round(v);
    if (std::fabs(v - line) <= edge && line >= low && line <= high) return line;
    return std::floor(v) + 0.5f;
}

int spotAt(float x, float y) {
    if (x < -1 || x >= 13 || y < 0 || y >= 4.6f) return -1;
    if (y >= 3.18f) {
        if (x < 0 || x >= 12) return -1;
        return y < 3.8f ? nearest(2 + 4 * std::floor(x / 4), 3.4f) : nearest(1 + 2 * std::floor(x / 2), 4.2f);
    }
    if (x >= 12) return y < 3 ? nearest(12.5f, std::floor(y) + 0.5f) : -1;
    if (x < -0.2f) return y < 3 ? 0 : -1;
    return nearest(std::max(0.f, snap(x, 0.2f, 0, 11)), snap(std::min(y, 3.f), 0.2f, 1, 3));
}

int payout(Kind k) {
    static constexpr int pays[] = {35, 17, 11, 8, 5, 2, 2, 1, 1, 1, 1, 1, 1};
    return pays[(int)k];
}

std::string nameOf(int spot) {
    if (spot < 0 || spot >= (int)spots().size()) return "";
    const Spot& s = spots()[(size_t)spot];
    static const char* plain[] = {"", "", "", "", "", "", "", "Red", "Black", "Odd", "Even", "1 to 18", "19 to 36"};
    if (s.kind >= Kind::Red) return plain[(int)s.kind];
    if (s.kind == Kind::Dozen) return covers(s, 1) ? "1st 12" : covers(s, 13) ? "2nd 12" : "3rd 12";
    if (s.kind == Kind::Column) return covers(s, 1) ? "1st column" : covers(s, 2) ? "2nd column" : "3rd column";
    if (s.kind == Kind::Line) {
        int first = 1;
        while (!covers(s, first)) first++;
        return std::to_string(first) + " to " + std::to_string(first + 5);
    }
    std::string out;
    for (int n = 0; n < pockets; n++)
        if (covers(s, n)) out += (out.empty() ? "" : ", ") + std::to_string(n);
    return out;
}

int sum(const Slip& slip) {
    int all = 0;
    for (auto& c : slip) all += c.amount;
    return all;
}
int payOf(const Slip& slip, int number) {
    int all = 0;
    for (auto& c : slip) {
        const Spot& s = spots()[(size_t)c.spot];
        if (covers(s, number)) all += c.amount * (payout(s.kind) + 1);
    }
    return all;
}

static std::string dollars(int v) {
    std::string s = std::to_string(v);
    for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert((size_t)i, ",");
    return "$" + s;
}
static Answer tooMuch(const Limits& l) { return {false, 0, "The counter stops at " + dollars(l.most) + " a spin."}; }

Answer put(Table& t, const Limits& l, int spot, int amount) {
    if (t.round.on || spot < 0 || spot >= (int)spots().size()) return {};
    if (std::find(std::begin(l.chips), std::end(l.chips), amount) == std::end(l.chips)) return {};
    if (sum(t.slip) + amount > l.most) return tooMuch(l);
    auto it = std::find_if(t.slip.begin(), t.slip.end(), [&](const Chip& c) { return c.spot == spot; });
    if (it == t.slip.end()) t.slip.push_back({spot, amount});
    else it->amount += amount;
    return {true, 0, ""};
}
bool takeOff(Table& t, int spot, int amount) {
    if (t.round.on || amount <= 0) return false;
    auto it = std::find_if(t.slip.begin(), t.slip.end(), [&](const Chip& c) { return c.spot == spot; });
    if (it == t.slip.end()) return false;
    if ((it->amount -= amount) <= 0) t.slip.erase(it);
    return true;
}
void clear(Table& t) {
    if (!t.round.on) t.slip.clear();
}
Answer repeat(Table& t, const Limits&) {
    if (t.round.on || t.last.empty()) return {};
    t.slip = t.last;
    return {true, 0, ""};
}
Answer twice(Table& t, const Limits& l) {
    if (t.round.on || t.slip.empty()) return {};
    if (sum(t.slip) * 2 > l.most) return tooMuch(l);
    for (auto& c : t.slip) c.amount *= 2;
    return {true, 0, ""};
}

void Countdown::changed(int stake, const Limits& l, bool placed) {
    if (stake < l.least) return stop();
    if (!on) on = true, left = callTime;
    else if (placed) left = std::max(left, lastCall);
}
bool Countdown::step(float dt, bool held) {
    if (!on || held) return false;
    left -= std::clamp(dt, 0.f, 0.25f);
    if (left > 0) return false;
    stop();
    return true;
}
Answer change(Table& t, const Limits& l, Countdown& c, const std::string& verb, int spot, int amount) {
    Slip before = t.slip;
    Answer a{true, 0, ""};
    if (verb == "put" && spot >= 0) a = put(t, l, spot, amount);
    if (verb == "take" && spot >= 0) takeOff(t, spot, amount);
    if (verb == "clear") clear(t);
    if (verb == "repeat") a = repeat(t, l);
    if (verb == "double") a = twice(t, l);
    bool same = std::equal(before.begin(), before.end(), t.slip.begin(), t.slip.end(), [](const Chip& x, const Chip& y) { return x.spot == y.spot && x.amount == y.amount; });
    if (!same) c.changed(sum(t.slip), l, verb != "take" && verb != "clear");
    return a;
}

static uint64_t mix(uint64_t x) {
    x = (x ^ x >> 30) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ x >> 27) * 0x94D049BB133111EBull;
    return x ^ x >> 31;
}
int numberFrom(uint64_t seed) {
    constexpr uint64_t top = UINT64_MAX - UINT64_MAX % pockets;
    for (;;) {
        seed += 0x9E3779B97F4A7C15ull;
        uint64_t x = mix(seed);
        if (x < top) return int(x % pockets);
    }
}

Answer spin(Table& t, const Limits& l, float cash, uint64_t seed) {
    if (t.round.on) return {};
    int stake = sum(t.slip);
    if (!stake) return {false, 0, "Place a bet first."};
    if (stake < l.least) return {false, 0, "The least on this table is " + dollars(l.least) + " a spin."};
    if (stake > l.most) return tooMuch(l);
    if (!(cash >= (float)stake)) return {false, 0, "You do not have that much cash on you."};
    t.round = {true, numberFrom(seed), seed, t.slip};
    t.last = t.slip;
    t.slip.clear();
    return {true, stake, ""};
}

int settle(Table& t) {
    if (!t.round.on) return 0;
    int pay = payOf(t.round.bets, t.round.number);
    t.total = (int)std::clamp((long long)t.total + pay - sum(t.round.bets), -2000000000ll, 2000000000ll);
    t.history.insert(t.history.begin(), t.round.number);
    if (t.history.size() > 14) t.history.resize(14);
    t.round = {};
    return pay;
}
int takeOwed(Table& t) {
    int owed = t.owed;
    t.owed = 0;
    return owed;
}

std::string pack(const Table& t) {
    Table c = t;
    c.owed = (int)std::min(2000000000ll, (long long)settle(c) + c.owed);
    std::ostringstream s;
    s << "1 " << c.total << ' ' << c.owed << ' ' << c.history.size();
    for (int n : c.history) s << ' ' << n;
    return s.str();
}
bool unpack(const std::string& text, Table& out) {
    std::istringstream s(text);
    Table t;
    int version = 0;
    size_t count = 0;
    if (!(s >> version >> t.total >> t.owed >> count) || version != 1 || t.owed < 0 || t.owed > 2000000000 || count > 14) return false;
    for (int n; count && s >> n; count--) {
        if (n < 0 || n >= pockets) return false;
        t.history.push_back(n);
    }
    if (count) return false;
    out = t;
    return true;
}

bool openAt(int clock) { return clock >= 1600 || clock < 500; }
}
