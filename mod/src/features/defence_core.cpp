#include "defence_core.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace defence {
static constexpr const char* header = "defence1";
static constexpr float unseenTime = 60, guardStop = 25;

const Offer offers[gears] = {
    {"Alarm", "Warns a minute earlier and sounds a siren.", 1500},
    {"Reinforced door", "Raiders need much longer to get in.", 3500},
    {"Guard", "Walks around the place and fights raiders.", 1000},
    {"Camera", "See the doors on your phone.", 1200},
    {"Guard level", "Better weapons and vests for every guard here.", 2500},
};
static constexpr float training[gradeMost] = {0, 2500, 7000}, strength[gradeMost] = {150, 220, 320};
static constexpr int wages[gradeMost] = {200, 300, 450};
static int gradeIndex(int grade) { return std::clamp(grade, 1, gradeMost) - 1; }
int wageOf(int grade) { return wages[gradeIndex(grade)]; }
float healthOf(int grade) { return strength[gradeIndex(grade)]; }
float priceOf(const Site& site, Gear gear) { return gear == Gear::Training ? training[gradeIndex(site.grade + 1)] : gear < Gear::Count ? offers[(int)gear].price : 0; }
static std::string aDay(int grade) { return "$" + std::to_string(wageOf(grade)) + " a day each."; }
std::string aboutGuards(int grade) { return "Walk around the place and fight raiders. " + aDay(grade); }
std::string aboutTraining(int grade) {
    static const char* armed[gradeMost] = {"knives and light vests", "pistols and vests", "assault rifles and heavy vests"};
    int now = gradeIndex(grade);
    return now + 1 < gradeMost ? std::string("Next: ") + armed[now + 1] + ". " + aDay(now + 2) : std::string("They have ") + armed[now] + ".";
}
const unsigned palette[colours] = {0xD94B4B, 0xE08A3C, 0xD9C04B, 0x5DB85A, 0x4BB8B0, 0x4C8DD9, 0x9A6BD9, 0xD96BA8};

static unsigned mix(unsigned long long v) {
    v += 0x9E3779B97F4A7C15ull;
    v = (v ^ (v >> 30)) * 0xBF58476D1CE4E5B9ull;
    v = (v ^ (v >> 27)) * 0x94D049BB133111EBull;
    return (unsigned)(v ^ (v >> 31));
}
static unsigned draw(const State& s, unsigned salt) { return mix(((unsigned long long)s.seed << 32) | (unsigned)(s.next * 16 + (int)salt)); }

const Site* siteOf(const State& s, const std::string& code) {
    for (auto& site : s.sites)
        if (site.code == code) return &site;
    return nullptr;
}
Site* siteOf(State& s, const std::string& code) { return const_cast<Site*>(siteOf((const State&)s, code)); }
Site& place(State& s, const std::string& code) {
    if (Site* known = siteOf(s, code)) return *known;
    s.sites.push_back({});
    s.sites.back().code = code;
    return s.sites.back();
}

int strengthFor(int owned, float stock) { return std::clamp(1 + (owned >= 3) + (stock >= 15000), 1, 3); }

bool schedule(State& s, Often often, int minute, bool worth) {
    if (often == Often::Off || !worth) return s.due = -1, false;
    s.rest = std::min(s.rest, minute + 6 * dayMinutes);
    int least = often == Often::Rare ? 10 : 4, spread = often == Often::Rare ? 7 : 4;
    int latest = std::max(minute, s.rest) + (least + spread) * dayMinutes;
    if (s.due >= 0 && s.due <= latest) return false;
    s.due = std::max(minute, s.rest) + least * dayMinutes + (int)(draw(s, 1) % (unsigned)(spread * dayMinutes));
    return true;
}

bool dueNow(const State& s, Often often, int minute) { return often != Often::Off && !s.raid.active() && s.due >= 0 && minute >= s.due; }

float breakIn(const Site& site) { return 45 + (site.door ? 60.f : 0.f); }

