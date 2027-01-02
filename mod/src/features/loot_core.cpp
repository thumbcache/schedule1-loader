#include "loot_core.hpp"
#include "insides_core.hpp"
#include "touch_core.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace robbery::loot {
static constexpr float carReach = 4.2f, doorReach = 2.2f, awayReach = 45, calmTime = 5;

static bool past(const std::map<int, int>& days, int key, int day, int rest) {
    auto it = days.find(key);
    return it == days.end() || day - it->second >= rest || day < it->second;
}
bool carRested(const Ledger& l, int key, int day) { return past(l.cars, key, day, carRest); }
bool homeRested(const Ledger& l, int key, int day) { return past(l.homes, key, day, homeRest); }
bool lotRested(const Ledger& l, int day) { return day - l.lot >= lotRest || day < l.lot; }
int carsLeft(const Ledger& l, int day) { return l.day == day ? std::max(0, carsADay - l.carsToday) : carsADay; }
int homesLeft(const Ledger& l, int day) { return l.day == day ? std::max(0, homesADay - l.homesToday) : homesADay; }

int carKey(const std::string& name) {
    uint32_t sum = 2166136261u;
    for (unsigned char c : name) sum = (sum ^ c) * 16777619u;
    return carKeys | (int)(sum & 0xffffff);
}

int pickCar(int roll) {
    for (int i = 0; i < (int)lot.size(); i++)
        if ((roll -= lot[i].share) < 0) return i;
    return 0;
}

const Search* running(const Ledger& l, Target kind, int key) {
    for (auto& s : l.running)
        if (s.kind == kind && s.key == key && !s.away) return &s;
    return nullptr;
}
static Search* find(Ledger& l, Target kind, int key) { return const_cast<Search*>(running(l, kind, key)); }

const Search* mine(const Ledger& l, Spot at, uint64_t who) {
    for (auto& s : l.running)
        if (s.away ? s.crew.count(who) || s.crew.empty() : within(s.at, at, 12)) return &s;
    return nullptr;
}

static const Place* placeOf(const World& w, Target kind, int key) {
    for (auto& p : w.places)
        if (p.kind == kind && p.key == key) return &p;
    return nullptr;
}

static bool daylight(int minute) { return minute >= 6 * 60 && minute < 20 * 60; }

static Offer offerCar(const Ledger& l, const Place& p, bool tools) {
    if (p.driver || !p.slow || !p.touch) return {};
    const Search* now = running(l, Target::Car, p.key);
    bool door = p.touch & touch::AtDoor, boot = p.touch & touch::AtBoot;
    if (p.seated) return door ? Offer{"Open the glovebox", "glove", p.key} : Offer{};
    if (boot && (!door || (p.side <= 0 && now && !(now->left & Shut)))) return now || tools ? Offer{"Open the trunk", "trunk", p.key} : Offer{"Locked: get a tool or open the driver's door", "", p.key};
    if (!now || now->left & Shut) {
        if (p.side <= 0) return {tools ? "Lever the door open" : "Force the door", tools ? "carpry" : "carforce", p.key};
        if (!p.open) return {"The driver's door is on the other side", "", p.key};
    }
    return p.side > 0 ? Offer{"Open the glovebox", "glove", p.key} : Offer{};
}

static Offer offerHome(const Ledger& l, const World& w, const Place& p, bool tools, bool crouched) {
    const Search* now = running(l, Target::Home, p.key);
    if (now) return now->left && insides::roomOf(p.key) < 0 ? Offer{"Search the rooms", "search", p.key} : Offer{};
    if (!homeRested(l, p.key, w.day) || !homesLeft(l, w.day)) return {};
    if (p.reach == ReachNow && p.open) return {"Reach in and unlock", "unlatch", p.key};
    if (!crouched) return tools ? Offer{"Crouch to work on this door", "", p.key} : Offer{};
    std::string text = tools ? "Pick the lock" : "Kick the door in";
    return {text, tools ? "pick" : "kick", p.key};
}

Offer offer(const Board& b, const World& w, Spot me, bool tools, bool crouched, int picks) {
    for (auto& p : w.places) {
        bool car = p.kind == Target::Car;
        if (!(car ? w.cars : w.homes) || !within(me, p.at, car ? carReach : doorReach)) continue;
        Offer o = car ? offerCar(b.loot, p, tools) : offerHome(b.loot, w, p, picks < 0 ? tools : picks > 0, crouched);
        if (!o.text.empty()) return o;
    }
    return {};
}

