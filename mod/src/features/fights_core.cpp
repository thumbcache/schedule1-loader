#include "fights_core.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace fights {
static const std::vector<Fighter>& people = *new std::vector<Fighter>{
    {"Pip", "Quick feet, soft hands", "First time? Mine too. Sort of.", true, 120, 7, 10, 40, 100, 9101},
    {"Marla", "Works days at the docks", "I have a shift at six. Let's be quick.", false, 170, 9, 14, 80, 190, 9102},
    {"Doyle", "Has never read a rule", "Keep your chin up, it's easier to find.", true, 220, 11, 19, 150, 350, 9103},
    {"Bruna", "Undefeated until last week", "Somebody has to pay for last week.", false, 270, 13, 25, 250, 580, 9104},
    {"Sledge", "Moves pianos on his own", "You can still walk away.", true, 330, 15, 32, 400, 900, 9105},
    {"The Hammer", "Champion for three years", "Everybody gets one try.", true, 400, 18, 42, 600, 1500, 9106},
};
const std::vector<Fighter>& ladder = people;

static int count() { return (int)ladder.size(); }
static bool known(int i) { return i >= 0 && i < count(); }
static std::string dollars(int n) { return "$" + std::to_string(n); }
static Answer no(const std::string& why) { return {false, why, 0}; }

bool Board::champion() const { return beaten >= count(); }

bool openAt(int clock) { return clock >= 1900 || clock < 300; }
int nightOf(int day, int clock) { return clock < 1200 ? day - 1 : day; }

static void draw(Board& b, const Dice& dice) {
    int a = std::min(int(dice() * count()), count() - 1), gap = 1 + std::min(int(dice() * 2), 1);
    int other = a + gap < count() ? a + gap : a - gap;
    if (dice() < 0.5f) std::swap(a, other);
    float x = (float)ladder[a].strength, y = (float)ladder[other].strength;
    b.card = {a, other, std::clamp(x * x / (x * x + y * y), 0.2f, 0.8f)};
}

bool newNight(Board& b, int night, const Dice& dice) {
    if (night <= b.night) return false;
    b.night = night, b.fought = b.betted = 0;
    draw(b, dice);
    return true;
}

int nextUp(const Board& b) { return std::min(b.beaten, count() - 1); }
bool allowed(const Board& b, int fighter) { return known(fighter) && fighter <= b.beaten; }

int prizeOf(const Board& b, int fighter) {
    if (!known(fighter)) return 0;
    const Fighter& f = ladder[fighter];
    return fighter < b.beaten ? f.fee + (f.prize - f.fee) / 3 : f.prize;
}
float ownOdds(const Board& b, int fighter) { return fighter < b.beaten ? 1.2f : 1.8f; }
int paysOn(int bet, float odds) { return (int)std::min(2000000000ll, (long long)bet * std::llround(odds * 100) / 100); }
float oddsOf(const Card& c, bool first) {
    float chance = first ? c.first : 1 - c.first;
    return std::floor(0.9f / chance * 20) / 20;
}

static std::string badBet(int bet, bool may) {
    if (!bet && may) return "";
    if (bet < leastBet) return "Bets start at " + dollars(leastBet) + ".";
    return bet > mostBet ? "Nobody here covers more than " + dollars(mostBet) + "." : "";
}

static Bout& open(Board& b, Kind kind, int stake, int bet) {
    b.bout = {};
    b.bout.id = b.next++, b.bout.kind = kind, b.bout.stake = stake, b.bout.bet = bet;
    return b.bout;
}

Answer enter(Board& b, int fighter, int bet, float cash, float health) {
    if (b.bout.id) return no("One bout at a time.");
    if (!allowed(b, fighter)) return no("Beat the others first.");
    if (b.fought >= boutsPerNight) return no("Three bouts a night. Come back tomorrow.");
    if (health < fitEnough) return no("Look at you. Come back when you can stand up straight.");
    if (auto bad = badBet(bet, true); !bad.empty()) return no(bad);
    int fee = ladder[fighter].fee;
    if (cash < fee + bet) return no("You need " + dollars(fee + bet) + " in cash.");
    Bout& o = open(b, Kind::Mine, fee, bet);
    o.a = fighter, o.b = -1, o.owed = prizeOf(b, fighter) + paysOn(bet, ownOdds(b, fighter));
    b.fought++;
    return {true, "You are up against " + std::string(ladder[fighter].name) + ".", fee + bet};
}

Answer wager(Board& b, bool first, int bet, float cash, const Dice& dice) {
    if (b.bout.id) return no("One bout at a time.");
    if (auto bad = badBet(bet, false); !bad.empty()) return no(bad);
    if (cash < bet) return no("You need " + dollars(bet) + " in cash.");
    Bout& o = open(b, Kind::Theirs, 0, bet);
    o.a = b.card.a, o.b = b.card.b, o.firstWins = dice() < b.card.first;
    o.owed = o.firstWins == first ? paysOn(bet, oddsOf(b.card, first)) : 0;
    b.betted++;
    return {true, dollars(bet) + " on " + ladder[first ? o.a : o.b].name + ".", bet};
}

