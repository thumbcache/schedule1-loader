#include "bar_core.hpp"
#include "drinks.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace bar {
static constexpr const char* header = "bar1";
static const char* const easy[] = {"leet_mix_cuba_libre", "leet_mix_gin_tonic", "leet_mix_screwdriver", "leet_mix_cape_codder"};

static unsigned mix(unsigned long long v) {
    v += 0x9E3779B97F4A7C15ull;
    v = (v ^ (v >> 30)) * 0xBF58476D1CE4E5B9ull;
    v = (v ^ (v >> 27)) * 0x94D049BB133111EBull;
    return (unsigned)(v ^ (v >> 31));
}
static unsigned draw(const State& s, const Room& r, unsigned salt) { return mix(((unsigned long long)s.seed << 32) ^ ((unsigned long long)(s.day + 1) << 16) ^ (unsigned)(r.asked * 8 + (int)salt)); }

const Counter* counterOf(const State& s, int number) {
    for (auto& c : s.counters)
        if (c.number == number) return &c;
    return nullptr;
}
Counter* counterOf(State& s, int number) { return const_cast<Counter*>(counterOf((const State&)s, number)); }
const Counter* counterAt(const State& s, const std::string& site) {
    for (auto& c : s.counters)
        if (c.site == site) return &c;
    return nullptr;
}

Answer mayBuy(const State& s, const std::string& site, float cash) {
    if (site.empty()) return {false, "A bar counter goes inside a property you own."};
    if (counterAt(s, site)) return {false, "This property already has a bar counter."};
    if ((int)s.counters.size() >= countersMost) return {false, "Three bar counters is the most you can run."};
    if (!(cash >= counterPrice)) return {false, "A bar counter costs $" + std::to_string(counterPrice) + " in cash."};
    return {true, ""};
}

int add(State& s, const std::string& site, Spot at, float yaw) {
    s.counters.push_back({s.next++, site, at, yaw, true});
    return s.counters.back().number;
}
bool move(State& s, int number, Spot at, float yaw) {
    Counter* c = counterOf(s, number);
    if (c) c->at = at, c->yaw = yaw;
    return c != nullptr;
}
bool remove(State& s, int number) {
    return std::erase_if(s.counters, [&](const Counter& c) { return c.number == number; }) > 0;
}

bool openAt(int clock) { return clock >= opens || clock < closes; }

void newDay(State& s, int day) {
    if (day != s.day) s.day = day, s.today = 0, s.takenToday = 0;
}

bool roomFor(const State& s, const Room& r, const Now& now) {
    const Counter* c = counterOf(s, now.counter);
    return c && c->open && now.present && now.calm && now.people && now.hours && s.today < guestsADay && freeSeat(r, now.counter) >= 0;
}

std::string drinkFor(const State& s, const Room& r, const std::vector<std::string>& known) {
    std::vector<std::string> menu(std::begin(easy), std::end(easy));
    for (auto& card : drinks::recipes())
        if (std::find(known.begin(), known.end(), card.id) != known.end() && std::find(menu.begin(), menu.end(), card.id) == menu.end()) menu.push_back(card.id);
    return menu[draw(s, r, 1) % menu.size()];
}

int freeSeat(const Room& r, int counter) {
    for (int seat : {1, 0, 2})
        if (std::none_of(r.guests.begin(), r.guests.end(), [&](const Guest& g) { return g.counter == counter && g.seat == seat && g.stage != Stage::Leaving; })) return seat;
    return -1;
}

Guest& welcome(State& s, Room& r, int id, int counter, const std::string& drink) {
    Guest g;
    g.id = id, g.counter = counter, g.seat = std::max(0, freeSeat(r, counter)), g.drink = drink;
    r.asked++, s.today++;
    r.next = 30 + draw(s, r, 2) % 35;
    r.guests.push_back(g);
    return r.guests.back();
}

Guest* guestOf(Room& r, int id) {
    for (auto& g : r.guests)
        if (g.id == id) return &g;
    return nullptr;
}
void dismiss(Room& r, int id) {
    std::erase_if(r.guests, [&](const Guest& g) { return g.id == id; });
}

void atTheBar(Guest& g) {
    if (g.stage == Stage::Walking) g.stage = Stage::Waiting, g.left = patience;
}

static Step stepGuest(Guest& g, const Now& now, bool open, float dt) {
    if (g.stage == Stage::Leaving) return {};
    g.left -= dt;
    if (g.stage == Stage::Waiting) g.waited += dt;
    bool over = g.left <= 0, drinking = g.stage == Stage::Drinking;
    if (!drinking && (!open || !now.present)) over = true;
    if (over) return g.stage = Stage::Leaving, Step{drinking ? Do::Go : Do::GiveUp, g.id};
    if (g.stage != Stage::Waiting || g.reminded || g.waited < patience * 0.6f) return {};
    return g.reminded = true, Step{Do::Remind, g.id};
}