int homeAhead(Spot me) {
    int best = -1;
    float least = 3;
    for (int i = 0; i < (int)homes.size(); i++) {
        float away = std::hypot(homes[i].door.x - me.x, homes[i].door.z - me.z);
        if (std::fabs(homes[i].door.y - me.y) < 2.5f && away < least) least = away, best = i;
    }
    return best;
}

bool burglar(const Stance& s) { return s.crouched || s.busy || (s.picks && (s.night || s.toolInHand)); }

int hushedHome(const Ledger& l, Spot me, int day, const Stance& s, int offered) {
    int home = homeAhead(me);
    if (home < 0) return -1;
    auto done = l.homes.find(home);
    bool forced = running(l, Target::Home, home) || (done != l.homes.end() && done->second == day);
    return burglar(s) || forced || offered == home ? home : -1;
}

bool knows(const std::string& verb) { return holdOf(verb) > 0; }
float holdOf(const std::string& verb) {
    static const std::map<std::string, float> times = {{"carforce", 4.5f}, {"carpry", 2.5f}, {"glove", 2.5f}, {"trunk", 3.5f}, {"pick", 4.5f}, {"kick", 2.5f}, {"unlatch", 2.8f}, {"search", 4}, {"take", 2.5f}};
    auto it = times.find(verb);
    return it == times.end() ? 0 : it->second;
}

Found holds(int key, int day, int part) {
    uint32_t h = 2166136261u;
    for (uint32_t v : {(uint32_t)key, (uint32_t)day, (uint32_t)part})
        for (int i = 0; i < 4; i++) h = (h ^ (v >> i * 8 & 255)) * 16777619u;
    h ^= h >> 15, h *= 2246822519u, h ^= h >> 13;
    int roll = int(h % 100);
    if (part == Glovebox) return roll < 65 ? Found::Cash : roll < 80 ? Found::Nothing : Found::Goods;
    return roll < 35 ? Found::Cash : roll < 80 ? Found::Goods : Found::Nothing;
}

Found lies(const Ledger& l, int key, int day, int part) {
    const Search* now = running(l, Target::Car, key);
    bool full = now ? !(now->left & Bare) && now->left & part : carRested(l, key, day) && carsLeft(l, day);
    return full ? holds(key, day, part) : Found::Nothing;
}

bool byHand(const std::string& verb) { return verb == "carforce" || verb == "carpry" || verb == "glove" || verb == "trunk"; }
Line pullLine(const std::string& verb, float share) {
    if (verb == "glove") return {"Open the glovebox: mouse down"};
    if (verb == "trunk") return {"Open the trunk: mouse up"};
    if (verb == "carpry") return {share < 0.4f ? "Work the bar in: mouse left and right" : "Lean on the bar: mouse left and right"};
    return {share < 0.4f ? "Pull the handle: mouse down, then up" : "It gives: keep pulling, mouse down and up"};
}

static float tug(float& last, float way) {
    constexpr float stroke = 260;
    if (way == 0) return 0;
    bool turned = last != 0 && (way > 0) != (last > 0);
    last = turned || last == 0 ? way : last + way;
    return std::fabs(last) < stroke ? std::fabs(way) : 0;
}

void pull(Pull& p, const std::string& verb, float x, float y, float dt) {
    constexpr float travel = 900;
    if (!byHand(verb) || dt <= 0) return;
    bool lid = verb == "glove" || verb == "trunk", bar = verb == "carpry";
    float along = bar ? x : y, across = bar ? y : x;
    float work = lid ? verb == "glove" ? -y : y : std::fabs(along) > std::fabs(across) * 0.5f ? tug(p.last, along) : 0;
    float lean = std::clamp((bar ? x : -y) / 220, -dt * 9, dt * 9);
    p.lean = std::clamp(p.lean + lean, 0.f, 1.f);
    float fastest = dt / (holdOf(verb) * 0.45f);
    p.share = std::clamp(p.share + std::clamp(work / travel, lid ? -fastest : 0.f, fastest), 0.f, 1.f);
}

static void count(Ledger& l, Target kind, int day) {
    if (l.day != day) l.day = day, l.carsToday = l.homesToday = 0;
    (kind == Target::Car ? l.carsToday : l.homesToday)++;
}

static int between(int least, int most, const Deed& d) { return (least + d.dice(most - least + 1)) / 5 * 5; }