Answer start(State& s, Often often, const std::string& code, int strength, int minute, int people) {
    if (often == Often::Off) return {false, "Raids are off"};
    if (s.raid.active()) return {false, "A raid is already on"};
    if (code.empty()) return {false, "No such property"};
    if (minute < s.rest) return {false, "Too soon after the last one"};
    const Site known = siteOf(s, code) ? *siteOf(s, code) : Site{};
    Raid r;
    r.strength = std::clamp(strength, 1, 3), r.people = people > 0 ? std::min(people, heist::crewMost) : heist::crewSize(r.strength, 0, false), r.luck = (int)(draw(s, 2) % 3);
    r.id = s.next++, r.site = code, r.stage = Stage::Warned, r.left = warnTime + (known.alarm ? 60 : 0);
    s.raid = r, s.due = -1;
    s.rest = minute + (often == Often::Rare ? 6 : 2) * dayMinutes;
    return {true, "Raid started"};
}

int power(const Site& site) { return (site.alarm ? 1 : 0) + (site.door ? 2 : 0) + (site.camera ? 1 : 0) + site.standing() * (1 + std::clamp(site.grade, 1, gradeMost)); }

static int lotsFor(int strength, int luck, const Site& site) {
    int gap = strength * 2 + luck - power(site);
    return std::clamp((gap + 1) / 2, 0, lotsMost);
}
int lotsAlone(const Raid& raid, const Site& site) { return lotsFor(raid.strength, raid.luck, site); }

const char* odds(const Site& site) {
    int worst = lotsFor(3, 2, site), usual = lotsFor(2, 1, site);
    return !worst ? "Holds any raid" : !usual ? "Holds most raids" : usual == 1 ? "Holds weak raids" : "Easy target";
}

static bool finish(State& s, End end, int lots) {
    const Raid r = s.raid;
    s.last = {r.id, r.site, end, r.live, end == End::Robbed ? std::clamp(lots, 0, lotsMost) : 0, end == End::Robbed ? r.lost : "", 0};
    if (end == End::Held) {
        s.held++, s.streak++, s.alone += !r.live;
        if (r.live) s.hardest = std::max(s.hardest, r.strength);
    }
    if (end == End::Robbed) s.robbed++, s.streak = 0;
    cancel(s);
    return true;
}

static bool settleAlone(State& s, const Site& site) {
    while (!s.bags.empty()) lostTo(s, s.bags.front().holder);
    int extra = std::max(0, lotsAlone(s.raid, site) - s.raid.planned);
    bool robbed = extra || !s.raid.lost.empty();
    finish(s, robbed ? End::Robbed : End::Held, s.raid.planned + extra);
    s.last.extra = extra;
    return true;
}

static bool stepLive(State& s, const Site& site, const Now& now, float dt) {
    using heist::How;
    using heist::Phase;
    Raid& r = s.raid;
    if (now.failed && s.bags.empty() && r.lost.empty()) return now.present ? finish(s, End::Spared, 0) : (r.live = false, false);
    r.phase = now.phase, r.standing = now.standing, r.bags = (int)s.bags.size(), r.planned = std::max(r.planned, now.planned);
    r.left = now.phase == Phase::Door ? now.door : 0;
    if (now.phase == Phase::Inside) r.inside += dt;
    if (now.how == How::Never) return finish(s, End::Spared, 0);
    if (now.failed || now.how == How::Beaten || now.how == How::Escaped || (r.clock += dt) > heist::longest + 60) return finish(s, r.lost.empty() ? End::Held : End::Robbed, r.planned);
    r.away = now.present || now.phase == Phase::Fleeing ? 0 : r.away + dt;
    return r.away > guardStop ? r.live = false, settleAlone(s, site) : false;
}

void cancel(State& s) {
    for (auto& g : s.bags) s.owed.push_back(g);
    s.bags.clear(), s.raid = {};
}
void carry(State& s, const Goods& goods) {
    if (goods.count > 0 && !goods.id.empty()) s.bags.push_back(goods);
}
bool dropped(State& s, int holder) {
    auto it = std::find_if(s.bags.begin(), s.bags.end(), [&](const Goods& g) { return g.holder == holder; });
    if (it == s.bags.end()) return false;
    s.owed.push_back(*it), s.bags.erase(it);
    return true;
}
bool lostTo(State& s, int holder) {
    auto it = std::find_if(s.bags.begin(), s.bags.end(), [&](const Goods& g) { return g.holder == holder; });
    if (it == s.bags.end()) return false;
    s.raid.lost += (s.raid.lost.empty() ? "" : ", ") + std::to_string(it->count) + " " + (it->name.empty() ? "product" : it->name);
    s.bags.erase(it);
    return true;
}
bool gaveBack(State& s, size_t index, int count) {
    if (index >= s.owed.size() || count < 1) return false;
    if ((s.owed[index].count -= count) < 1) s.owed.erase(s.owed.begin() + (std::ptrdiff_t)index);
    return true;
}

