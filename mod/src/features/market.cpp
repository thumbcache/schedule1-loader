#include "market.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "inventory.hpp"
#include "inventory_slot.hpp"
#include "places.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <random>
#include <utility>

namespace market {
static Board board;
static bool loaded, host, storable;
static std::mutex lock;
static std::shared_ptr<const View> shared = std::make_shared<View>();
static std::optional<Ask> wanted;
static std::string note;
static bool noteGood = true;

std::shared_ptr<const View> view() {
    std::lock_guard g(lock);
    return shared;
}
void order(const std::string& id, float price) {
    std::lock_guard g(lock);
    wanted = Ask{0, id, price};
}

bool hotCar(Object* car) { return loaded && isHotCar(board, car, host); }

static int day();
void stolen(Object* car) {
    if (host && loaded) stealCar(board, car, day());
}

static Object* bank() { return il::singleton(il::cls("ScheduleOne.Money", "MoneyManager")); }
static Object* clock() { return il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager")); }
static float balance() { return bank() ? il::value(il::call(bank(), "get_onlineBalance"), 0.f) : 0; }
static int day() { return clock() ? il::value(il::call(clock(), "get_ElapsedDays"), 0) : 0; }
static int minute() {
    int now = clock() ? il::value(il::call(clock(), "get_CurrentTime"), 0) : 0;
    return day() * 1440 + now / 100 * 60 + now % 100;
}
static bool saving() {
    Object* manager = il::singleton(il::cls("ScheduleOne.Persistence", "SaveManager"));
    return !manager || il::value(il::call(manager, "get_IsSaving"), true);
}

static void say(const std::string& text, bool good) { note = text, noteGood = good; }

static bool billed(const std::string& name) {
    auto all = bank() ? il::list(il::get<Object*>(bank(), "_ledger", nullptr)) : std::vector<Object*>{};
    return std::any_of(all.rbegin(), all.rend(), [&](Object* t) { return il::text(il::get<Object*>(t, "transaction_Name", nullptr)) == name; });
}

static bool charge(const Order& o) {
    float amount = -o.paid, one = 1;
    bool ok = false;
    il::call(bank(), "CreateOnlineTransaction", {il::str(billOf(o)), &amount, &one, il::str("")}, nullptr, &ok);
    return ok;
}

static Answer take(const Ask& a) {
    if (!loaded || !storable) return {false, "Closed right now"};
    if (!weapons::contentOpen()) return {false, "Closed while players have different mod versions"};
    if (saving()) return {false, "Try again in a moment"};
    if (const Good* g = goodOf(a.id); g && g->kind == Kind::Car && places::bays().empty()) return {false, "Nobody can bring cars right now"};
    Answer r = buy(board, a.who, a.id, 1, a.price, balance(), minute());
    if (!r.ok) return r;
    bool ok = charge(board.orders.back());
    logf("market: order %d, %s for %.0f, charge %s", r.number, a.id.c_str(), r.price, ok ? "sent" : "failed");
    if (ok || billed(billOf(board.orders.back()))) return r;
    cancel(board, r.number);
    return {false, "The payment did not work, nothing was taken"};
}

struct Drop { Object* storage; std::string name; };
static Drop findDrop(const Frame& f) {
    Object* t = il::alive(f.player) ? il::call(f.player, "get_transform") : nullptr;
    Vec3 at = t ? il::value(il::call(t, "get_position"), Vec3{}) : Vec3{};
    Object* drop = il::callStatic(il::cls("ScheduleOne.Economy", "DeadDrop"), "GetRandomEmptyDrop", {&at});
    Object* storage = il::alive(drop) ? il::get<Object*>(drop, "Storage", nullptr) : nullptr;
    return {il::alive(storage) ? storage : nullptr, il::alive(drop) ? il::text(il::call(drop, "get_Name")) : ""};
}

struct Parked { il::Held slot; int number = 0; std::string id, drop; float age = 0; };
static Parked parked;
static il::Held openDrop;
static std::string openName;
static int openFor;

static bool holds(Object* slot, const std::string& id) {
    Object* item = slot ? il::call(slot, "get_ItemInstance") : nullptr;
    return item && weapons::idOf(item) == id;
}

static void landed(Order& o, const std::string& drop) {
    if (!deliver(o, drop)) return;
    openDrop.set(nullptr), openFor = 0;
    logf("market: order %d is at %s", o.number, o.drop.c_str());
}

static bool settleParked(float dt) {
    if (!parked.slot.object) return true;
    bool there = holds(parked.slot.object, parked.id);
    if (!there && (parked.age += dt) < 20) return false;
    for (auto& o : board.orders)
        if (there && o.number == parked.number) landed(o, parked.drop);
    parked.slot.set(nullptr), parked = {};
    return true;
}

static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-market.ini"; }
static std::optional<Book> readBook() {
    std::error_code e;
    if (!std::filesystem::exists(file(), e)) return e ? std::nullopt : std::optional<Book>(Book{});
    std::ifstream f(file());
    if (!f) return std::nullopt;
    Book book = parse(f);
    return f.bad() ? std::nullopt : std::optional<Book>(std::move(book));
}
static bool writeBook(const Book& book) {
    auto fresh = file();
    fresh += L".new";
    {
        std::ofstream f(fresh, std::ios::trunc);
        format(book, f);
        f.flush();
        if (!f) return false;
    }
    std::error_code e;
    std::filesystem::rename(fresh, file(), e);
    return !e;
}

void worldOpened(const std::string& key, unsigned long long worldTime) {
    auto book = readBook();
    if (!book || !bank() || !clock()) return logf("market: closed, state readable %d, bank %d, clock %d", book.has_value(), bank() != nullptr, clock() != nullptr);
    storable = writeBook(*book);
    auto it = book->find(key);
    std::string text = it == book->end() ? "" : current(it->second, worldTime);
    bool known = !text.empty() && unpack(text, board);
    if (!known) board = {}, board.seed = std::random_device{}() | 1u;
    int dropped = resolve(board, balance(), minute());
    loaded = true;
    logf("market: %s, %d orders, %d dropped that this world never paid for", known ? "state read" : "new", (int)board.orders.size(), dropped);
}

void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime) {
    if (!loaded) return;
    settle(board, billed);
    settleParked(0);
    auto book = readBook();
    storable = false;
    if (!book) return logf("market: state could not be read before the save");
    Saved& mine = (*book)[key];
    if (mine.stamp) mine.kept = std::string(current(mine, worldTime));
    mine.fresh = pack(board), mine.stamp = stamp;
    storable = writeBook(*book);
    if (!storable) logf("market: state could not be written");
}

void afterSave(const std::string& key, unsigned long long worldTime) {
    auto book = readBook();
    if (!book) return;
    auto it = book->find(key);
    if (it == book->end() || !it->second.stamp || worldTime < it->second.stamp) return;
    it->second = {it->second.fresh, "", 0};
    writeBook(*book);
}

static void place(Order& o) {
    Object* def = weapons::findDefinition(o.rest[0].id);
    int count = o.rest[0].count;
    Object* item = def ? il::call(def, "GetDefaultInstance", {&count}) : nullptr;
    if (!item) return;
    void* pinned = il::pin(item);
    for (Object* slot : il::list(il::call(openDrop.object, "get_ItemSlots"))) {
        if (!slot || il::call(slot, "get_ItemInstance") || il::value(il::call(slot, "get_IsLocked"), true)) continue;
        bool internal = false;
        il::call(slot, "SetStoredItem", {item, &internal});
        if (holds(slot, o.rest[0].id)) landed(o, openName);
        else parked.slot.set(slot), parked.number = o.number, parked.id = o.rest[0].id, parked.drop = openName, parked.age = 0;
        il::unpin(pinned);
        return;
    }
    il::unpin(pinned);
    openDrop.set(nullptr), openFor = 0;
}

static void deliveries(const Frame& f, float dt) {
    static float wait;
    if (!settleParked(dt) || (wait -= dt) > 0) return;
    auto ready = due(board, minute());
    if (ready.empty()) return;
    auto next = std::find_if(ready.begin(), ready.end(), [](Order* o) { return goodOf(o->good)->kind != Kind::Car || !yardFull(); });
    if (next == ready.end()) return void(wait = 3);
    Order& o = **next;
    if (const Good& g = *goodOf(o.good); g.kind == Kind::Car) {
        wait = 3;
        if (dropCar(carOf(g))) landed(o, yardName);
        return;
    }
    if (openFor != o.number || !il::alive(openDrop.object)) {
        Drop d = findDrop(f);
        if (!d.storage) return void(wait = 5);
        openDrop.set(d.storage), openName = d.name, openFor = o.number;
    }
    place(o);
}

static void serve(const Frame& f, float dt) {
    static float quiet;
    bool open = weapons::contentOpen() && !saving();
    if (roll(board, day())) logf("market: new stock, %d offers", (int)offers(board).size());
    if (settle(board, billed)) logf("market: a payment went through");
    for (auto& a : asked()) {
        Answer r = take(a);
        reply(a.who, (r.ok ? "+" : "-") + r.text);
    }
    if (open) deliveries(f, dt);
    tidy(board);
    if ((quiet += dt) > 1) quiet = 0, share(forFriends(board));
}

static std::string statusOf(const Order& o, int now) {
    if (o.state == State::Paying) return "Waiting for the payment";
    if (o.state == State::Done) return "Pick up at " + o.drop;
    if (!o.drop.empty()) return "Part of it is at " + o.drop;
    int hours = std::max(1, (o.ready - now + 59) / 60);
    if (now >= o.ready && goodOf(o.good)->kind == Kind::Car) return "Waiting for room at the car yard";
    return now >= o.ready ? "Waiting for an empty dead drop" : "Arrives in about " + std::to_string(hours) + (hours == 1 ? " hour" : " hours");
}

static void publish() {
    View v;
    v.ready = loaded && (storable || !host) && weapons::contentOpen(), v.balance = balance(), v.days = daysLeft(day()), v.note = note, v.good = noteGood;
    for (auto& o : offers(board)) {
        Object* def = weapons::findDefinition(o.good->id);
        if (o.good->kind != Kind::Crate && o.good->kind != Kind::Car && !def) continue;
        v.stock.push_back({o.good->id, o.good->name, o.good->about, def ? inv::iconOf(nullptr, def) : o.good->kind == Kind::Car ? o.good->id : "", o.good->kind, o.left, o.price, detailsOf(*o.good)});
    }
    int now = minute();
    for (auto o = board.orders.rbegin(); o != board.orders.rend(); ++o) v.parcels.push_back({goodOf(o->good)->name, statusOf(*o, now), o->state == State::Done});
    auto fresh = std::make_shared<const View>(std::move(v));
    std::lock_guard g(lock);
    shared = fresh;
}

static void announce() {
    static std::map<int, State> seen;
    static bool first = true;
    if (!loaded) return void((seen.clear(), first = true));
    for (auto& o : board.orders) {
        auto [it, fresh] = seen.try_emplace(o.number, o.state);
        if (!first && o.state == State::Done && (fresh || it->second != State::Done)) weapons::say("Your order is at " + o.drop + ".");
        it->second = o.state;
    }
    first = false;
}

static void obey() {
    std::optional<Ask> w;
    {
        std::lock_guard g(lock);
        w = std::exchange(wanted, std::nullopt);
    }
    if (!w) return;
    if (!host) return ask(w->id, w->price), say("Asking the host", true);
    w->who = me();
    Answer r = take(*w);
    say(r.text, r.ok);
}

static void enter(const Frame& f) {
    board = {}, loaded = storable = false, host = f.host;
    say("", true);
}

static void tick(const Frame& f) {
    static float wait;
    phoneTick(f);
    lookTick(f);
    obey();
    if ((wait += f.dt) < 0.5f) return;
    float dt = std::exchange(wait, 0.f);
    if (host && loaded) serve(f, dt);
    if (!host && receive(board)) loaded = true;
    if (loaded) carsTick(board, host, weapons::contentOpen() && !saving(), day(), dt);
    if (std::string text; !host && answer(text)) say(text.substr(1), text[0] == '+');
    announce();
    if (screen().open) publish();
}

static void leave() {
    loaded = false;
    announce();
    parked.slot.set(nullptr), parked = {};
    openDrop.set(nullptr), openFor = 0;
    carsLeave(), phoneLeave(), lookLeave(), clearShare();
}

static bool covers() { return screen().open; }
}

extern const Module marketModule;
const Module marketModule{.name = "market", .enter = market::enter, .tick = market::tick, .leave = market::leave, .draw = market::draw, .covers = market::covers, .close = market::closeApp};
