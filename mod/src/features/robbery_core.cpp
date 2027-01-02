#include "loot_core.hpp"
#include "robbery_core.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <utility>

namespace robbery {
static constexpr const char* mark = "robbery1";
static constexpr float aimReach = 9, handReach = 3.2f, leaveReach = 25, bundleTime = 1.6f, getawayReach = 80, getawayTime = 8;

float flat(Spot a, Spot b) { return std::hypot(a.x - b.x, a.z - b.z); }
bool within(Spot a, Spot b, float reach) { return flat(a, b) <= reach && std::fabs(a.y - b.y) < 3; }

Board::Board() : past(shops.size()) {}

static Spot straight(const Shop& s, Spot p) {
    float x = (s.low.x + s.high.x) / 2, z = (s.low.z + s.high.z) / 2, c = std::cos(s.turn * 0.0174533f), k = std::sin(s.turn * 0.0174533f);
    return {x + (p.x - x) * c + (p.z - z) * k, p.y, z - (p.x - x) * k + (p.z - z) * c};
}

int insideOf(Spot at) {
    for (int i = 0; i < (int)shops.size(); i++) {
        auto &a = shops[i].low, &b = shops[i].high;
        Spot p = shops[i].turn ? straight(shops[i], at) : at;
        if (shops[i].closes && p.x > a.x && p.x < b.x && p.y > a.y && p.y < b.y && p.z > a.z && p.z < b.z) return i;
    }
    return -1;
}

static bool past(int since, int day, int rest) { return day - since >= rest || day < since; }
bool rested(const Board& b, int shop, int day) { return past(b.past[shop].robbed, day, robbedRest) && past(b.past[shop].broken, day, brokenRest); }
static bool angry(const Board& b, int shop, int day) { return !past(b.past[shop].angry, day, memoryDays); }
bool night(int minute) { return minute >= 22 * 60 || minute < 5 * 60; }

const Scene* sceneAt(const Board& b, int shop) {
    for (auto& s : b.scenes)
        if (s.kind != Kind::Heist && s.shop == shop) return &s;
    return nullptr;
}
const Scene* heistNow(const Board& b) {
    for (auto& s : b.scenes)
        if (s.kind == Kind::Heist) return &s;
    return nullptr;
}
static Scene* find(Board& b, int shop) { return const_cast<Scene*>(sceneAt(b, shop)); }
bool heistOpen(const Board& b, const World& w) { return w.heists && !heistNow(b) && past(b.heist, w.day, heistRest) && night(w.minute); }
int readyIn(const Hoard& h, int day) { return day < h.day ? 0 : std::max(0, hotDays - (day - h.day)); }

int hushedShop(const Board& b, Spot me, const std::vector<bool>& closed, int day) {
    int best = -1;
    float least = 3.6f;
    for (int i = 0; i < (int)std::min(shops.size(), closed.size()); i++) {
        float away = std::hypot(shops[i].door.x - me.x, shops[i].door.z - me.z);
        if (closed[i] && shops[i].closes && std::fabs(shops[i].door.y - me.y) < 2.5f && away < least) least = away, best = i;
    }
    return best >= 0 && (sceneAt(b, best) || rested(b, best, day)) ? best : -1;
}

float holdOf(const std::string& verb, bool tools) {
    if (verb == "door" || verb == "pry" || verb == "lever") return tools || verb != "door" ? 3.f : 6.f;
    if (verb == "reach") return 2.8f;
    if (verb == "climb") return 0.35f;
    if (verb == "smash") return 0.95f;
    if (verb == "till") return 4;
    if (verb == "extra") return 3;
    if (verb == "heist") return 3;
    if (verb == "bag") return 4;
    if (verb == "snip") return 9;
    if (verb == "grind") return 4;
    return loot::holdOf(verb);
}

static Scene& begin(Board& b, Kind kind, int shop, int stage) {
    Scene s;
    s.id = b.next++, s.kind = kind, s.shop = shop, s.stage = stage;
    b.scenes.push_back(s);
    return b.scenes.back();
}

static int roll(int least, int most, const Deed& d) { return (least + d.dice(most - least + 1)) / 5 * 5; }

static void startTill(Board& b, int shop, uint64_t who, const World& w, const Deed& d) {
    bool known = angry(b, shop, w.day);
    Scene& s = begin(b, Kind::Till, shop, Shock);
    s.till = roll(shops[shop].least, shops[shop].most, d);
    if (known) s.till = s.till * 7 / 10 / 5 * 5;
    s.alarm = known ? 10 : 18 + d.dice(9);
    s.crew.insert(who);
    b.past[shop].robbed = b.past[shop].angry = w.day;
    d.speak(shop, known ? "You again? Fine, just take it!" : "Don't shoot! I'm opening it, okay?");
}

static Scene& startBreak(Board& b, int shop, uint64_t who, const World& w, float alarm, const Deed& d) {
    Scene& s = begin(b, Kind::Break, shop, Inside);
    s.till = roll(shops[shop].least / 2, shops[shop].most / 2, d);
    s.extra = shops[shop].kind == Shop::Goods ? mostGoods : shops[shop].kind == Shop::Safe ? 1 : shops[shop].kind == Shop::Keys && loot::lotRested(b.loot, w.day) ? 1 : 0;
    s.alarm = alarm;
    s.crew.insert(who);
    b.past[shop].broken = w.day;
    return s;
}

static const Person* personOf(const World& w, uint64_t who) {
    for (auto& p : w.people)
        if (p.who == who) return &p;
    return nullptr;
}

static bool anyWithin(const World& w, Spot at, float reach) {
    return std::any_of(w.people.begin(), w.people.end(), [&](auto& p) { return !p.down && within(p.at, at, reach); });
}

static void watchAim(Board& b, Memory& m, const World& w, float dt, const Deed& d) {
    m.aimed.resize(shops.size());
    for (int i = 0; i < (int)shops.size(); i++) {
        const Person* by = nullptr;
        for (auto& p : w.people)
            if (p.aim == i && !p.down && within(p.at, shops[i].till, aimReach)) by = &p;
        bool open = w.tills && w.clerk[i] && !w.closed[i];
        m.aimed[i] = by && open ? m.aimed[i] + dt : 0;
        if (by && m.aimed[i] >= 0.6f && !sceneAt(b, i) && rested(b, i, w.day)) startTill(b, i, by->who, w, d);
    }
}

static void watchDoors(Board& b, Memory& m, const World& w, const Deed& d) {
    for (auto& p : w.people) {
        int now = insideOf(p.at);
        auto [it, fresh] = m.inside.try_emplace(p.who, now);
        int before = std::exchange(it->second, now);
        if (fresh || now < 0 || before == now || !w.closed[now] || p.down || !w.breaks) continue;
        if (!sceneAt(b, now) && rested(b, now, w.day)) startBreak(b, now, p.who, w, 22, d);
    }
}

static bool ring(Scene& s, Spot at, float dt, const Deed& d) {
    if (s.alarm < 0 || s.called || (s.alarm -= dt) > 0) return false;
    s.alarm = 0, s.called = true;
    d.call({s.kind, at, s.kind == Kind::Heist ? 3 : 2, 6.f, s.kind == Kind::Till, s.crew});
    return true;
}

static bool runTill(Scene& s, const Memory& m, const World& w, float dt, const Deed& d) {
    const Shop& shop = shops[s.shop];
    bool there = w.clerk[s.shop], held = m.aimed[s.shop] > 0;
    if (!there && s.stage != Away) {
        s.alarm = std::min(s.alarm, 4.f), s.stage = Away;
    }
    for (auto& p : w.people)
        if (p.aim == s.shop && !p.down && within(p.at, shop.till, aimReach)) s.crew.insert(p.who);
    s.idle = held ? 0 : s.idle + dt;
    if (s.stage == Shock && s.clock > 1.5f) s.stage = Empty, s.next = 0.6f;
    if (s.stage == Empty && held && (s.next -= dt) <= 0) {
        int part = s.till <= 120 ? s.till : std::max(60, s.till / 4 / 5 * 5);
        s.next = bundleTime;
        uint64_t by = *s.crew.begin();
        for (auto& p : w.people)
            if (p.aim == s.shop && !p.down && within(p.at, shop.till, aimReach)) by = p.who;
        if (part > 0 && d.give(part, shop.till, by)) s.till -= part, s.taken += part;
    }
    if (s.stage == Empty && s.till <= 0) d.speak(s.shop, "That's everything. Please just go."), s.stage = Away;
    if (s.stage != Away && s.idle > (anyWithin(w, shop.till, 1.3f) ? 12 : 6)) {
        s.stage = Away, s.alarm = std::min(s.alarm, 2.f);
        d.speak(s.shop, "I'm calling the police!");
    }
    return s.stage == Away && s.called;
}

static bool runBreak(Scene& s, const World& w, float dt) {
    bool someone = false;
    for (auto& p : w.people)
        if (!p.down && insideOf(p.at) == s.shop) someone = true, s.crew.insert(p.who);
    s.idle = someone || anyWithin(w, shops[s.shop].door, 6) ? 0 : s.idle + dt;
    if (!w.closed[s.shop]) return true;
    bool empty = s.till <= 0 && s.extra <= 0;
    return s.idle > (empty ? 2 : 8) && s.called;
}

static void lose(const Scene& s, const Deed& d) {
    if (s.bag) d.note("The police have the bag. Nothing is left of the pharmacy job.");
}

static bool runHeist(Board& b, Scene& s, const World& w, float dt, const Deed& d) {
    bool at = false;
    int free = 0, away = 0, present = 0, stars = w.stars;
    for (auto& p : w.people) {
        bool close = within(p.at, pharmacy, 10);
        if (close && !p.down) s.crew.insert(p.who), at = true;
        if (!s.crew.count(p.who)) continue;
        present++;
        if (p.down) s.caught.insert(p.who);
        if (s.caught.count(p.who)) continue;
        stars = std::max(stars, p.stars);
        free++, away += flat(p.at, pharmacy) > getawayReach;
    }
    if (!present) {
        s.crew.clear(), s.caught.clear();
        for (auto& p : w.people) s.crew.insert(p.who);
        return false;
    }
    if (!free) return lose(s, d), true;
    s.idle = at ? 0 : s.idle + dt;
    if (s.stage != Away) {
        if (s.idle < 5) return false;
        if (!s.bag) return s.idle > 20;
        s.stage = Away, s.clock = 0;
        d.note("Get far away and shake off the police.");
    }
    s.next = away && !stars ? s.next + dt : 0;
    if (s.next < getawayTime || s.clock < 15) return false;
    b.hoards.push_back({b.next++, s.bag, w.day});
    d.note("You got away with $" + std::to_string(s.bag) + ". The money is hot for " + std::to_string(hotDays) + " days.");
    return true;
}

void advance(Board& b, Memory& m, const World& w, float dt, const Deed& d) {
    m.time += dt;
    watchAim(b, m, w, dt, d);
    watchDoors(b, m, w, d);
    for (size_t i = 0; i < b.scenes.size(); i++) {
        Scene s = b.scenes[i];
        s.clock += dt;
        ring(s, s.kind == Kind::Heist ? pharmacy : shops[s.shop].till, dt, d);
        bool over = s.kind == Kind::Till ? runTill(s, m, w, dt, d) : s.kind == Kind::Break ? runBreak(s, w, dt) : runHeist(b, s, w, dt, d);
        if (over) b.scenes.erase(b.scenes.begin() + i--);
        else b.scenes[i] = s;
    }
    loot::advance(b, m, w, dt, d);
}

static bool openDoor(Board& b, const World& w, const Person& p, int n, float alarm, bool loud, const Deed& d) {
    if (n < 0 || n >= (int)shops.size() || !shops[n].closes || !w.closed[n] || !w.breaks || !within(p.at, shops[n].door, handReach)) return false;
    if (Scene* s = find(b, n)) {
        if (s->kind != Kind::Break || s->forced) return false;
        return s->loud = loud, s->forced = true;
    }
    if (!rested(b, n, w.day)) return false;
    Scene& s = startBreak(b, n, p.who, w, alarm, d);
    s.forced = true, s.loud = loud;
    return true;
}

static Scene* searched(Board& b, const World& w, const Person& p, int n, const Deed& d) {
    if (n < 0 || n >= (int)shops.size() || !w.closed[n] || !w.breaks) return nullptr;
    Scene* s = find(b, n);
    if (!s && rested(b, n, w.day) && insideOf(p.at) == n) s = &startBreak(b, n, p.who, w, 22, d);
    return s && s->kind == Kind::Break ? s : nullptr;
}

static bool takeTill(Board& b, const World& w, const Person& p, int n, const Deed& d) {
    if (n < 0 || n >= (int)shops.size() || !within(p.at, shops[n].till, handReach)) return false;
    Scene* now = find(b, n);
    Scene* s = now && now->kind == Kind::Till ? now->stage == Empty ? now : nullptr : searched(b, w, p, n, d);
    if (!s || s->till <= 0 || !d.give(s->till, shops[n].till, p.who)) return false;
    s->taken += std::exchange(s->till, 0);
    return true;
}

static bool takeExtra(Board& b, const World& w, const Person& p, int n, const Deed& d) {
    if (n < 0 || n >= (int)shops.size() || shops[n].kind == Shop::None || !within(p.at, shops[n].extra, handReach)) return false;
    Scene* s = searched(b, w, p, n, d);
    if (!s || s->extra <= 0) return false;
    if (shops[n].kind == Shop::Goods) return d.goods(n, shops[n].extra) && s->extra--;
    if (shops[n].kind == Shop::Keys) {
        int car = loot::pickCar(d.dice(100));
        if (!loot::lotRested(b.loot, w.day) || !d.keys || !d.keys(car)) return false;
        s->extra = 0, b.loot.lot = w.day, s->alarm = s->called ? s->alarm : std::min(s->alarm, 12.f);
        d.note(std::string("These keys fit the ") + loot::lot[car].name + " on the lot outside. It is yours now.");
        return true;
    }
    int amount = roll(shops[n].least, shops[n].most, d);
    if (!d.give(amount, shops[n].extra, p.who)) return false;
    s->extra = 0, s->taken += amount;
    return true;
}

static bool heistStep(Board& b, const World& w, const Person& p, const std::string& verb, const Deed& d) {
    if (!within(p.at, verb == "bag" ? cabinet : pharmacy, handReach)) return false;
    Scene* s = const_cast<Scene*>(heistNow(b));
    if (verb == "heist") {
        if (!heistOpen(b, w)) return false;
        begin(b, Kind::Heist, -1, Lock).crew.insert(p.who);
        b.heist = w.day;
        return true;
    }
    if (!s || s->stage == Away) return false;
    if (verb == "bag") {
        if (s->stage != Bagging || s->bags >= mostBags) return false;
        s->bags++, s->bag += roll(450, 900, d);
        if (s->bags == mostBags) d.note("That is all of it. Run.");
        return true;
    }
    if (s->stage != Lock) return false;
    if (verb == "miss") {
        if (++s->misses == 3 && s->alarm < 0) s->alarm = 25, d.note("The alarm is running.");
        s->pin = std::max(0, s->pin - 1);
        return true;
    }
    if (++s->pin < pins) return true;
    s->stage = Bagging;
    if (s->alarm < 0) s->alarm = 35;
    return true;
}

static bool payOut(Board& b, const Person& p, int id, bool fence, int day, const Deed& d) {
    auto h = std::find_if(b.hoards.begin(), b.hoards.end(), [&](auto& x) { return x.id == id; });
    if (h == b.hoards.end() || (!fence && readyIn(*h, day))) return false;
    Hoard before = *h;
    if (fence && readyIn(*h, day)) h->amount = h->amount * fencePart / 100, h->day = day - hotDays;
    bool any = false;
    for (int part; h->amount > 0; h->amount -= part, any = true) {
        part = std::min(h->amount, 1000);
        Spot at{p.at.x, p.at.y + 0.6f, p.at.z};
        if (!d.give(part, at, p.who)) break;
    }
    if (!any) *h = before;
    if (h->amount > 0) d.note("The money could not be handed over right now. It stays in the bag.");
    else b.hoards.erase(h);
    return any;
}

bool act(Board& b, Memory& m, const World& w, uint64_t who, const std::string& verb, int n, const Deed& d) {
    const Person* p = personOf(w, who);
    if (!p || p->down) return false;
    float wait = holdOf(verb, true) * 0.6f;
    auto last = m.acted.find(who);
    if (wait > 0 && last != m.acted.end() && m.time - last->second < wait) return false;
    bool done = false;
    if (verb == "door" || verb == "pry" || verb == "lever") done = openDoor(b, w, *p, n, verb == "door" ? 30.f : 45.f, verb != "pry", d);
    if (verb == "reach" && n >= 0 && n < (int)w.gone.size() && w.gone[n]) done = openDoor(b, w, *p, n, 38, false, d);
    if (verb == "till") done = takeTill(b, w, *p, n, d);
    if (verb == "extra") done = takeExtra(b, w, *p, n, d);
    if (verb == "heist" || verb == "bag" || verb == "pin" || verb == "miss") done = heistStep(b, w, *p, verb, d);
    if (verb == "fence" || verb == "open") done = payOut(b, *p, n, verb == "fence", w.day, d);
    if (loot::knows(verb)) done = loot::act(b, m, w, *p, verb, n, d);
    if (done && wait > 0) m.acted[who] = m.time;
    return done;
}

std::string pack(const Board& b, bool saving) {
    std::ostringstream out;
    int next = b.next;
    std::vector<Hoard> hoards = b.hoards;
    for (auto& s : b.scenes)
        if (saving && s.bag > 0) hoards.push_back({next++, s.bag, b.heist});
    for (auto& s : b.loot.running)
        if (saving && s.bag > 0) hoards.push_back({next++, s.bag, b.loot.day});
    out << mark << ';' << next << ',' << b.heist << ";";
    for (size_t i = 0; i < b.past.size(); i++) out << shops[i].code << ',' << b.past[i].robbed << ',' << b.past[i].broken << ',' << b.past[i].angry << ':';
    out << ';';
    for (auto& h : hoards) out << h.id << ',' << h.amount << ',' << h.day << ':';
    out << ';';
    for (auto& s : b.scenes)
        if (!saving) out << s.id << ',' << (int)s.kind << ',' << s.shop << ',' << s.stage << ',' << (int)std::ceil(s.alarm) << ',' << s.till << ',' << s.extra << ',' << s.taken << ',' << s.pin << ',' << s.misses << ',' << s.bags << ',' << s.bag << ',' << s.forced + s.loud * 2 << ',' << s.called << ':';
    std::string text = out.str();
    loot::pack(b.loot, saving, text);
    return text;
}

static std::vector<std::string> split(const std::string& s, char by) {
    std::vector<std::string> out;
    std::istringstream in(s);
    for (std::string part; std::getline(in, part, by);) out.push_back(part);
    return out;
}

static std::vector<int> numbers(const std::string& s) {
    std::vector<int> out;
    for (auto& f : split(s, ',')) out.push_back(std::atoi(f.c_str()));
    return out;
}

static void readScene(const std::string& text, Board& b) {
    auto n = numbers(text);
    if (n.size() != 14 || n[1] < 0 || n[1] >= (int)Kind::Count || n[2] >= (int)shops.size() || (n[1] != (int)Kind::Heist && n[2] < 0)) return;
    Scene s;
    s.id = n[0], s.kind = (Kind)n[1], s.shop = n[2], s.stage = n[3], s.alarm = (float)n[4], s.till = n[5], s.extra = n[6], s.taken = n[7];
    s.pin = n[8], s.misses = n[9], s.bags = n[10], s.bag = n[11], s.forced = n[12] & 1, s.loud = n[12] & 2, s.called = n[13];
    b.scenes.push_back(s);
}

bool unpack(const std::string& text, Board& out) {
    auto f = split(text, ';');
    if (f.size() < 2 || f[0] != mark) return false;
    auto head = numbers(f[1]);
    if (head.size() != 2) return false;
    Board b;
    b.next = std::max(1, head[0]), b.heist = head[1];
    for (auto& line : f.size() > 2 ? split(f[2], ':') : std::vector<std::string>{}) {
        auto comma = line.find(',');
        auto n = comma == std::string::npos ? std::vector<int>{} : numbers(line.substr(comma + 1));
        for (size_t i = 0; n.size() == 3 && i < shops.size(); i++)
            if (line.substr(0, comma) == shops[i].code) b.past[i] = {n[0], n[1], n[2]};
    }
    for (auto& line : f.size() > 3 ? split(f[3], ':') : std::vector<std::string>{})
        if (auto n = numbers(line); n.size() == 3 && n[1] > 0) b.hoards.push_back({n[0], n[1], n[2]}), b.next = std::max(b.next, n[0] + 1);
    for (auto& line : f.size() > 4 ? split(f[4], ':') : std::vector<std::string>{}) readScene(line, b);
    loot::unpack(f, 5, b.loot);
    out = std::move(b);
    return true;
}
}
