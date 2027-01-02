#include "gangs_core.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace gangs {
static constexpr float fullCrew = 12;
static constexpr int homeShare = 80, mostHeld = 6, forgetAfter = 72, restBetween = 16, robRest = 30;

static bool valid(int street) { return street >= 0 && street < (int)streets.size(); }
static float flat(Point a, Point b) { return std::hypot(a.x - b.x, a.z - b.z); }

Board::Board() : holds(streets.size()) {
    for (int g = 0; g < crews; g++) {
        Hold& h = holds[crewList[g].home];
        h.share[g + 1] = homeShare, h.owner = g + 1;
    }
}

int streetAt(Point at, float reach) {
    int best = -1;
    for (int s = 0; s < (int)streets.size(); s++)
        for (auto& p : streets[s].spots)
            if (float d = flat(at, p); d < reach && std::abs(at.y - p.y) < 12) reach = d, best = s;
    return best;
}

int ownerOf(const Board& b, int street) { return valid(street) ? b.holds[street].owner : -1; }
int heldBy(const Board& b, int side) { return (int)std::count_if(b.holds.begin(), b.holds.end(), [&](const Hold& h) { return h.owner == side; }); }
int payOf(int street) { return valid(street) ? regionPay[streets[street].region] : 0; }
int dailyPay(const Board& b) {
    int sum = 0;
    for (int s = 0; s < (int)streets.size(); s++) sum += b.holds[s].owner == 0 ? payOf(s) : 0;
    return sum;
}

float neutral(const Hold& h) {
    float sum = 0;
    for (float v : h.share) sum += v;
    return std::max(0.f, most - sum);
}

static bool adjacent(int a, int b) {
    for (auto& p : streets[a].spots)
        for (auto& q : streets[b].spots)
            if (flat(p, q) < 80) return true;
    return false;
}

void tell(Board& b, const std::string& title, const std::string& line) {
    b.news.push_back({b.next++, title, line});
    if (b.news.size() > 6) b.news.erase(b.news.begin());
}

std::string owned(const Board& b, int street) {
    int o = ownerOf(b, street);
    return o < 0 ? "Nobody" : o == 0 ? "You" : crewList[o - 1].name;
}

static void review(Board& b, int street) {
    Hold& h = b.holds[street];
    int before = h.owner, best = 0;
    for (int i = 1; i < sides; i++)
        if (h.share[i] > h.share[best]) best = i;
    if (h.share[best] >= takes) h.owner = best;
    else if (before >= 0 && h.share[before] < slips) h.owner = -1;
    if (h.owner == before) return;
    const std::string name = streets[street].name;
    if (h.owner == 0) {
        tell(b, name + " is yours", h.stolen && h.pot >= 1 ? "The money they took is back as well" : "Pays $" + std::to_string(payOf(street)) + " a day. Pick it up there");
        h.stolen = false, h.quiet = 0;
    } else if (before == 0) {
        h.stolen = h.pot >= 1;
        std::string lost = h.stolen ? " They have the $" + std::to_string((int)h.pot) + " that was waiting there" : "";
        tell(b, "You lost " + name, (h.owner > 0 ? std::string(crewList[h.owner - 1].name) + " hold it now." : std::string("Nobody holds it now.")) + lost);
    }
}

static void lower(float& value, float by, float floor) { value = std::max(std::min(value, floor), value - by); }

static void raise(Board& b, int street, int side, float amount, float cap) {
    Hold& h = b.holds[street];
    amount = std::min(amount, cap - h.share[side]);
    if (amount <= 0) return;
    float room = neutral(h), rest = amount - room, others = 0;
    for (int i = 0; i < sides; i++) others += i == side ? 0 : h.share[i];
    h.share[side] += amount;
    if (rest <= 0 || others <= 0) return;
    for (int i = 0; i < sides; i++)
        if (i != side) h.share[i] = std::max(0.f, h.share[i] - rest * h.share[i] / others);
}

static void fall(Board& b, int street, int side, float amount) {
    float& v = b.holds[street].share[side];
    v = std::max(0.f, v - amount);
}

