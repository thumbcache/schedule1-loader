#include "garage_core.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace garage {
static constexpr const char *mark = "garage1", *sharedMark = "2";
static constexpr size_t mostCars = 400;

bool Car::plain() const { return damage <= 0 && std::all_of(std::begin(level), std::end(level), [](int v) { return v == 0; }); }

const char* nameOf(Work w) {
    static const char* names[] = {"Paint", "Finish", "Wheels", "Windows", "Engine", "Hidden space", "ECU map", "Repair"};
    return names[(int)w];
}

const std::vector<Choice>& choices(Work w) {
    static const std::vector<Choice> all[workCount] = {
        {{"Paint of the shop", "The colour Marco sprays", 0},
         {"Bone", "Warm off white", 350, 0xD8CDB4}, {"Sand", "Dusty desert tan", 350, 0xB08D57}, {"Copper", "Burnt orange brown", 350, 0x9A4B22},
         {"Oxblood", "Very dark red", 350, 0x4A0F12}, {"Olive", "Army green", 350, 0x4B5320}, {"Racing green", "Deep and dark", 350, 0x0F3B26},
         {"Petrol", "Between blue and green", 350, 0x0E4C5A}, {"Midnight", "Nearly black blue", 350, 0x0B1230}, {"Plum", "Dark purple", 350, 0x3C1236},
         {"Gunmetal", "Blue grey", 350, 0x3A4149}},
        {{"Standard", "As it left the factory", 0}, {"High gloss", "Polished until it mirrors", 250}, {"Satin", "Soft shine", 300}, {"Matte", "No shine at all", 400}, {"Metallic", "Flakes in the paint", 600}},
        {{"Standard", "The rims it came with", 0}, {"Black rims", "Powder coated", 450, 0x111111}, {"White rims", "Rally look", 450, 0xE4E4E0}, {"Bronze rims", "Dark gold", 600, 0x6E4A22}, {"Gold rims", "Hard to miss", 900, 0xB48A2C}, {"Chrome rims", "Polished", 1200, 0xD8DCE0}},
        {{"Clear", "Everybody can look in", 0}, {"Light tint", "A little shade", 150}, {"Dark tint", "Only shapes are visible", 300}, {"Limousine", "Black from outside", 500}},
        {{"Standard", "Untouched", 0}, {"Stage 1", "Filter, exhaust and brake pads", 1500}, {"Stage 2", "New camshaft and bigger brakes", 4000}, {"Stage 3", "Turbocharger and racing brakes", 9000}},
        {{"None", "Officers see the whole trunk", 0}, {"One slot", "A false floor", 1500}, {"Two slots", "False floor and side panel", 3500}, {"Four slots", "A second floor under the first", 8000}},
        {{"Factory map", "As the maker wrote it", 0}, {"Sport map", "Sharper pull, crackles when you lift off", 2500}, {"Pops and bangs", "Flames, crackle and hard bangs on every lift", 4000}, {"Race map", "Most power, antilag bangs and launch control", 9500}, {"Smoke map", "Overfuelled. Pulls hard and pours out black smoke", 12000}},
        {{"Repair", "Body, lights and engine", 0}}};
    return all[(int)w];
}

static Car carOf(const Book& b, const std::string& id) {
    auto it = b.cars.find(id);
    return it == b.cars.end() ? Car{} : it->second;
}

static float tidy(float price) { return std::round(price / 5) * 5; }

float repairPrice(float damage, float worth) {
    damage = std::clamp(damage, 0.f, 1.f);
    return damage <= 0 ? 0 : std::max(20.f, tidy(damage * (150 + std::clamp(worth, 0.f, 60000.f) * 0.03f)));
}

float priceOf(const Car& car, Work w, int level, float worth) {
    if (w == Work::Repair) return repairPrice(car.damage, worth);
    auto& all = choices(w);
    return level >= 0 && level < (int)all.size() ? all[level].price : 0;
}

static Answer refuse(const std::string& why) { return {false, why}; }

static Answer write(Book& b, Deal d, const std::string& text) {
    d.number = b.next++;
    b.deals.push_back(d);
    return {true, text, std::fabs(d.amount), d.number};
}

static void apply(Book& b, const Deal& d) {
    if (d.sale) return void(b.cars.erase(d.car));
    Car& c = b.cars[d.car];
    if (d.work == Work::Repair) c.damage = 0;
    else c.level[(int)d.work] = d.level;
    if (c.plain()) b.cars.erase(d.car);
}

Answer order(Book& b, const std::string& id, Work w, int level, float shown, float worth, float balance, int minute) {
    if (id.empty() || (int)w < 0 || w >= Work::Count || level < 0 || level >= (int)choices(w).size()) return refuse("Marco cannot do that");
    if (!b.deals.empty()) return refuse("The last payment is still going through");
    Car car = carOf(b, id);
    if (w == Work::Repair ? car.damage <= 0 : car.at(w) == level) return refuse(w == Work::Repair ? "Nothing is broken" : "The car already has that");
    if (!b.cars.count(id) && b.cars.size() >= mostCars) return refuse("Marco has too many cars in his book");
    float price = priceOf(car, w, level, worth);
    if (std::fabs(price - shown) > 0.5f) return refuse("The price has changed");
    Deal d{0, id, w, level, -price, balance, minute, false};
    if (price <= 0) return apply(b, d), Answer{true, "Done", 0, 0};
    if (!(balance >= price)) return refuse("Not enough money on the card");
    return write(b, d, w == Work::Repair ? "Repaired" : "Done, looks good");
}