static Search& begin(Board& b, const Place& p, uint64_t who, const World& w, bool full = true) {
    Search s;
    s.id = b.next++, s.kind = p.kind, s.key = p.key, s.at = p.at, s.wealth = p.wealth, s.someone = p.someone;
    s.left = p.kind == Target::Car ? full ? Parts : Parts | Bare : searches;
    s.crew.insert(who);
    s.seen = w.witness && w.witness(p.at);
    if (full) (p.kind == Target::Car ? b.loot.cars : b.loot.homes)[p.key] = w.day, count(b.loot, p.kind, w.day);
    b.loot.running.push_back(s);
    return b.loot.running.back();
}

struct Force { int chance; float time; bool shut; };
static Search* openCar(Board& b, const World& w, const Person& p, const Place& car, const Force& how, const Deed& d) {
    if (car.driver || !car.slow) return nullptr;
    Search& s = begin(b, car, p.who, w, carRested(b.loot, car.key, w.day) && carsLeft(b.loot, w.day));
    if (how.shut) s.left |= Shut;
    if (d.dice(100) < how.chance) s.alarm = how.time, s.loud = true;
    else if (s.seen && !car.seated) s.alarm = 12;
    return &s;
}

static bool forceDoor(Board& b, const World& w, const Person& p, Search* s, const Place& car, bool bar, const Deed& d) {
    Force how{bar ? 25 : 60, bar ? 18.f : 12.f, false};
    if (!s) return openCar(b, w, p, car, how, d);
    if (!(s->left & Shut)) return false;
    s->left &= ~Shut;
    if (s->alarm < 0 && !s->called && d.dice(100) < how.chance) s->alarm = how.time, s->loud = true;
    return true;
}

static bool carStep(Board& b, const World& w, const Person& p, const std::string& verb, const Place& car, const Deed& d) {
    if (!w.cars || !within(p.at, car.at, carReach)) return false;
    Search* s = find(b.loot, Target::Car, car.key);
    if (car.seated && (verb != "glove" || !car.slow)) return false;
    if (verb == "carforce" || verb == "carpry") return forceDoor(b, w, p, s, car, verb == "carpry", d);
    int part = verb == "glove" ? Glovebox : Trunk;
    if (!s && part == Glovebox && car.open) s = openCar(b, w, p, car, {car.seated ? 0 : 60, 12, true}, d);
    if (!s && part == Trunk) s = openCar(b, w, p, car, {20, 18, true}, d);
    if (!s || !(s->left & part)) return false;
    Found in = lies(b.loot, car.key, w.day, part);
    bool cash = in == Found::Cash, goods = in == Found::Goods;
    if (cash && !d.give(part == Glovebox ? between(15, 70, d) : between(20, 90, d), p.at, p.who)) return false;
    if (goods && !d.goods(-1, p.at)) return false;
    s->left &= ~part, s->found += cash || goods;
    return true;
}

static void wake(Search& s, const Deed& d) {
    s.woken = true, s.left = 0;
    s.alarm = s.alarm < 0 ? 6 : std::min(s.alarm, 6.f);
    d.note(s.someone ? "Somebody is awake. Get out!" : "Somebody is coming home. Get out!");
}

static bool enterHome(Board& b, const World& w, const Person& p, bool kick, const Place& home, const Deed& d) {
    if (find(b.loot, Target::Home, home.key) || !homeRested(b.loot, home.key, w.day) || !homesLeft(b.loot, w.day)) return false;
    Search& s = begin(b, home, p.who, w);
    s.loud = kick;
    if (kick && s.someone) wake(s, d);
    else if (kick && d.dice(100) < (daylight(w.minute) ? 45 : 30)) s.alarm = 20;
    else if (s.seen) s.alarm = 15;
    if (!s.woken) d.note(s.someone ? "Somebody is asleep in here. Be quick." : "Nobody is home.");
    return true;
}

static bool searchHome(Search& s, const World& w, const Person& p, const Deed& d) {
    if (s.left <= 0 || insides::roomOf(s.key) >= 0) return false;
    int risk = 5 + 8 * s.found + (s.someone ? 18 : 0) + (s.loud ? 8 : 0) + (daylight(w.minute) ? 8 : 0);
    if (d.dice(100) < risk) return wake(s, d), true;
    if (!d.give(std::max(5, between(20, 55, d) * s.wealth / 10 / 5 * 5), p.at, p.who)) return false;
    if (d.dice(100) < 45) s.bag += between(30, 90, d) * s.wealth / 10 / 5 * 5;
    if (d.dice(100) < 20) d.goods(-1, p.at);
    s.found++;
    if (!--s.left) d.note("Nothing else worth taking.");
    return true;
}