static bool reachable(const Board& b, int gang, int street) {
    if (street == crewList[gang].home) return true;
    for (int s = 0; s < (int)streets.size(); s++)
        if (b.holds[s].owner == gang + 1 && adjacent(s, street)) return true;
    return false;
}

static void grow(Board& b, int gang, const Dice& dice) {
    Gang& g = b.gangs[gang];
    int street = std::min(int(dice() * streets.size()), (int)streets.size() - 1), owner = ownerOf(b, street);
    if (owner == 0 || !reachable(b, gang, street)) return;
    int held = heldBy(b, gang + 1);
    float room = owner == gang + 1 ? 1 : std::max(0.f, 1 - held / (float)mostHeld), power = g.men / fullCrew;
    if (owner > 0 && owner != gang + 1) {
        Gang& other = b.gangs[owner - 1];
        power *= g.men / std::max(1.f, g.men + other.men);
        if (street == crewList[owner - 1].home) power *= 0.4f;
        lower(g.men, 0.12f, 2), lower(other.men, 0.08f, 2);
    }
    raise(b, street, gang + 1, 4.5f * power * room, owner == gang + 1 ? 85.f : 70.f);
    review(b, street);
}

static void fade(Board& b, int street) {
    Hold& h = b.holds[street];
    h.quiet++;
    for (int i = 1; i < sides; i++)
        if (h.owner != i && street != crewList[i - 1].home) h.share[i] = std::max(0.f, h.share[i] - 0.12f);
        else if (h.owner == i && heldBy(b, i) > mostHeld) h.share[i] = std::max(0.f, h.share[i] - 0.5f);
    if (h.quiet > forgetAfter) h.owner == 0 ? lower(h.share[0], 0.25f, takes) : lower(h.share[0], 0.12f, 0);
    if (h.owner == 0 && !h.stolen) h.pot = std::min(h.pot + payOf(street) / 24.f, float(potDays * payOf(street)));
}

static void recover(Board& b, int gang) {
    Gang& g = b.gangs[gang];
    g.men = std::min(fullCrew, g.men + 0.12f);
    g.heat = std::max(0.f, g.heat - 0.7f);
    if (g.peace > 0) g.peace--;
    if (g.rest > 0) g.rest--;
    int home = crewList[gang].home;
    if (ownerOf(b, home) != 0) raise(b, home, gang + 1, 0.6f, 60), review(b, home);
}

bool peaceful(const Board& b, int gang) { return b.gangs[gang].peace > 0; }
bool ready(const World& w) { return w.playable && w.rate > 0 && w.rank >= 1 && w.hour >= 5 * 24; }
static bool quietNow(const World& w) { return !ready(w) || !w.awake || !w.free; }

static bool ongoing(const Board& b, Kind kind) {
    return std::any_of(b.incidents.begin(), b.incidents.end(), [&](const Incident& i) { return i.kind == kind; });
}

static bool lucky(float perDay, const Dice& dice) { return dice() < perDay / 16; }

static void challenge(Board& b, const World& w, const Dice& dice) {
    int mine = heldBy(b, 0);
    if (quietNow(w) || !mine || b.calm > 0 || ongoing(b, Kind::Challenge)) return;
    if (!lucky(std::min(1.1f, 0.5f + 0.12f * mine) * w.rate * (w.cartel ? 0.5f : 1), dice)) return;
    float best = 0;
    int gang = -1, street = -1;
    for (int s = 0; s < (int)streets.size(); s++) {
        if (ownerOf(b, s) != 0 || !w.open[streets[s].region]) continue;
        for (int g = 0; g < crews; g++) {
            const Gang& one = b.gangs[g];
            if (one.peace > 0 || one.rest > 0 || one.men < 4) continue;
            float want = dice() * (130 - b.holds[s].share[0]) * (0.5f + one.heat / 100) * (reachable(b, g, s) ? 2.f : 0.6f);
            if (want > best) best = want, gang = g, street = s;
        }
    }
    if (gang < 0) return;
    Incident i;
    i.id = b.next++, i.kind = Kind::Challenge, i.gang = gang, i.street = street, i.hours = 6;
    i.people = std::clamp(int(b.gangs[gang].men / 4) + (w.rank >= 4), 2, 4);
    b.incidents.push_back(i);
    b.calm = restBetween;
    tell(b, std::string(crewList[gang].name) + " want " + streets[street].name, "Be there within 6 hours or your hold slips");
}