std::string billOf(const Deal& d) { return (d.sale ? "Scrap parts #" : "Body shop work #") + std::to_string(d.number); }

int settle(Book& b, const std::function<bool(const std::string&)>& billed) {
    int count = 0;
    std::erase_if(b.deals, [&](const Deal& d) {
        if (!billed(billOf(d))) return false;
        apply(b, d), count++;
        return true;
    });
    return count;
}

bool cancel(Book& b, int number) {
    return std::erase_if(b.deals, [&](const Deal& d) { return d.number == number; }) > 0;
}

bool expire(Book& b, int number, float balance) {
    auto d = std::find_if(b.deals.begin(), b.deals.end(), [&](const Deal& x) { return x.number == number; });
    if (d == b.deals.end()) return false;
    if (d->sale || balance <= d->before + d->amount + 1) apply(b, *d);
    b.deals.erase(d);
    return true;
}

std::vector<Owed> resolve(Book& b, float balance, int minute) {
    std::vector<Owed> owed;
    std::vector<Deal> open;
    for (auto& d : b.deals) {
        if (d.minute / 1440 > minute / 1440) continue;
        bool went = d.sale ? balance >= d.before + d.amount - 1 : balance <= d.before + d.amount + 1;
        if (went) apply(b, d);
        else if (d.sale) apply(b, d), open.push_back(d), owed.push_back({billOf(d), d.amount, d.number});
    }
    b.deals = open;
    return owed;
}

float scrapPrice(float worth, float cheapest, float damage) {
    float price = std::min(worth * scrapShare, cheapest * scrapMost) * (1 - 0.5f * std::clamp(damage, 0.f, 1.f));
    return price > 0 && std::isfinite(price) ? std::floor(price / 5) * 5 : 0;
}

Answer mayScrap(const Scrap& s) {
    if (!s.owned || !s.hot) return refuse("They only take stolen cars");
    if (s.ours) return refuse("They do not want this one");
    if (!s.atYard) return refuse("Park the car in the yard first");
    if (!s.seatsFree) return refuse("Somebody is still in the car");
    if (!s.empty) return refuse("Empty the trunk first");
    float price = scrapPrice(s.worth, s.cheapest, s.damage);
    if (price <= 0) return refuse("They do not want this one");
    return {true, "", price, 0};
}

Answer scrap(Book& b, const std::string& id, const Scrap& s, float shown, float balance, int minute) {
    Answer a = mayScrap(s);
    if (!a.ok) return a;
    if (id.empty() || !b.deals.empty()) return refuse("The last payment is still going through");
    if (std::fabs(a.price - shown) > 0.5f) return refuse("The price has changed");
    return write(b, {0, id, Work::Repair, 0, a.price, balance, minute, true}, "Sold for parts");
}

int hiddenSlots(int stash, int slots) {
    static const int sizes[] = {0, 1, 2, 4};
    return std::min(sizes[std::clamp(stash, 0, 3)], std::max(slots, 0) / 2);
}

bool slotHidden(int stash, int slots, int slot) { return slot >= 0 && slot < slots && slot >= slots - hiddenSlots(stash, slots); }

Drive driveOf(const Car& car, bool damageOn) {
    static constexpr float maps[] = {1, 1.05f, 1.06f, 1.13f, 1.17f}, tops[] = {1, 1.01f, 1.01f, 1.03f, 0.99f};
    static const Drive stages[] = {{1, 1, 1}, {1.12f, 1.04f, 1.08f}, {1.25f, 1.09f, 1.18f}, {1.42f, 1.15f, 1.3f}};
    Drive d = stages[std::clamp(car.at(Work::Engine), 0, 3)];
    int map = std::clamp(car.at(Work::Ecu), 0, 4);
    d.torque *= maps[map], d.top *= tops[map];
    float bad = damageOn ? std::clamp((car.damage - 0.25f) / 0.75f, 0.f, 1.f) : 0;
    d.torque *= 1 - 0.3f * bad, d.top *= 1 - 0.25f * bad, d.brake *= 1 - 0.1f * bad;
    return d;
}

float hurt(float change) {
    if (!std::isfinite(change) || change < 4) return 0;
    return std::min(0.22f, (change - 4) * 0.014f);
}

bool strike(Car& car, float change) {
    float more = hurt(change), was = car.damage;
    if (was <= 0 && more > 0) car.seed = (int)std::lround(change * 1000) % 26;
    car.damage = std::min(1.f, car.damage + more);
    return car.damage != was;
}

int wear(float damage) { return damage < 0.08f ? 0 : damage < 0.3f ? 1 : damage < 0.6f ? 2 : 3; }