bool step(State& s, const Now& now, float dt) {
    Raid& r = s.raid;
    if (!r.active() || !now.calm || dt <= 0) return false;
    if (!now.able) return finish(s, End::Spared, 0);
    dt = std::min(dt, 1.f);
    const Site site = siteOf(s, r.site) ? *siteOf(s, r.site) : Site{};
    if (r.stage == Stage::Warned) {
        r.left -= dt;
        if (r.left > 0) return false;
        r.stage = Stage::Fight, r.live = now.present, r.left = now.present ? 0 : unseenTime;
        return false;
    }
    if (r.live) return stepLive(s, site, now, dt);
    if (now.present) return r.live = true, r.left = 0, false;
    r.left -= dt;
    return r.left <= 0 ? settleAlone(s, site) : false;
}

std::vector<Loss> losses(const std::vector<Stack>& stock, int lots, unsigned seed) {
    lots = std::clamp(lots, 0, lotsMost);
    double total = 0;
    std::vector<Stack> pool;
    for (auto& x : stock)
        if (x.count > 1 && x.worth > 0 && std::isfinite(x.worth)) pool.push_back(x);
    for (auto& x : stock)
        if (x.count > 0 && x.worth > 0 && std::isfinite(x.worth)) total += (double)x.worth * x.count;
    double room = std::min(total * shareMost, (double)worthMost) * lots / lotsMost;
    std::vector<Loss> out;
    for (unsigned turn = 0; !pool.empty() && (int)out.size() < lots; turn++) {
        size_t at = mix(((unsigned long long)seed << 32) | turn) % pool.size();
        Stack x = pool[at];
        pool.erase(pool.begin() + (std::ptrdiff_t)at);
        int count = (int)std::min<double>(x.count / 2, std::floor(room / x.worth));
        if (count < 1) continue;
        out.push_back({x.index, count});
        room -= (double)count * x.worth;
    }
    return out;
}

static int gearOf(const std::string& what) {
    static const char* names[gears] = {"alarm", "door", "guard", "camera", "training"};
    for (int i = 0; i < gears; i++)
        if (what == names[i]) return i;
    return -1;
}

Answer buy(State& s, const std::string& what, const std::string& code, float balance, int day) {
    int g = gearOf(what);
    if (g < 0 || code.empty()) return {false, "That is not for sale"};
    if (s.charge.number) return {false, "The last payment is still going through"};
    if (s.raid.active() && s.raid.site == code) return {false, "Not while a raid is on"};
    const Site site = siteOf(s, code) ? *siteOf(s, code) : Site{};
    bool has[gears] = {site.alarm, site.door, site.guards >= guardsMost, site.camera, site.grade >= gradeMost};
    if (has[g]) return {false, g == (int)Gear::Guard ? "No room for more guards" : g == (int)Gear::Training ? "They cannot get any better" : "Already there"};
    float price = priceOf(site, (Gear)g);
    if (g == (int)Gear::Training && !site.guards) return {false, "Hire a guard first"};
    if (!(balance >= price)) return {false, "Not enough money on the card"};
    s.charge = {s.bill++, day, what, code, price, balance};
    return {true, "Paid. It is being set up"};
}

std::string billOf(const Charge& c) { return "Property security #" + std::to_string(c.number); }

bool paid(State& s) {
    if (!s.charge.number) return false;
    Charge c = s.charge;
    s.charge = {};
    if (c.what == "wages") return s.paidDay = c.day, true;
    Site& site = place(s, c.site);
    int g = gearOf(c.what);
    if (g == (int)Gear::Alarm) site.alarm = true;
    if (g == (int)Gear::Door) site.door = true;
    if (g == (int)Gear::Camera) site.camera = true;
    if (g == (int)Gear::Guard) site.guards = std::min(guardsMost, site.guards + 1);
    if (g == (int)Gear::Training) site.grade = std::min(gradeMost, site.grade + 1);
    return true;
}

static void sendAway(State& s) {
    for (auto& site : s.sites) site.guards = site.down = 0;
}

void unpaid(State& s) {
    if (s.charge.what == "wages") sendAway(s), s.paidDay = s.charge.day;
    s.charge = {};
}

