#include "backroom_core.hpp"
#include <algorithm>
#include <cstdint>
#include <sstream>

namespace backroom {
bool openAt(int clock) { return clock >= 1800 || clock < 400; }
int nightOf(int day, int clock) { return clock < 1200 ? day - 1 : day; }

void newNight(Table& t, int night) {
    if (night <= t.night || t.hand.phase != Phase::None) return;
    t.night = night, t.hands = t.profit = 0;
}
bool invited(const Table& t, int rank) { return rank >= rankEnough || t.won >= wonEnough; }
void wonOutside(Table& t, float profit) {
    if (profit > 0 && profit < 2e9f) t.won = (int)std::min(1000000ll, t.won + (long long)profit);
}

static int cardAt(unsigned seed, int index) {
    uint64_t x = ((uint64_t)seed << 16) + (uint64_t)index + 0x9E3779B97F4A7C15ull * (uint64_t)(index + 1);
    x = (x ^ x >> 30) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ x >> 27) * 0x94D049BB133111EBull;
    return int((x ^ x >> 31) % 52);
}
static int draw(Hand& h) { return cardAt(h.seed, h.drawn++); }

int worth(const std::vector<int>& cards, bool* soft) {
    int sum = 0, aces = 0;
    for (int c : cards) {
        int rank = c % 13 + 1;
        sum += std::min(rank, 10), aces += rank == 1;
    }
    bool high = aces && sum <= 11;
    if (soft) *soft = high;
    return sum + (high ? 10 : 0);
}
static bool natural(const std::vector<int>& cards) { return cards.size() == 2 && worth(cards) == 21; }

Result resultOf(const Hand& h) {
    if (h.phase != Phase::Done) return Result::None;
    int me = worth(h.mine), them = worth(h.house);
    if (me > 21) return Result::Bust;
    if (natural(h.mine) != natural(h.house)) return natural(h.mine) ? Result::Natural : Result::Lose;
    if (them > 21 || me > them) return Result::Win;
    return me == them ? Result::Push : Result::Lose;
}

int payOf(const Hand& h) {
    Result r = resultOf(h);
    if (r == Result::Push) return h.staked;
    if (r == Result::Win) return h.staked + (int)((long long)h.staked * 95 / 100);
    return r == Result::Natural ? h.staked + (int)((long long)h.staked * 3 / 2 * 95 / 100) : 0;
}

const char* wordFor(Result r) {
    static const char* words[] = {"", "Blackjack", "You win", "Push", "The house wins", "Bust"};
    return words[(int)r];
}

static void finish(Hand& h) {
    h.phase = Phase::Done;
    if (worth(h.mine) > 21 || natural(h.mine)) return;
    while (worth(h.house) < 17) h.house.push_back(draw(h));
}

Answer deal(Table& t, int bet, float cash, unsigned seed) {
    if (t.hand.phase != Phase::None) return {};
    if (std::find(std::begin(bets), std::end(bets), bet) == std::end(bets)) return {false, 0, "Not a bet for this table."};
    if (cash < (float)bet) return {false, 0, "You do not have that much cash on you."};
    Hand& h = t.hand;
    h = {};
    h.seed = seed, h.bet = h.staked = bet, h.phase = Phase::Playing;
    for (int i = 0; i < 2; i++) h.mine.push_back(draw(h)), h.house.push_back(draw(h));
    t.hands++;
    if (natural(h.mine) || natural(h.house)) h.phase = Phase::Done;
    return {true, bet, ""};
}

bool hit(Table& t) {
    Hand& h = t.hand;
    if (h.phase != Phase::Playing) return false;
    h.mine.push_back(draw(h));
    if (worth(h.mine) >= 21) finish(h);
    return true;
}
bool stand(Table& t) {
    if (t.hand.phase != Phase::Playing) return false;
    finish(t.hand);
    return true;
}
bool canDouble(const Table& t) { return t.hand.phase == Phase::Playing && t.hand.mine.size() == 2; }
Answer twice(Table& t, float cash) {
    Hand& h = t.hand;
    if (!canDouble(t)) return {};
    if (cash < (float)h.bet) return {false, 0, "You do not have that much cash on you."};
    h.staked += h.bet;
    h.mine.push_back(draw(h));
    finish(h);
    return {true, h.bet, ""};
}

int settle(Table& t) {
    if (t.hand.phase != Phase::Done) return 0;
    int pay = payOf(t.hand), gain = pay - t.hand.staked;
    auto within = [](long long v) { return (int)std::clamp(v, -2000000000ll, 2000000000ll); };
    t.profit = within((long long)t.profit + gain), t.total = within((long long)t.total + gain);
    t.hand = {};
    return pay;
}
int takeOwed(Table& t) {
    int owed = t.owed;
    t.owed = 0;
    return owed;
}

std::string pack(const Table& t) {
    Table c = t;
    stand(c);
    c.owed = (int)std::min(2000000000ll, (long long)settle(c) + c.owed);
    std::ostringstream s;
    s << "1 " << c.night << ' ' << c.hands << ' ' << c.profit << ' ' << c.total << ' ' << c.won << ' ' << c.owed;
    return s.str();
}
bool unpack(const std::string& text, Table& out) {
    std::istringstream s(text);
    Table t;
    int version = 0;
    if (!(s >> version >> t.night >> t.hands >> t.profit >> t.total >> t.won >> t.owed) || version != 1) return false;
    if (t.hands < 0 || t.won < 0 || t.owed < 0 || t.owed > 2000000000) return false;
    out = t;
    return true;
}
}