static bool take(Board& b, const World& w, const Person& p, int key, const Deed& d) {
    const insides::Take* t = insides::takeOf(key);
    if (!t || !w.homes || !within(p.at, t->at, 3) || !insides::rested(b.loot, key, w.day)) return false;
    const insides::Goods& g = *t->goods;
    int amount = g.most ? between(g.least, g.most, d) : 0;
    if (amount > 0 && !d.give(amount, {t->at.x + (p.at.x - t->at.x) * 0.5f, p.at.y, t->at.z + (p.at.z - t->at.z) * 0.5f}, p.who)) return false;
    insides::tidy(b.loot, w.day);
    b.loot.taken[key] = w.day;
    if (g.most && !amount) d.note("Nothing in there.");
    bool seen = w.witness && w.witness(t->at);
    const insides::Inside& room = insides::rooms()[key / insides::step - 1];
    const Place* house = room.home >= 0 ? placeOf(w, Target::Home, room.home) : nullptr;
    if (house && house->someone && d.dice(100) < 12) {
        d.note("Somebody is awake. Get out!");
        d.call({Kind::Break, t->at, 2, 6, true, {p.who}});
    } else if (d.dice(100) < (seen ? 80 : g.alarm)) d.call({Kind::Break, t->at, seen ? 2 : 1, seen ? 4.f : 20.f, seen, {p.who}});
    return true;
}

bool act(Board& b, Memory& m, const World& w, const Person& p, const std::string& verb, int key, const Deed& d) {
    if (verb == "take") return take(b, w, p, key, d);
    bool home = verb == "pick" || verb == "kick" || verb == "unlatch" || verb == "search";
    const Place* place = placeOf(w, home ? Target::Home : Target::Car, key);
    (void)m;
    if (!place) return false;
    if (!home) return carStep(b, w, p, verb, *place, d);
    if (!w.homes || !within(p.at, place->at, doorReach + 0.6f)) return false;
    if (verb == "unlatch" && !place->open) return false;
    if (verb != "search") return enterHome(b, w, p, verb == "kick", *place, d);
    Search* s = find(b.loot, Target::Home, key);
    return s && searchHome(*s, w, p, d);
}

static void holdUp(Board& b, const World& w, const Person& p, const Place& car, const Deed& d) {
    bool gives = d.dice(100) < 65;
    Spot at{p.at.x + (car.at.x - p.at.x) * 0.35f, p.at.y, p.at.z + (car.at.z - p.at.z) * 0.35f};
    if (gives && !d.give(between(40, 150, d), at, p.who)) return;
    b.loot.cars[car.key] = w.day;
    count(b.loot, Target::Car, w.day);
    if (d.driver) d.driver(car.key, gives ? "Take it! Take it and let me go!" : "No! Help! Somebody help!", !gives);
    d.call({Kind::Till, car.at, 1, gives ? 12.f : 5.f, true, {p.who}});
}

static void watchDrivers(Board& b, Memory& m, const World& w, float dt, const Deed& d) {
    std::map<int, float> now;
    for (auto& p : w.people) {
        const Place* car = p.hold && !p.down && w.cars ? placeOf(w, Target::Car, p.hold) : nullptr;
        if (!car || !car->driver || !car->slow || !within(p.at, car->at, 9) || !carRested(b.loot, car->key, w.day) || !carsLeft(b.loot, w.day)) continue;
        auto old = m.held.find(car->key);
        float time = now[car->key] = std::max(now[car->key], (old == m.held.end() ? 0 : old->second) + dt);
        if (time >= 0.7f) now[car->key] = 0, holdUp(b, w, p, *car, d);
    }
    m.held = now;
}

static void ring(Search& s, float dt, const Deed& d) {
    if (s.alarm < 0 || s.called || (s.alarm -= dt) > 0) return;
    s.alarm = 0, s.called = true;
    bool known = s.seen || s.woken || s.idle < 7;
    if (known) d.call({Kind::Break, s.at, s.kind == Target::Home ? 2 : 1, 6, s.seen || s.woken, s.crew});
    else d.note("An alarm rings behind you. Nobody saw who it was.");
}