bool resolve(State& s, float balance, int day) {
    cancel(s);
    if (s.paidDay > day) s.paidDay = day;
    if (!s.charge.number) return false;
    if (s.charge.day <= day && balance <= s.charge.before - s.charge.price + 1) return paid(s);
    if (s.charge.what == "wages") return s.charge = {}, false;
    return unpaid(s), false;
}

static int guardsAll(const State& s) {
    int n = 0;
    for (auto& site : s.sites) n += site.guards;
    return n;
}

bool newDay(State& s, float balance, int day) {
    if (s.paidDay < 0 || !guardsAll(s)) return s.paidDay = day, false;
    if (day <= s.paidDay || s.charge.number) return false;
    for (auto& site : s.sites) site.down = 0;
    int bill = 0;
    for (auto& site : s.sites) bill += site.guards * wageOf(site.grade);
    float price = (float)bill;
    if (!(balance >= price)) return sendAway(s), s.paidDay = day, false;
    s.charge = {s.bill++, day, "wages", "", price, balance};
    return true;
}

void guardDown(State& s, const std::string& code) {
    if (Site* site = siteOf(s, code)) site->down = std::min(site->guards, site->down + 1);
}

bool dismiss(State& s, const std::string& code) {
    Site* site = siteOf(s, code);
    if (!site || !site->guards || (s.raid.active() && s.raid.site == code)) return false;
    site->guards--, site->down = std::min(site->down, site->guards);
    return true;
}

std::vector<Trophy> trophies(const State& s) {
    return {{"First stand", "Hold one raid", s.held >= 1},
            {"Not tonight", "Hold five raids", s.held >= 5},
            {"Untouched", "Hold three raids in a row", s.streak >= 3},
            {"Well prepared", "Hold a raid while you are away", s.alone >= 1},
            {"Big trouble", "Hold the strongest raid in person", s.hardest >= 3}};
}

static bool has(const std::vector<std::string>& all, const std::string& id) { return std::find(all.begin(), all.end(), id) != all.end(); }
bool isWall(const State& s, const std::string& shelf) { return has(s.walls, shelf); }
bool isTrophyShelf(const State& s, const std::string& shelf) { return has(s.shelves, shelf); }

bool mark(State& s, const std::string& shelf, bool wall) {
    if (shelf.size() != 32) return false;
    auto &mine = wall ? s.walls : s.shelves, &other = wall ? s.shelves : s.walls;
    std::erase(other, shelf);
    if (std::erase(mine, shelf)) return true;
    if (mine.size() >= 8) return false;
    mine.push_back(shelf);
    return true;
}

std::string cleanName(const std::string& name) {
    std::string out;
    for (unsigned char c : name)
        if (out.size() < 24 && (isalnum(c) || c == ' ' || c == '-' || c == '\'')) out += (char)c;
    while (!out.empty() && out.back() == ' ') out.pop_back();
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    return out;
}

static std::string clean(std::string s) {
    std::replace_if(s.begin(), s.end(), [](unsigned char c) { return c < 32 || c == ';' || c == '|'; }, ' ');
    return s.empty() ? "-" : s;
}
static std::string plain(const std::string& s) { return s == "-" ? "" : s; }

std::string pack(const State& s, bool sharing) {
    std::ostringstream out;
    out.precision(9);
    int due = s.raid.active() && !sharing ? -1 : s.due;
    out << header << ";head|" << s.seed << '|' << s.next << '|' << s.bill << '|' << due << '|' << s.rest << '|' << s.paidDay;
    out << ";count|" << s.held << '|' << s.alone << '|' << s.streak << '|' << s.hardest << '|' << s.robbed;
    out << ";crew|" << clean(cleanName(s.crew)) << '|' << s.colour;
    for (auto& x : s.sites) out << ";site|" << clean(x.code) << '|' << x.alarm << '|' << x.door << '|' << x.camera << '|' << x.safehouse << '|' << x.guards << '|' << x.down << '|' << x.grade;
    for (auto& x : s.walls) out << ";wall|" << x;
    for (auto& x : s.shelves) out << ";shelf|" << x;
    if (const Charge& c = s.charge; c.number) out << ";charge|" << c.number << '|' << c.day << '|' << c.what << '|' << clean(c.site) << '|' << c.price << '|' << c.before;
    if (!sharing)
        for (auto* pile : {&s.owed, &s.bags})
            for (auto& g : *pile) out << ";owed|" << clean(g.site) << '|' << clean(g.id) << '|' << clean(g.packaging) << '|' << g.quality << '|' << g.count << '|' << clean(g.name);
    if (const Result& r = s.last; r.id) out << ";last|" << r.id << '|' << clean(r.site) << '|' << (int)r.end << '|' << r.live << '|' << r.lots << '|' << clean(r.lost);
    if (const Raid& r = s.raid; sharing && r.active()) out << ";raid|" << r.id << '|' << clean(r.site) << '|' << (int)r.stage << '|' << r.strength << '|' << r.people << '|' << (int)std::ceil(r.left) << '|' << (int)r.inside << '|' << r.live << '|' << (int)r.phase << '|' << r.standing << '|' << r.bags << '|' << (int)r.x << '|' << (int)r.y << '|' << (int)r.z << '|' << clean(r.lost);
    return out.str();
}