static Settled mine(Board& b, const Bout& o, End how) {
    const char* name = ladder[o.a].name;
    if (how == End::Won) {
        bool first = o.a == b.beaten;
        b.won++;
        if (first) b.beaten++;
        std::string line = "+" + dollars(o.owed);
        if (first && b.champion()) line += ". You are the champion now";
        else if (first) line += ". Next up is " + std::string(ladder[nextUp(b)].name);
        return {o.owed, "You beat " + std::string(name), line};
    }
    b.lost++;
    if (how == End::Left) return {0, "You left the ring", name + std::string(" wins")};
    if (how == End::Foul) return {0, "That was a foul", "Fists only. The money stays here"};
    return {0, name + std::string(" wins"), "They carried you out"};
}

Settled settle(Board& b, End how, const Dice& dice) {
    Bout o = b.bout;
    b.bout = {};
    if (!o.id || how == End::None) return {};
    int back = o.stake + o.bet;
    Settled s;
    if (how == End::Void || how == End::Draw) {
        s = {back, how == End::Draw ? "No winner" : "The bout is off", "You get your " + dollars(back) + " back"};
        if (how == End::Void) (o.kind == Kind::Mine ? b.fought : b.betted)--;
    } else if (o.kind == Kind::Mine) s = mine(b, o, how);
    else {
        std::string winner = ladder[o.firstWins ? o.a : o.b].name;
        s = {o.owed, winner + " wins", o.owed ? "Your bet pays +" + dollars(o.owed) : "Your " + dollars(o.bet) + " is gone"};
    }
    if (o.kind == Kind::Theirs) draw(b, dice);
    b.made = (int)std::clamp((long long)b.made + s.pay - back, -2000000000ll, 2000000000ll);
    return s;
}

int takeBack(Board& b) {
    int back = b.refund;
    b.refund = 0;
    return back;
}

void begin(Ring& r, Kind kind) { r = {Stage::Corners, kind, 0, 0, 0}; }

static End over(Ring& r, End how) {
    r.stage = Stage::After, r.clock = 0;
    return how;
}

static End fighting(Ring& r, const Eye& e, float dt) {
    if (r.kind == Kind::Theirs) {
        if (e.aDown || e.bDown) return over(r, End::Won);
        return r.clock > longest ? over(r, End::Draw) : End::None;
    }
    if (e.killed || e.armed) return over(r, End::Foul);
    if (e.mineDown || e.health <= downAt) return over(r, End::Lost);
    if (e.aDown) return over(r, End::Won);
    r.outside = e.away > ringWide + 1 ? r.outside + dt : 0;
    if (r.outside > 4 || e.away > 25) return over(r, End::Left);
    return r.clock > longest ? over(r, End::Draw) : End::None;
}

End step(Ring& r, const Eye& e, float dt) {
    if (r.stage == Stage::Idle) return End::None;
    if (r.stage != Stage::After && e.broken) return over(r, End::Void);
    if (e.hold && r.stage != Stage::Fighting) return End::None;
    r.clock += dt;
    if (r.stage == Stage::Corners) {
        bool here = r.kind == Kind::Theirs || e.away <= ringWide;
        if (r.clock > hurryTime) return over(r, End::Void);
        if (e.ready && here && r.clock > 1.5f) r.stage = Stage::Count, r.clock = 0, r.count = 3;
        return End::None;
    }
    if (r.stage == Stage::Count) {
        r.count = 3 - (int)r.clock;
        if (r.clock >= 3) r.stage = Stage::Fighting, r.clock = 0, r.count = 0;
        return End::None;
    }
    if (r.stage == Stage::Fighting) return fighting(r, e, dt);
    if (r.clock > 5) r = {};
    return End::None;
}

std::string pack(const Board& b) {
    char text[200];
    const Bout& o = b.bout;
    int back = b.refund + (!o.id ? 0 : o.kind == Kind::Theirs ? o.owed : o.stake + o.bet);
    snprintf(text, sizeof text, "1 %d %d %d %d %d %d %d %d %d %d %.4f %d", b.next, b.night, b.beaten, b.fought, b.betted, b.won, b.lost, b.made, b.card.a, b.card.b, b.card.first, back);
    return text;
}

bool unpack(const std::string& text, Board& out) {
    std::istringstream s(text);
    Board b;
    int version = 0;
    if (!(s >> version >> b.next >> b.night >> b.beaten >> b.fought >> b.betted >> b.won >> b.lost >> b.made >> b.card.a >> b.card.b >> b.card.first >> b.refund) || version != 1) return false;
    if (!known(b.card.a) || !known(b.card.b) || b.card.a == b.card.b || !(b.card.first >= 0.2f && b.card.first <= 0.8f)) return false;
    if (b.next < 1 || b.beaten < 0 || b.beaten > count() || b.fought < 0 || b.betted < 0 || b.refund < 0 || b.refund > 2000000000) return false;
    out = b;
    return true;
}
}