static void overdue(Board& b, Incident i) {
    if (i.kind == Kind::Takeover) return tell(b, "You left it too long", crewList[i.gang].name + std::string(" still hold ") + streets[i.street].name);
    if (i.kind == Kind::Robbery) return tell(b, "Too late", crewList[i.gang].name + std::string(" got away with ") + lossText(i.loss));
    fall(b, i.street, 0, 20);
    raise(b, i.street, i.gang + 1, 20, most);
    tell(b, "You did not show up", "Your hold on " + std::string(streets[i.street].name) + " slipped");
    review(b, i.street);
}

static void countDown(Board& b) {
    std::vector<Incident> late;
    for (auto& i : b.incidents)
        if (!i.busy && --i.hours <= 0) late.push_back(i);
    std::erase_if(b.incidents, [](const Incident& i) { return i.hours <= 0; });
    for (auto& i : late) overdue(b, i);
}

static void hourly(Board& b, const World& w, const Dice& dice) {
    for (int g = 0; g < crews; g++) recover(b, g), grow(b, g, dice);
    for (int s = 0; s < (int)streets.size(); s++) fade(b, s);
    if (quietNow(w)) return;
    if (b.calm > 0) b.calm--;
    if (b.safe > 0) b.safe--;
    countDown(b);
    challenge(b, w, dice);
}

bool advance(Board& b, const World& w, const Dice& dice) {
    if (!ready(w)) return b.hour = w.hour, false;
    if (!b.begun) {
        b.begun = true, b.hour = w.hour, b.calm = 24, b.safe = 72;
        for (int day = 0; day < 10; day++)
            for (int h = 0; h < 24; h++)
                for (int g = 0; g < crews; g++) grow(b, g, dice);
        b.news.clear();
        tell(b, "Gangs are in town", "Three crews are carving up the streets. The Streets list shows who holds what");
        return true;
    }
    if (b.hour < 0 || w.hour < b.hour || w.hour - b.hour > 24 * 3) b.hour = w.hour;
    if (w.hour == b.hour) return false;
    World then = w;
    then.awake = w.awake && w.hour - b.hour <= 2;
    for (; b.hour < w.hour; b.hour++) hourly(b, then, dice);
    if (b.day != w.hour / 24)
        for (auto& h : b.holds) h.today = 0;
    b.day = w.hour / 24;
    return true;
}

int wantsRobbery(const Board& b, const World& w, const Dice& dice) {
    if (quietNow(w) || w.rank < 2 || b.safe > 0 || ongoing(b, Kind::Robbery)) return -1;
    if (!lucky(0.5f * w.rate * (w.cartel ? 0.5f : 1), dice)) return -1;
    std::vector<int> found;
    for (int s = 0; s < (int)streets.size(); s++) {
        int o = ownerOf(b, s), r = streets[s].region;
        if (o < 1 || !w.dealer[r] || !w.open[r] || b.gangs[o - 1].peace > 0 || b.gangs[o - 1].men < 3) continue;
        found.push_back(s);
    }
    if (found.empty()) return -1;
    int street = found[std::min(size_t(dice() * found.size()), found.size() - 1)], mine = 0;
    for (int s = 0; s < (int)streets.size(); s++) mine += streets[s].region == streets[street].region && ownerOf(b, s) == 0;
    return mine && dice() < 0.5f ? -1 : street;
}

bool robbed(Board& b, const World& w, int street, const Loss& loss) {
    int o = ownerOf(b, street);
    if (o < 1 || !loss.any()) return false;
    Incident i;
    i.id = b.next++, i.kind = Kind::Robbery, i.gang = o - 1, i.street = street, i.people = w.rank >= 4 ? 4 : 3, i.hours = 48, i.loss = loss;
    b.incidents.push_back(i);
    b.safe = robRest;
    tell(b, loss.name + " was robbed", std::string(crewList[o - 1].name) + " took " + lossText(loss) + " and are at " + streets[street].name);
    return true;
}