Step step(const State& s, Room& r, const Now& now, float dt) {
    if (!now.calm || dt <= 0) return {};
    dt = std::min(dt, 1.f);
    for (auto& g : r.guests) {
        const Counter* c = counterOf(s, g.counter);
        Now here = now;
        here.present = c && now.counter == g.counter && now.present;
        if (Step one = stepGuest(g, here, c && c->open, dt); one.what != Do::Nothing) return one;
    }
    if (!roomFor(s, r, now)) return {};
    if ((r.next -= dt) > 0) return {};
    r.next = 8;
    return {Do::Come, 0};
}

Deal price(const Guest& g, const std::string& id, int value) {
    const drinks::Recipe* made = drinks::cocktailOf(id);
    const drinks::Recipe* wanted = drinks::cocktailOf(g.drink);
    if (!made || !wanted) return {false, "I do not see a drink there."};
    if (g.stage != Stage::Waiting) return {false, "Give me a moment."};
    if (made != wanted) return {false, std::string("That is not what I asked for. I wanted a ") + wanted->name + "."};
    drinks::Served s = drinks::unpackValue(value);
    if (s.sips < drinks::glassInfo[made->glass].sips) return {false, "Somebody has been drinking from that."};
    if (s.quality < goodLeast) return {false, "That smells wrong. Try again."};
    Deal d{true, "", (int)drinks::priceOf(*made, s.quality), 0};
    float quick = std::clamp(1 - g.waited / patience, 0.f, 1.f);
    if (s.quality >= 66) d.tip = (int)std::lround(d.price * 0.2f * quick);
    d.text = s.quality >= 87 ? "That is exactly right." : s.quality >= 66 ? "Now that is a drink." : s.quality >= 42 ? "That will do." : "Well, it is wet.";
    return d;
}

void sold(State& s, Guest& g, const Deal& d) {
    float all = (float)(d.price + d.tip);
    g.stage = Stage::Drinking, g.left = drinkTime;
    s.served++, s.taken += all, s.takenToday += all;
}

Spot place(const Counter& c, float across, float ahead) {
    float a = c.yaw * 0.01745329f, sn = std::sin(a), cs = std::cos(a);
    return {c.at.x + across * cs + ahead * sn, c.at.y, c.at.z - across * sn + ahead * cs};
}
Spot seatOf(const Counter& c, int seat) { return place(c, (float)(seat - 1) * 0.68f, deep / 2 + 0.42f); }
std::vector<Spot> outline(const Counter& c) {
    std::vector<Spot> out;
    for (float x : {-wide / 2, 0.f, wide / 2})
        for (float z : {-deep / 2, deep / 2}) out.push_back(place(c, x, z));
    return out;
}

std::string pack(const State& s) {
    std::ostringstream out;
    out.precision(9);
    out << header << ' ' << s.seed << ' ' << s.next << ' ' << s.day << ' ' << s.today << ' ' << s.served << ' ' << s.walked << ' ' << s.taken << ' ' << s.takenToday << ' ' << s.counters.size();
    for (auto& c : s.counters) out << ' ' << c.number << ' ' << c.site << ' ' << c.at.x << ' ' << c.at.y << ' ' << c.at.z << ' ' << c.yaw << ' ' << c.open;
    return out.str();
}

static bool sane(const Counter& c) {
    for (float v : {c.at.x, c.at.y, c.at.z, c.yaw})
        if (!std::isfinite(v) || std::fabs(v) > 5000) return false;
    return c.number > 0 && !c.site.empty() && c.site.size() <= 40;
}

bool unpack(const std::string& text, State& out) {
    std::istringstream in(text);
    std::string word;
    State s;
    size_t count = 0;
    if (!(in >> word >> s.seed >> s.next >> s.day >> s.today >> s.served >> s.walked >> s.taken >> s.takenToday >> count) || word != header || count > countersMost) return false;
    if (!std::isfinite(s.taken) || !std::isfinite(s.takenToday) || s.next < 1) return false;
    for (size_t i = 0; i < count; i++) {
        Counter c;
        if (!(in >> c.number >> c.site >> c.at.x >> c.at.y >> c.at.z >> c.yaw >> c.open) || !sane(c) || c.number >= s.next || counterAt(s, c.site)) return false;
        s.counters.push_back(c);
    }
    out = std::move(s);
    return true;
}
}