static bool step(Board& b, Search& s, const World& w, float dt, const Deed& d) {
    int present = 0, loose = 0, gone = 0, stars = 0;
    bool around = false;
    for (auto& p : w.people) {
        bool close = !p.down && within(p.at, s.at, 7);
        around |= close;
        if (close && !s.away) s.crew.insert(p.who);
        if (!s.crew.count(p.who)) continue;
        present++;
        if (p.down) s.caught.insert(p.who);
        if (s.caught.count(p.who)) continue;
        loose++, gone += flat(p.at, s.at) > awayReach, stars = std::max(stars, p.stars);
    }
    s.clock += dt, s.idle = around ? 0 : s.idle + dt;
    ring(s, dt, d);
    if (!present) {
        s.crew.clear(), s.caught.clear();
        for (auto& p : w.people) s.crew.insert(p.who);
        return false;
    }
    if (!loose) {
        if (s.bag) d.note("The police have what you took from the house.");
        return true;
    }
    if (!s.away && ((s.kind == Target::Home && !s.left) || s.idle > 4)) s.away = true, s.left = 0;
    if (!s.away || (s.alarm >= 0 && !s.called)) return false;
    if (!s.bag) return true;
    s.calm = gone && !stars ? s.calm + dt : 0;
    if (s.calm < calmTime) return false;
    b.hoards.push_back({b.next++, s.bag, w.day});
    d.note("Valuables worth $" + std::to_string(s.bag) + " are in your bag. A fence takes them now, a buyer in " + std::to_string(hotDays) + " days.");
    return true;
}

void advance(Board& b, Memory& m, const World& w, float dt, const Deed& d) {
    watchDrivers(b, m, w, dt, d);
    for (size_t i = 0; i < b.loot.running.size(); i++) {
        Search s = b.loot.running[i];
        if (step(b, s, w, dt, d)) b.loot.running.erase(b.loot.running.begin() + i--);
        else b.loot.running[i] = s;
    }
    std::erase_if(b.loot.cars, [&](auto& c) { return past(b.loot.cars, c.first, w.day, carRest); });
    std::erase_if(b.loot.homes, [&](auto& h) { return past(b.loot.homes, h.first, w.day, homeRest); });
}

static void days(std::ostream& out, const std::map<int, int>& all) {
    for (auto& [key, day] : all) out << key << ',' << day << ':';
}

void pack(const Ledger& l, bool saving, std::string& text) {
    std::ostringstream out;
    out << ';' << l.day << ',' << l.carsToday << ',' << l.homesToday << ',' << l.lot << ';';
    days(out, l.cars), out << ';', days(out, l.homes), out << ';';
    for (auto& s : l.running)
        if (!saving)
            out << s.id << ',' << (int)s.kind << ',' << s.key << ',' << s.left << ',' << s.found << ',' << s.bag << ',' << (int)std::ceil(s.alarm) << ',' << s.called << ',' << s.away << ',' << s.loud << ','
                << (int)std::lround(s.at.x) << ',' << (int)std::lround(s.at.y) << ',' << (int)std::lround(s.at.z) << ':';
    if (!l.taken.empty()) out << ';', days(out, l.taken);
    text += out.str();
}

static std::vector<std::vector<int>> rows(const std::string& text) {
    std::vector<std::vector<int>> out;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line, ':');) {
        std::istringstream fields(line);
        out.emplace_back();
        for (std::string field; std::getline(fields, field, ',');) out.back().push_back(std::atoi(field.c_str()));
    }
    return out;
}

bool unpack(const std::vector<std::string>& f, size_t from, Ledger& out) {
    Ledger l;
    auto part = [&](size_t i) { return from + i < f.size() ? rows(f[from + i]) : std::vector<std::vector<int>>{}; };
    for (auto& n : part(0))
        if (n.size() == 4) l.day = n[0], l.carsToday = std::max(0, n[1]), l.homesToday = std::max(0, n[2]), l.lot = n[3];
    for (auto& n : part(1))
        if (n.size() == 2) l.cars[n[0]] = n[1];
    for (auto& n : part(2))
        if (n.size() == 2) l.homes[n[0]] = n[1];
    for (auto& n : part(3)) {
        if (n.size() != 13 || n[1] < 0 || n[1] >= (int)Target::Count) continue;
        Search s;
        s.id = n[0], s.kind = (Target)n[1], s.key = n[2], s.left = n[3], s.found = n[4], s.bag = std::max(0, n[5]), s.alarm = (float)n[6];
        s.called = n[7], s.away = n[8], s.loud = n[9], s.at = {(float)n[10], (float)n[11], (float)n[12]};
        l.running.push_back(s);
    }
    for (auto& n : part(4))
        if (n.size() == 2) l.taken[n[0]] = n[1];
    out = std::move(l);
    return true;
}
}