void deal(Board& b, int street, bool own) {
    if (!b.begun || !valid(street)) return;
    Hold& h = b.holds[street];
    h.quiet = 0;
    float amount = std::min(own ? 4.f : 2.f, 12.f - h.today);
    if (amount <= 0) return;
    h.today += (int)amount;
    if (h.owner > 0) provoke(b, h.owner - 1, own ? 7.f : 3.f);
    raise(b, street, 0, amount, h.owner > 0 ? unfought : most);
    review(b, street);
}

bool collect(Board& b, int street, uint64_t who) {
    if (!valid(street) || ownerOf(b, street) != 0 || b.holds[street].pot < potLeast) return false;
    int amount = (int)b.holds[street].pot;
    b.holds[street].pot -= amount;
    b.pays.push_back({b.next++, amount, who});
    if (b.pays.size() > 8) b.pays.erase(b.pays.begin());
    return true;
}

static constexpr float foothold = 15;
bool canTake(const Board& b, const bool* open, int street) {
    int o = ownerOf(b, street);
    if (!b.begun || o < 1 || !open[streets[street].region] || ongoing(b, Kind::Takeover) || peaceful(b, o - 1)) return false;
    for (auto& i : b.incidents)
        if (i.street == street) return false;
    if (b.holds[street].share[0] >= foothold) return true;
    for (int s = 0; s < (int)streets.size(); s++)
        if (ownerOf(b, s) == 0 && adjacent(s, street)) return true;
    return false;
}

bool takeOver(Board& b, const World& w, int street) {
    if (quietNow(w) || !canTake(b, w.open, street)) return false;
    Incident i;
    i.id = b.next++, i.kind = Kind::Takeover, i.gang = ownerOf(b, street) - 1, i.street = street, i.hours = 6;
    i.people = street == crewList[i.gang].home ? 4 : std::clamp(int(b.gangs[i.gang].men / 4) + 1, 2, 4);
    b.incidents.push_back(i);
    provoke(b, i.gang, 15);
    tell(b, "You are going for " + std::string(streets[street].name), std::string(crewList[i.gang].name) + " know. Beat them there within 6 hours");
    return true;
}

int priceOfPeace(const Board& b, int gang) { return 100 + 50 * heldBy(b, gang + 1) + 5 * int(b.gangs[gang].heat); }
void buyPeace(Board& b, int gang) {
    if (gang < 0 || gang >= crews) return;
    Gang& g = b.gangs[gang];
    g.peace = peaceHours, g.heat = std::max(0.f, g.heat - 30);
    std::erase_if(b.incidents, [&](const Incident& i) { return i.gang == gang && i.kind != Kind::Robbery && !i.busy; });
    tell(b, "Peace with " + std::string(crewList[gang].name), "They leave you and your dealers alone for two days");
}

void provoke(Board& b, int gang, float heat) {
    if (gang >= 0 && gang < crews) b.gangs[gang].heat = std::clamp(b.gangs[gang].heat + heat, 0.f, 100.f);
}

Incident* incidentOf(Board& b, int id) {
    for (auto& i : b.incidents)
        if (i.id == id) return &i;
    return nullptr;
}

static void winStreet(Board& b, int gang, int street) {
    fall(b, street, gang + 1, 30);
    raise(b, street, 0, 25, most);
    b.won++;
}

