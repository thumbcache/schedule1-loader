#include "garage.hpp"
#include "garage_drive_core.hpp"
#include "cars.hpp"
#include "market_core.hpp"
#include "npcs.hpp"
#include "style.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <utility>

namespace garage {
Options options;
static Book book;
static std::map<int, Car> friendsCars;
static Rules hostRules;
static bool loaded, host, storable;
struct Payment { bool sent = false; float age = 0; };
static std::map<int, Payment> payments;
static std::atomic<bool> guest{false};
static std::map<std::string, int> colours;
static il::Held marco, target;
static bool selling;

static std::mutex lock;
static View shown;
static std::optional<Ask> wanted;
static std::string note;
static bool noteGood = true;

static Object* bank() { return il::singleton(il::cls("ScheduleOne.Money", "MoneyManager")); }
static Object* clock() { return il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager")); }
static float balance() { return bank() ? il::value(il::call(bank(), "get_onlineBalance"), 0.f) : 0; }
static int minute() {
    int day = clock() ? il::value(il::call(clock(), "get_ElapsedDays"), 0) : 0, now = clock() ? il::value(il::call(clock(), "get_CurrentTime"), 0) : 0;
    return day * 1440 + now / 100 * 60 + now % 100;
}
static bool saving() {
    Object* manager = il::singleton(il::cls("ScheduleOne.Persistence", "SaveManager"));
    return !manager || il::value(il::call(manager, "get_IsSaving"), true);
}

Object* transformOf(Object* c) {
    Object* t = il::alive(c) ? il::call(c, "get_transform") : nullptr;
    return il::alive(t) ? t : nullptr;
}
Vec3 placeOf(Object* c) {
    Object* t = transformOf(c);
    return t ? il::value(il::call(t, "get_position"), Vec3{}) : Vec3{0, -1000, 0};
}
float apart(Vec3 a, Vec3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

std::string guidOf(Object* vehicle) {
    int off = il::alive(vehicle) ? il::offset(il::classOf(vehicle), "<GUID>k__BackingField") : 0;
    if (off <= 0) return {};
    char text[33] = {};
    bool any = false;
    for (int i = 0; i < 16; i++) {
        uint8_t b = ((const uint8_t*)vehicle + off)[i];
        snprintf(text + i * 2, 3, "%02x", b), any |= b != 0;
    }
    return any ? text : "";
}
int numberOf(Object* vehicle) { return il::alive(vehicle) ? il::value(il::call(vehicle, "get_ObjectId"), -1) : -1; }
bool ownedCar(Object* vehicle) { return il::alive(vehicle) && il::get<bool>(vehicle, "<IsPlayerOwned>k__BackingField", false); }

std::vector<Object*> vehicles() {
    Object* m = il::singleton(il::cls("ScheduleOne.Vehicles", "VehicleManager"));
    std::vector<Object*> out = il::list(m ? il::get<Object*>(m, "AllVehicles", nullptr) : nullptr);
    std::erase_if(out, [](Object* v) { return !il::alive(v); });
    return out;
}

Rules rulesNow() { return host ? Rules{options.shop, options.damage, options.chop, options.dealer} : hostRules; }

Car carOf(Object* vehicle) {
    if (host) {
        auto it = book.cars.empty() ? book.cars.end() : book.cars.find(guidOf(vehicle));
        return it == book.cars.end() ? Car{} : it->second;
    }
    auto it = friendsCars.empty() ? friendsCars.end() : friendsCars.find(numberOf(vehicle));
    return it == friendsCars.end() ? Car{} : it->second;
}
int paintOf(Object* vehicle) { return carOf(vehicle).at(Work::Paint); }

float worthOf(Object* vehicle) {
    const cars::Design* design = cars::find(cars::styleOf(vehicle));
    return design ? design->price : il::get<float>(vehicle, "vehiclePrice", 0.f);
}
std::string titleOf(Object* vehicle) {
    const cars::Design* design = cars::find(cars::styleOf(vehicle));
    return design ? design->name : il::text(il::call(vehicle, "get_VehicleName"));
}

static bool billed(const std::string& name) {
    auto all = bank() ? il::list(il::get<Object*>(bank(), "_ledger", nullptr)) : std::vector<Object*>{};
    return std::any_of(all.rbegin(), all.rend(), [&](Object* t) { return il::text(il::get<Object*>(t, "transaction_Name", nullptr)) == name; });
}
static bool charge(const std::string& bill, float amount) {
    float one = 1;
    bool ok = false;
    il::call(bank(), "CreateOnlineTransaction", {il::str(bill), &amount, &one, il::str("")}, nullptr, &ok);
    logf("garage: %s, %.0f, %s", bill.c_str(), amount, ok ? "sent" : "failed");
    return ok;
}

static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-garage.ini"; }
static std::optional<market::Book> readBook() {
    std::error_code e;
    if (!std::filesystem::exists(file(), e)) return e ? std::nullopt : std::optional<market::Book>(market::Book{});
    std::ifstream f(file());
    if (!f) return std::nullopt;
    market::Book all = market::parse(f);
    return f.bad() ? std::nullopt : std::optional<market::Book>(std::move(all));
}
static bool writeBook(const market::Book& all) {
    auto fresh = file();
    fresh += L".new";
    {
        std::ofstream f(fresh, std::ios::trunc);
        market::format(all, f);
        f.flush();
        if (!f) return false;
    }
    std::error_code e;
    std::filesystem::rename(fresh, file(), e);
    return !e;
}

void worldOpened(const std::string& key, unsigned long long worldTime) {
    auto all = readBook();
    if (!all || !bank() || !clock()) return logf("garage: closed, book readable %d", all.has_value());
    storable = writeBook(*all);
    auto it = all->find(key);
    std::string text = it == all->end() ? "" : market::current(it->second, worldTime);
    if (text.empty() || !unpack(text, book)) book = {};
    for (auto& owed : resolve(book, balance(), minute())) payments[owed.number] = {};
    loaded = true;
    logf("garage: %d cars with work or damage, %d payments still owed", (int)book.cars.size(), (int)payments.size());
}

void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime) {
    if (!loaded) return;
    settle(book, billed);
    auto all = readBook();
    storable = false;
    if (!all) return logf("garage: the book could not be read before the save");
    market::Saved& mine = (*all)[key];
    if (mine.stamp) mine.kept = std::string(market::current(mine, worldTime));
    mine.fresh = pack(book), mine.stamp = stamp;
    storable = writeBook(*all);
    if (!storable) logf("garage: the book could not be written");
}

void afterSave(const std::string& key, unsigned long long worldTime) {
    auto all = readBook();
    if (!all) return;
    auto it = all->find(key);
    if (it == all->end() || !it->second.stamp || worldTime < it->second.stamp) return;
    it->second = {it->second.fresh, "", 0};
    writeBook(*all);
}

static void say(const std::string& text, bool good) { note = text, noteGood = good; }

static Object* byNumber(int number) {
    if (number < 0) return nullptr;
    for (Object* v : vehicles())
        if (numberOf(v) == number) return v;
    return nullptr;
}

static Object* detector() {
    Object* d = il::alive(marco.object) ? il::get<Object*>(marco.object, "VehicleDetector", nullptr) : nullptr;
    return il::alive(d) ? d : nullptr;
}
static bool inShop(Object* vehicle) { return detector() && apart(placeOf(detector()), placeOf(vehicle)) < 14; }

static Answer closedNow() {
    if (!loaded || !storable) return {false, "Closed right now"};
    if (saving()) return {false, "Try again in a moment"};
    return {true, ""};
}

static Answer doWork(const Ask& a, Object* vehicle) {
    if (!options.shop) return {false, "The garage is switched off"};
    if (!ownedCar(vehicle) || !inShop(vehicle)) return {false, "The car is not in the shop"};
    if (a.work < 0 || a.work >= workCount) return {false, "Marco cannot do that"};
    std::string guid = guidOf(vehicle);
    Answer r = order(book, guid, (Work)a.work, a.level, a.price, worthOf(vehicle), balance(), minute());
    if (!r.ok || !r.number) return r;
    if (charge(billOf(book.deals.back()), -r.price) || billed(billOf(book.deals.back()))) return payments[r.number] = {true, 0}, r;
    cancel(book, r.number);
    return {false, "The payment did not work, nothing was taken"};
}

static bool gone(Object* vehicle) {
    bool ok = false;
    il::call(vehicle, "DestroyVehicle", {}, nullptr, &ok);
    return ok && (!il::alive(vehicle) || !il::value(il::call(vehicle, "get_IsSpawned"), true));
}

static Answer doScrap(const Ask& a, Object* vehicle) {
    if (!options.chop) return {false, "Nobody buys cars here right now"};
    std::string name = titleOf(vehicle);
    Answer r = scrap(book, guidOf(vehicle), lookAt(vehicle), a.price, balance(), minute());
    if (!r.ok) return r;
    release(vehicle);
    if (!gone(vehicle)) return cancel(book, r.number), logf("garage: the car could not be taken away"), Answer{false, "They could not take this car"};
    logf("garage: a stolen %s was sold for parts, %.0f", name.c_str(), r.price);
    payments[r.number] = {charge(billOf(book.deals.back()), r.price), 0};
    return r;
}

static void hitOn(Object* vehicle, float change) {
    if (!options.damage || !loaded || !ownedCar(vehicle) || !il::get<bool>(vehicle, "_isOccupied", false)) return;
    std::string guid = guidOf(vehicle);
    if (guid.empty() || (!book.cars.count(guid) && book.cars.size() >= 300)) return;
    Car& car = book.cars[guid];
    int was = wear(car.damage);
    strike(car, change);
    if (wear(car.damage) != was) logf("garage: a car is damaged, %.0f percent", car.damage * 100);
    if (car.plain()) book.cars.erase(guid);
}

void struck(Object* vehicle, float change) {
    if (host) return hitOn(vehicle, change);
    ask({0, "hit", numberOf(vehicle), 0, (int)std::lround(std::min(change, 60.f) * 100), 0});
}

static Answer take(const Ask& a) {
    Object* vehicle = byNumber(a.vehicle);
    if (a.kind == "hit") return hitOn(vehicle, std::clamp(a.level / 100.f, 0.f, 60.f)), Answer{};
    if (!vehicle) return {false, "The car is gone"};
    Answer open = closedNow();
    if (!open.ok) return open;
    return a.kind == "scrap" ? doScrap(a, vehicle) : doWork(a, vehicle);
}

static void collect(float dt) {
    std::erase_if(payments, [&](auto& one) {
        auto& [number, p] = one;
        auto d = std::find_if(book.deals.begin(), book.deals.end(), [&](const Deal& x) { return x.number == number; });
        if (d == book.deals.end()) return true;
        if (saving()) return false;
        if (p.age += dt; p.sent && p.age < 30) return false;
        if (p.sent) return logf("garage: %s never showed up in the bank, it is closed", billOf(*d).c_str()), expire(book, number, balance());
        if (p.age < 2) return false;
        p = {charge(billOf(*d), d->amount), 0};
        return false;
    });
}

static void watchPaint(const std::vector<Object*>& all) {
    for (Object* v : all) {
        std::string guid = book.cars.empty() ? "" : guidOf(v);
        auto car = book.cars.find(guid);
        if (car == book.cars.end()) continue;
        int now = il::value(il::call(v, "get_OwnedColor"), -1);
        auto [seen, fresh] = colours.try_emplace(guid, now);
        if (fresh || seen->second == now) continue;
        seen->second = now;
        car->second.level[(int)Work::Paint] = 0;
        if (car->second.plain()) book.cars.erase(car);
    }
}

static std::string sharedText(const std::vector<Object*>& all) {
    std::map<int, Car> cars;
    for (Object* v : all)
        if (Car c = carOf(v); !c.plain() && ownedCar(v) && numberOf(v) >= 0) cars[numberOf(v)] = c;
    std::string rules = std::string(options.shop && storable ? "s" : "-") + (options.damage ? "d" : "-") + (options.chop ? "c" : "-") + (options.dealer ? "n" : "-");
    return loaded ? rules + "|" + packShared(cars, 3000) : "";
}

static void serve(const std::vector<Object*>& all, float dt) {
    if (settle(book, billed)) logf("garage: a payment went through");
    collect(dt);
    for (auto& a : asked()) {
        Answer r = take(a);
        if (a.kind != "hit") reply(a.who, (r.ok ? "+" : "-") + r.text);
    }
    watchPaint(all);
    static float quiet;
    if ((quiet += dt) > 1 && shareable()) quiet = 0, share(sharedText(all));
}

static void listen() {
    if (std::string text; receive(text)) {
        bool known = text.size() > 5 && text[4] == '|';
        hostRules = known ? Rules{text[0] == 's', text[1] == 'd', text[2] == 'c', text[3] == 'n'} : Rules{};
        friendsCars = known ? unpackShared(text.substr(5)) : std::map<int, Car>{};
    }
    if (std::string text; answer(text)) {
        say(text.substr(1), text[0] == '+');
        if (!view().open) weapons::say(text.substr(1) + ".");
    }
}

static void obey() {
    std::optional<Ask> w;
    {
        std::lock_guard g(lock);
        w = std::exchange(wanted, std::nullopt);
    }
    if (!w) return;
    if (!host) return ask(*w), say("Asking the host", true);
    Answer r = take(*w);
    say(r.text, r.ok);
    if (r.ok && w->kind == "scrap") closeScreen(), weapons::say("Sold for parts. The money is on your card.");
}

static void findMarco() {
    static DWORD tried;
    if (marco.object || GetTickCount() - tried < 2000) return;
    tried = GetTickCount();
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.NPCs", "NPCManager"), "NPCRegistry", &all);
    Class* type = il::cls("ScheduleOne.NPCs.CharacterClasses", "Marco");
    for (Object* n : il::list(all))
        if (il::alive(n) && type && il::isA(n, type)) {
            marco.set(n);
            return logf("garage: Marco takes work %s", npcs::addChoice(n, "Can you work on my car?") ? "ok" : "failed");
        }
}

static void explain() {
    if (!rulesNow().shop) return weapons::say(host ? "The garage is switched off in the settings." : "The garage only works when the host has it.");
    weapons::say("Drive your car into the shop. The garage opens by itself.");
}

View view() {
    std::lock_guard g(lock);
    return shown;
}
void press(const std::string& kind, int work, int level, float price) {
    std::lock_guard g(lock);
    if (shown.open) wanted = Ask{0, kind, shown.vehicle, work, level, price};
}
void show(int work, int level) {
    std::lock_guard g(lock);
    if (shown.open) shown.work = work, shown.level = level;
}
void closeScreen() {
    std::lock_guard g(lock);
    shown.open = false;
}

static void publish() {
    if (!view().open) return target.set(nullptr);
    Object* car = target.object;
    if (!il::alive(car) || !ownedCar(car)) return closeScreen();
    View v;
    v.open = true, v.sale = selling, v.vehicle = numberOf(car), v.name = titleOf(car), v.car = carOf(car), v.balance = balance(), v.worth = worthOf(car);
    v.ready = host ? closedNow().ok && book.deals.empty() : selling ? hostRules.chop : hostRules.shop;
    Object* storage = il::get<Object*>(car, "Storage", nullptr);
    v.slots = il::alive(storage) ? il::get<int>(storage, "SlotCount", 0) : 0;
    v.note = note, v.good = noteGood;
    if (selling) {
        Answer may = mayScrap(lookAt(car));
        v.price = may.price;
        if (!may.ok) v.ready = false, v.note = may.text, v.good = false;
    }
    std::lock_guard g(lock);
    v.work = shown.work, v.level = shown.level;
    if (shown.open) shown = v;
}

void openScreen(Object* vehicle, bool sale) {
    target.set(vehicle), selling = sale;
    say("", true);
    {
        std::lock_guard g(lock);
        shown = {}, shown.open = true, shown.sale = sale, wanted.reset();
    }
    publish();
}

static void load() {
    std::ifstream f(std::filesystem::path(gameDir()) / L"leet-garage-options.ini");
    for (std::string line; std::getline(f, line);)
        for (auto [name, value] : {std::pair{"dealer", &options.dealer}, {"shop", &options.shop}, {"damage", &options.damage}, {"chop", &options.chop}})
            if (line.rfind(std::string(name) + "=0", 0) == 0) *value = false;
}
static void save() {
    std::ofstream(std::filesystem::path(gameDir()) / L"leet-garage-options.ini")
        << "dealer=" << options.dealer << "\nshop=" << options.shop << "\ndamage=" << options.damage << "\nchop=" << options.chop << '\n';
}

static void menu() { hookDealer(), hookDamage(), hookSearch(); }

static void leave() {
    driveLeave(), closeScreen(), guest = false;
    fitLeave(), dealerLeave(), chopLeave(), clearShare(), npcs::dropChoices();
    marco.set(nullptr), target.set(nullptr);
    book = {}, friendsCars.clear(), hostRules = {}, payments.clear(), colours.clear();
    loaded = storable = false;
}

static void enter(const Frame& f) {
    leave();
    menu();
    host = f.host, guest = !f.host;
    dealerEnter(host);
}

static Car trialNow(const Car& own) {
    View v = view();
    return v.open && !v.sale ? trialOf(own, v.work, v.level) : own;
}

static void tryOn() {
    static int work = -1, level = -1;
    View v = view();
    int w = v.open ? v.work : -1, l = v.open ? v.level : -1;
    if (w == work && l == level) return;
    work = w, level = l;
    if (il::alive(target.object)) fit(target.object, trialNow(carOf(target.object)));
}

static void tick(const Frame& f) {
    static float wait;
    if (f.host != host) enter(f);
    findMarco();
    if (il::alive(marco.object) && npcs::choicePicked(marco.object)) explain();
    driveTick(f);
    tryOn();
    chopTick(f);
    obey();
    if ((wait += f.dt) < 0.4f) return;
    float dt = std::exchange(wait, 0.f);
    auto all = vehicles();
    if (host && loaded) serve(all, dt);
    if (!host) listen();
    for (Object* v : all) {
        Car car = ownedCar(v) ? carOf(v) : Car{};
        fit(v, v == target.object ? trialNow(car) : car), trunkText(v, car);
    }
    publish();
}

static void settings() {
    struct Row { const char *name, *about; std::atomic<bool>* value; };
    for (auto& r : {Row{"New cars at the dealer", "Jeremy sells them behind \"Anything more special?\".", &options.dealer},
                    Row{"Garage at the body shop", "Drive into Marco's shop and it opens by itself. Work you paid for is kept when this is off.", &options.shop},
                    Row{"Car damage", "Hard hits leave marks and cost a little speed. Marco repairs them.", &options.damage},
                    Row{"Chop shop at the car yard", "Sell stolen cars for parts at the work table.", &options.chop}}) {
        bool on = *r.value;
        if (ui::gameTick(r.name, on)) *r.value = on, save();
        ui::hintText(r.about);
    }
    if (guest) ui::hintText("In a shared game the host's choice counts.");
}

static bool covers() { return view().open || driveBusy(); }

static void demo() {
    static bool begun;
    if (std::exchange(begun, true)) return;
    char text[8] = "";
    GetEnvironmentVariableA("LEET_GARAGE", text, sizeof text);
    if (!*text) return;
    View v;
    v.open = v.ready = true, v.sale = *text == '2', v.name = v.sale ? "Hounddog" : "Ironside 67", v.vehicle = 4, v.slots = 8, v.balance = 6240, v.worth = 19000, v.price = 3355;
    if (*text == '3') v.work = (int)Work::Paint, v.level = 4;
    if (*text == '4') v.work = (int)Work::Engine, v.level = 3;
    if (*text == '5') v.work = (int)Work::Ecu, v.level = 2;
    v.car.level[(int)Work::Paint] = 5, v.car.level[(int)Work::Engine] = 1, v.car.level[(int)Work::Stash] = 1, v.car.damage = 0.42f;
    std::lock_guard g(lock);
    shown = v;
}
}

extern const Module garageModule{.name = "Garage", .load = garage::load, .menu = garage::menu, .enter = garage::enter, .tick = garage::tick, .leave = garage::leave, .draw = garage::draw, .settings = garage::settings, .covers = garage::covers, .close = garage::closeScreen, .demo = garage::demo};