static std::vector<std::string> split(const std::string& s, char by) {
    std::vector<std::string> out;
    std::istringstream in(s);
    for (std::string part; std::getline(in, part, by);) out.push_back(part);
    return out;
}

static bool guid(const std::string& s) {
    return s.size() == 32 && s.find_first_not_of("0123456789abcdef") == std::string::npos;
}

static constexpr int oldRepair = 6, savedEcu = 7;
static int keyOf(Work w) { return w == Work::Repair ? oldRepair : w == Work::Ecu ? savedEcu : (int)w; }
static Work workOf(int key) { return key == oldRepair ? Work::Repair : key == savedEcu ? Work::Ecu : (Work)key; }

std::string textOf(const Car& c) {
    std::string out;
    int kinds = c.at(Work::Ecu) ? (int)Work::Repair : (int)Work::Ecu;
    for (int i = 0; i < kinds; i++) out += char('a' + std::clamp(c.level[i], 0, 25));
    return out + char('a' + std::clamp(c.seed, 0, 25)) + std::to_string((int)std::lround(std::clamp(c.damage, 0.f, 1.f) * 1000));
}

bool readCar(const std::string& s, Car& c) {
    int letters = (int)std::min(s.find_first_of("0123456789"), s.size()), kinds = letters - 1;
    if (kinds != (int)Work::Ecu && kinds != (int)Work::Repair) return false;
    c.level[(int)Work::Ecu] = 0;
    if ((int)s.size() <= kinds + 1 || (int)s.size() > kinds + 5) return false;
    for (int i = 0; i < kinds; i++) {
        c.level[i] = s[i] - 'a';
        if (c.level[i] < 0 || c.level[i] >= (int)choices((Work)i).size()) return false;
    }
    c.seed = s[kinds] - 'a';
    if (c.seed < 0 || c.seed > 25) return false;
    std::string rest = s.substr(kinds + 1);
    if (rest.find_first_not_of("0123456789") != std::string::npos) return false;
    c.damage = std::min(1.f, std::atoi(rest.c_str()) / 1000.f);
    return true;
}

std::string pack(const Book& b) {
    std::ostringstream out;
    out.precision(9);
    out << mark << ';' << b.next << ';';
    for (auto& [id, car] : b.cars)
        if (!car.plain()) out << id << ':' << textOf(car) << ',';
    for (auto& d : b.deals) out << ';' << d.number << ',' << d.car << ',' << keyOf(d.work) << ',' << d.level << ',' << d.amount << ',' << d.before << ',' << d.minute << ',' << d.sale;
    return out.str();
}

static bool readDeal(const std::string& text, Deal& d) {
    auto f = split(text, ',');
    if (f.size() != 8 || !guid(f[1])) return false;
    int work = std::atoi(f[2].c_str());
    if (work < 0 || work >= workCount) return false;
    work = (int)workOf(work);
    d.number = std::atoi(f[0].c_str()), d.car = f[1], d.work = (Work)work, d.level = std::atoi(f[3].c_str());
    d.amount = (float)std::atof(f[4].c_str()), d.before = (float)std::atof(f[5].c_str()), d.minute = std::atoi(f[6].c_str()), d.sale = f[7] == "1";
    return d.number > 0 && d.level >= 0 && d.level < (int)choices(d.work).size() && std::isfinite(d.amount) && std::isfinite(d.before) && (d.amount > 0) == d.sale;
}

bool unpack(const std::string& text, Book& out) {
    auto f = split(text, ';');
    if (f.size() < 2 || f[0] != mark) return false;
    Book b;
    b.next = std::max(1, std::atoi(f[1].c_str()));
    if (f.size() > 2)
        for (auto& one : split(f[2], ',')) {
            auto at = one.find(':');
            Car c;
            if (at != std::string::npos && guid(one.substr(0, at)) && readCar(one.substr(at + 1), c) && b.cars.size() < mostCars) b.cars[one.substr(0, at)] = c;
        }
    for (size_t i = 3; i < f.size(); i++)
        if (Deal d; readDeal(f[i], d)) b.next = std::max(b.next, d.number + 1), b.deals.push_back(d);
    out = std::move(b);
    return true;
}

std::string packShared(const std::map<int, Car>& cars, size_t room) {
    std::string out = std::string(sharedMark) + ";";
    for (auto& [id, car] : cars) {
        std::string one = std::to_string(id) + textOf(car) + ";";
        if (out.size() + one.size() > room) break;
        if (!car.plain()) out += one;
    }
    return out;
}

std::map<int, Car> unpackShared(const std::string& text) {
    std::map<int, Car> out;
    auto f = split(text, ';');
    if (f.empty() || f[0] != sharedMark) return out;
    for (size_t i = 1; i < f.size() && out.size() < mostCars; i++) {
        size_t at = f[i].find_first_not_of("0123456789");
        Car c;
        if (at != std::string::npos && at > 0 && at < 9 && readCar(f[i].substr(at), c)) out[std::atoi(f[i].c_str())] = c;
    }
    return out;
}
}