Loss settle(Board& b, int gang, int street, int incident, Result r, int down) {
    if (gang < 0 || gang >= crews || !valid(street)) return {};
    Incident was;
    if (Incident* i = incidentOf(b, incident)) was = *i;
    std::erase_if(b.incidents, [&](const Incident& i) { return incident && i.id == incident; });
    Gang& g = b.gangs[gang];
    lower(g.men, (float)down, 1);
    const std::string who = crewList[gang].name, place = streets[street].name;
    if (r == Result::Won) {
        g.rest = 36, g.heat = std::min(100.f, g.heat + 10);
        winStreet(b, gang, street);
        if (was.kind == Kind::Takeover && street != crewList[gang].home) fall(b, street, gang + 1, 30), raise(b, street, 0, std::max(0.f, 60 - b.holds[street].share[0]), most);
        std::string gain = was.loss.any() ? was.loss.name + " gets " + lossText(was.loss) + " back" : ownerOf(b, street) == 0 ? "Your hold is stronger" : "Your name counts for more there";
        tell(b, "You beat " + who + " at " + place, gain);
    } else if (was.id && was.kind == Kind::Challenge) {
        fall(b, street, 0, 20), raise(b, street, gang + 1, 20, most), b.lost++;
        tell(b, who + " won at " + place, "Your hold slipped. Deal there or win the next fight");
    } else if (was.id && was.kind == Kind::Takeover) {
        fall(b, street, 0, 8), b.lost++;
        g.heat = std::max(0.f, g.heat - 10);
        tell(b, r == Result::Lost ? who + " beat you at " + place : "You left " + place, "They still hold it. Try again when you are ready");
    } else if (was.id) {
        was.busy = false;
        b.incidents.push_back(was);
        tell(b, "They still have it", who + " are holding " + lossText(was.loss) + " at " + place);
    } else {
        if (r == Result::Lost) fall(b, street, 0, 10), b.lost++;
        g.heat = std::max(0.f, g.heat - 25);
        tell(b, r == Result::Lost ? who + " put you down" : "You got away", "They have cooled off a little");
    }
    review(b, street);
    return r == Result::Won ? was.loss : Loss{};
}

std::string lossText(const Loss& l) {
    int count = 0;
    for (auto& g : l.goods) count += g.count;
    std::string out = l.cash >= 1 ? "$" + std::to_string((int)l.cash) : "";
    if (count) out += (out.empty() ? "" : " and ") + std::to_string(count) + (count == 1 ? " package" : " packages");
    return out.empty() ? "nothing" : out;
}

std::string about(const Board&, const Incident& i) {
    std::string who = crewList[i.gang].name, place = streets[i.street].name;
    if (i.kind == Kind::Takeover) return "You are taking " + place + " from " + who;
    return i.kind == Kind::Challenge ? who + " are moving on " + place : who + " have " + lossText(i.loss) + " of " + i.loss.name + "'s at " + place;
}

static constexpr const char* mark = "gangs1";

static std::string clean(std::string s) {
    for (char& c : s)
        if (c == ';' || c == ',' || c == ':' || c == '|' || (unsigned char)c < 32) c = ' ';
    return s;
}
static std::vector<std::string> split(const std::string& text, char by) {
    std::vector<std::string> out(1);
    for (char c : text) c == by ? void(out.emplace_back()) : void(out.back() += c);
    return out;
}
static float number(const std::string& s, float lo, float hi) {
    float v = (float)std::atof(s.c_str());
    return std::isfinite(v) ? std::clamp(v, lo, hi) : lo;
}
static int whole(const std::string& s, int lo, int hi) { return (int)std::clamp<long long>(std::atoll(s.c_str()), lo, hi); }

static std::string packLoss(const Loss& l) {
    std::ostringstream o;
    o << clean(l.dealer) << ':' << clean(l.name) << ':' << (int)l.cash;
    for (auto& g : l.goods) o << ':' << clean(g.id) << ':' << clean(g.packaging) << ':' << g.quality << ':' << g.count;
    return o.str();
}
static Loss readLoss(const std::string& text) {
    auto f = split(text, ':');
    Loss l;
    if (f.size() < 3) return l;
    l.dealer = f[0], l.name = f[1], l.cash = number(f[2], 0, 100000);
    for (size_t i = 3; i + 3 < f.size() && l.goods.size() < 8; i += 4)
        if (int n = whole(f[i + 3], 0, 1000); n > 0 && !f[i].empty()) l.goods.push_back({f[i], f[i + 1], whole(f[i + 2], 0, 4), n});
    return l;
}