static std::vector<std::string> split(const std::string& s, char by) {
    std::vector<std::string> out;
    std::istringstream in(s);
    for (std::string part; std::getline(in, part, by);) out.push_back(part);
    return out;
}

static bool readPart(const std::vector<std::string>& f, State& s) {
    auto n = [&](size_t i) { return i < f.size() ? std::atoi(f[i].c_str()) : 0; };
    auto x = [&](size_t i) { return i < f.size() ? (float)std::atof(f[i].c_str()) : 0; };
    if (f[0] == "head" && f.size() >= 7) {
        s.seed = (unsigned)std::strtoul(f[1].c_str(), nullptr, 10);
        s.next = std::max(1, n(2)), s.bill = std::max(1, n(3)), s.due = n(4), s.rest = n(5), s.paidDay = n(6);
        return true;
    }
    if (f[0] == "count" && f.size() >= 6) s.held = n(1), s.alone = n(2), s.streak = n(3), s.hardest = n(4), s.robbed = n(5);
    if (f[0] == "crew" && f.size() >= 3) s.crew = cleanName(plain(f[1])), s.colour = std::clamp(n(2), 0, colours - 1);
    if (f[0] == "site" && f.size() >= 8 && !plain(f[1]).empty() && s.sites.size() < 32) {
        int guards = std::clamp(n(6), 0, guardsMost);
        Site& site = place(s, f[1]);
        site.alarm = n(2), site.door = n(3), site.camera = n(4), site.safehouse = n(5), site.guards = guards, site.down = std::clamp(n(7), 0, guards), site.grade = std::clamp(n(8), 1, gradeMost);
    }
    if (f[0] == "wall" && f.size() >= 2 && f[1].size() == 32 && s.walls.size() < 8) s.walls.push_back(f[1]);
    if (f[0] == "shelf" && f.size() >= 2 && f[1].size() == 32 && s.shelves.size() < 8) s.shelves.push_back(f[1]);
    if (f[0] == "charge" && f.size() >= 7 && n(1) > 0) s.charge = {n(1), n(2), f[3], plain(f[4]), x(5), x(6)};
    if (f[0] == "owed" && f.size() >= 7 && !plain(f[2]).empty() && n(5) > 0 && s.owed.size() < 40) s.owed.push_back({plain(f[1]), f[2], plain(f[3]), plain(f[6]), n(4), n(5), -1});
    if (f[0] == "last" && f.size() >= 7) s.last = {n(1), plain(f[2]), (End)std::clamp(n(3), 0, 3), n(4) != 0, std::clamp(n(5), 0, lotsMost), plain(f[6]), 0};
    if (f[0] == "raid" && f.size() >= 9) {
        Raid& r = s.raid;
        r.id = n(1), r.site = plain(f[2]), r.stage = (Stage)std::clamp(n(3), 0, 2), r.strength = std::clamp(n(4), 1, 3), r.people = n(5), r.left = x(6), r.inside = x(7), r.live = n(8);
        r.phase = (heist::Phase)std::clamp(n(9), 0, (int)heist::Phase::Over), r.standing = n(10), r.bags = n(11), r.x = x(12), r.y = x(13), r.z = x(14), r.lost = f.size() > 15 ? plain(f[15]) : "";
    }
    return false;
}

bool unpack(const std::string& text, State& out) {
    auto parts = split(text, ';');
    if (parts.size() < 2 || parts[0] != header) return false;
    State s;
    bool known = false;
    for (size_t i = 1; i < parts.size(); i++)
        if (auto f = split(parts[i], '|'); !f.empty()) known |= readPart(f, s);
    if (known) out = std::move(s);
    return known;
}
}