std::string pack(const Board& b) {
    std::ostringstream o;
    o << mark << ';' << b.next << ',' << b.hour << ',' << b.day << ',' << b.calm << ',' << b.safe << ',' << b.won << ',' << b.lost << ',' << b.begun << ';';
    for (auto& h : b.holds) {
        for (float v : h.share) o << std::lround(v * 10) << ',';
        o << h.owner << ',' << h.quiet << ',' << h.today << ',' << std::lround(h.pot * 10) << ',' << h.stolen << '|';
    }
    o << ';';
    for (auto& g : b.gangs) o << std::lround(g.men * 100) << ',' << std::lround(g.heat * 10) << ',' << g.peace << ',' << g.rest << '|';
    o << ';';
    for (auto& i : b.incidents) o << i.id << ',' << (int)i.kind << ',' << i.gang << ',' << i.street << ',' << i.people << ',' << i.hours << ',' << packLoss(i.loss) << '|';
    o << ';';
    for (auto& n : b.news) o << n.id << ',' << clean(n.title) << ',' << clean(n.line) << '|';
    o << ';';
    for (auto& p : b.pays) o << p.id << ',' << p.amount << ',' << p.who << '|';
    return o.str();
}

static void readHolds(const std::string& text, Board& b) {
    auto rows = split(text, '|');
    for (size_t s = 0; s < b.holds.size() && s < rows.size(); s++) {
        auto f = split(rows[s], ',');
        if (f.size() < sides + 5) continue;
        Hold h;
        float sum = 0;
        for (int i = 0; i < sides; i++) h.share[i] = number(f[i], 0, 1000) / 10, sum += h.share[i];
        for (float& v : h.share) v *= sum > most + 0.5f ? most / sum : 1;
        h.owner = whole(f[sides], -1, crews), h.quiet = whole(f[sides + 1], 0, 100000), h.today = whole(f[sides + 2], 0, 12);
        h.pot = number(f[sides + 3], 0, potDays * payOf((int)s) * 10.f) / 10, h.stolen = f[sides + 4] == "1";
        b.holds[s] = h;
    }
}

static void readGangs(const std::string& text, Board& b) {
    auto rows = split(text, '|');
    for (size_t i = 0; i < crews && i < rows.size(); i++)
        if (auto f = split(rows[i], ','); f.size() >= 4) b.gangs[i] = {number(f[0], 100, fullCrew * 100) / 100, number(f[1], 0, 1000) / 10, whole(f[2], 0, peaceHours), whole(f[3], 0, 36)};
}

static void readIncidents(const std::string& text, Board& b) {
    for (auto& row : split(text, '|')) {
        auto f = split(row, ',');
        if (f.size() < 7 || b.incidents.size() >= 3) continue;
        Incident i;
        i.id = whole(f[0], 0, 1 << 30), i.kind = Kind(whole(f[1], 0, 2)), i.gang = whole(f[2], 0, crews - 1);
        i.street = whole(f[3], 0, (int)streets.size() - 1), i.people = whole(f[4], 1, 4), i.hours = whole(f[5], 1, 48), i.loss = readLoss(f[6]);
        if (i.id) b.incidents.push_back(i);
    }
}

bool unpack(const std::string& text, Board& out) {
    auto f = split(text, ';');
    if (f.size() < 7 || f[0] != mark) return false;
    auto head = split(f[1], ',');
    if (head.size() < 8) return false;
    Board b;
    b.next = whole(head[0], 1, 1 << 30), b.hour = whole(head[1], -1, 1 << 30), b.day = whole(head[2], -1, 1 << 30), b.calm = whole(head[3], 0, 100), b.safe = whole(head[4], 0, 100);
    b.won = whole(head[5], 0, 1 << 30), b.lost = whole(head[6], 0, 1 << 30), b.begun = head[7] == "1";
    readHolds(f[2], b), readGangs(f[3], b), readIncidents(f[4], b);
    for (auto& row : split(f[5], '|'))
        if (auto n = split(row, ','); n.size() >= 3 && b.news.size() < 6) b.news.push_back({whole(n[0], 0, 1 << 30), n[1], n[2]});
    for (auto& row : split(f[6], '|'))
        if (auto p = split(row, ','); p.size() >= 3 && b.pays.size() < 8) b.pays.push_back({whole(p[0], 0, 1 << 30), whole(p[1], 0, 100000), std::strtoull(p[2].c_str(), nullptr, 10)});
    out = std::move(b);
    return true;
}
}
