#include "roulette.hpp"
#include "backroom.hpp"
#include "fights.hpp"
#include "fights_vault.hpp"
#include "gangs.hpp"
#include "roulette_side.hpp"
#include "servers.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <random>

namespace roulette {
Options options;
static constexpr float cameNear = 34, wentAway = 46;

namespace {
struct Desk {
    nights::Vault vault;
    nights::Prompt seat;
    Table table;
    Outcome outcome;
    std::shared_ptr<const Path> path;
    Cloth cloth;
    Countdown call;
    Side side;
    Slip spun;
    std::vector<ChipPose> poses;
    float since = 0, breath = 0, home = 9;
    int hover = -1;
    bool nearby = false, up = false, playing = false, dealer = false, held = false, flying = false, live = false;
    Desk(const wchar_t* file, const char* name) : vault{file, name} {}
    Moment moment() const { return momentAt(playing && path, since, path ? path->landed : 0); }
};
}
static Desk* desks = new Desk[2]{{L"leet-roulette.ini", "roulette"}, {L"leet-roulette-high.ini", "high roulette"}};
static std::mutex lock;
static View& shared = *new View;
static std::vector<Order>& actions = *new std::vector<Order>;
static Pointer pointer;
static P3 follow;
static std::string &words = *new std::string, &note = *new std::string;
static float told, noteTime;
static std::atomic<int> seated{-1};
static std::atomic<bool> dirty{false}, demoOnly{false}, returning{false};
static bool inWorld;
static float inWorldFor;

static std::filesystem::path optionFile() { return std::filesystem::path(gameDir()) / L"leet-roulette-options.ini"; }
static void load() {
    std::ifstream f(optionFile());
    for (std::string line; std::getline(f, line);)
        if (line == "on=0") options.on = false;
}
static void save() { std::ofstream(optionFile()) << "on=" << options.on << '\n'; }

static void fresh(Desk& d) {
    d.outcome = {}, d.path.reset(), d.cloth.reset(), d.spun.clear(), d.call.stop(), d.side.wipe();
    d.since = 0, d.home = 9, d.hover = -1, d.playing = d.held = d.flying = false;
}

void worldOpened(const std::string& key, unsigned long long worldTime) {
    for (int i = 0; i < 2; i++) {
        Desk& d = desks[i];
        d.table = {}, fresh(d);
        d.vault.open(key, worldTime, [&](const std::string& text) { return unpack(text, d.table); });
    }
}
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime) {
    for (int i = 0; i < 2; i++) desks[i].vault.before(key, stamp, worldTime, pack(desks[i].table));
}
void afterSave(const std::string& key, unsigned long long worldTime) {
    for (int i = 0; i < 2; i++) desks[i].vault.after(key, worldTime);
}

static uint64_t chance() {
    static std::random_device source;
    return (uint64_t)source() << 32 ^ source();
}
static int timeNow() { return il::value(il::call(il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager")), "get_CurrentTime"), 1200); }

static void say(const Answer& a) {
    if (!a.ok && !a.text.empty()) words = a.text, told = 3.5f;
}

static void launch(Desk& d, int number, uint64_t seed) {
    float rotor = (d.path ? d.path->at(d.since).rotor : idleSpeed * d.since) + idleSpeed * leadIn;
    d.path = std::make_shared<const Path>(run(number, seed, rotor));
    d.playing = true, d.held = d.dealer, d.since = -leadIn, d.outcome = {};
}

static void start(Desk& d, int i, bool opened) {
    if (!opened) return say({false, 0, "The tables are closed."});
    if (!d.vault.ready()) return say({false, 0, "The table is not ready yet."});
    if (d.playing) return say({false, 0, "Wait until the table is clear."});
    Answer a = spin(d.table, limits[i], gangs::cashNow(), chance());
    say(a);
    if (!a.ok) return;
    d.call.stop();
    if (a.take) game::addCash(-(float)a.take);
    launch(d, d.table.round.number, d.table.round.seed);
    d.spun = d.table.round.bets, told = 0;
    logf("roulette: %d on table %d", a.take, i);
}

static void guestsAlone(const Frame& f, Desk& d, int i) {
    if (!d.live && !d.playing && !d.side.bets().empty()) d.side.wipe();
    if (!d.live || !d.side.step(f.dt, f.paused || nights::saving() || d.playing || d.table.round.on, seated == i, limits[i])) return;
    uint64_t seed = chance();
    d.spun.clear(), launch(d, numberFrom(seed), seed);
    logf("roulette: a round for the guests on table %d", i);
}

static Eye tableEye(const Pointer& p, const Desk& d) {
    static Pointer known;
    static Eye cloth;
    if (!cloth.at.y || known.aspect != p.aspect || known.top != p.top || known.bottom != p.bottom) known = p, cloth = clothEye(p.aspect, p.top, p.bottom);
    Moment m = d.moment();
    if (m.wheel <= 0) return cloth;
    Sample s{0, std::atan2(follow.z, follow.x), length(follow), 0};
    return between(cloth, wheelEye(p.aspect, s, (d.since - d.path->landed + 1.6f) / 2), m.wheel);
}

static void obey(bool opened, const Eye& eye, const Pointer& p) {
    std::vector<Order> now;
    {
        std::lock_guard g(lock);
        now.swap(actions);
    }
    int i = seated;
    if (i < 0 || nights::saving()) return;
    Desk& d = desks[i];
    for (auto& o : now) {
        if (o.verb == "spin") start(d, i, opened);
        else if (d.playing) say({false, 0, "Wait until the table is clear."});
        else say(change(d.table, limits[i], d.call, o.verb, spotUnder(eye, p.aspect, o.x, o.y), o.amount));
    }
}

static void count(const Frame& f, bool opened, bool settled) {
    int i = seated;
    if (i < 0) return;
    Desk& d = desks[i];
    bool waiting;
    {
        std::lock_guard g(lock);
        waiting = !actions.empty();
    }
    if (d.call.step(f.dt, f.paused || nights::saving() || d.playing || d.table.round.on || waiting || !settled || game::menuOpen())) start(d, i, opened);
}

static void finish(Desk& d, int i) {
    if (!d.table.round.on || nights::saving() || (d.playing && d.since < d.path->landed + 0.7f)) return;
    Outcome o{true, d.table.round.number, 0, sum(d.table.round.bets), d.table.round.bets};
    o.paid = settle(d.table);
    if (o.paid) game::addCash((float)o.paid);
    d.outcome = o;
    logf("roulette: %d came up on table %d, %d paid", o.number, i, o.paid);
    if (!i && o.paid > o.staked) backroom::tableWon((float)(o.paid - o.staked));
}

static void giveBack(Desk& d) {
    if (!d.table.owed || inWorldFor < 5 || nights::saving()) return;
    int owed = takeOwed(d.table);
    game::addCash((float)owed);
    logf("roulette: %d from an unfinished spin paid", owed);
    std::lock_guard g(lock);
    note = "The last spin was played out. You get " + ui::money((float)owed), noteTime = 7;
}

static void prompt(const Frame& f, Desk& d, int i, bool opened) {
    if (!d.up) return d.seat.remove();
    if (!il::alive(d.seat.interact.object)) {
        Vec3 at;
        float yaw = 0;
        if (!deskPlace(i, at, yaw)) return;
        bool turned = std::fabs(std::sin(yaw * 0.01745329f)) > 0.7f;
        Desk3 space;
        deskSpace(i, space);
        Vec3 size{made.halfLong * 2 * space.scale, 0.5f, made.halfDeep * 2 * space.scale};
        if (turned) std::swap(size.x, size.z);
        bool ok = d.seat.make(i ? "leet high roulette" : "leet roulette", at + Vec3{0, 1.08f, 0}, size, 2.8f);
        logf("roulette: seat %d %s", i, ok ? "ok" : "failed");
    }
    d.seat.say(!f.host ? "Roulette, only the host can play for now" : !opened ? "Roulette, open 4 pm to 5 am" : i ? "Play roulette, $500 to $5,000" : "Play roulette, $10 to $1,000");
    if (!d.seat.used(f, seated < 0 && !seatBusy())) return;
    if (!f.host || !opened) return d.seat.refused(f.host ? "closed" : "not the host");
    if (!d.vault.ready()) return d.seat.refused("the state file is not ready");
    {
        std::lock_guard g(lock);
        actions.clear();
    }
    d.call.stop(), told = 0, seated = i;
}

static void show(bool opened, const Eye& eye, bool settled) {
    int i = seated;
    if (i < 0) return;
    Desk& d = desks[i];
    if (d.playing && d.since > d.path->landed) d.outcome = {true, d.path->number, payOf(d.spun, d.path->number), sum(d.spun), d.spun};
    View v{i, d.hover, d.table, d.outcome, d.moment(), eye, settled, opened, gangs::cashNow(), told, d.call.left, words};
    std::lock_guard g(lock);
    shared = std::move(v);
}

static P3 ballNow(Desk& d, bool dealer, P3 hand) {
    float angle = d.path && !d.path->samples.empty() ? d.path->samples.front().angle : throwFrom;
    bool held = d.playing ? d.held && dealer : dealer;
    if (d.playing && d.since >= 0) return d.home = 0, ballAt(d.path->at(d.since));
    if (d.playing) return ballBefore(d.since, angle, hand, held);
    P3 rest = held ? hand : ballBefore(-leadIn, angle, {}, false);
    if (d.home >= 1 || !d.path) return rest;
    float part = ease(d.home);
    return mix(ballAt(d.path->at(d.since)), rest, part) + P3{0, 0.14f * std::sin(3.14159265f * part), 0};
}

static void hear(Desk& d, int i, const Desk3& space, float dt) {
    if (int landed = d.cloth.landedNow()) sound(Noise::Chip, vec(space.out({0.2f, 0, 0})), 0.55f, 1 + 0.03f * (float)(landed % 4));
    float speed = 0;
    bool rolls = d.playing && d.since > 0 && d.since < d.path->landed;
    if (rolls) {
        Sample a = d.path->at(d.since - 1 / 60.f), b = d.path->at(d.since);
        speed = std::fabs(b.angle - a.angle) * 60 * b.radius;
        float lift = b.height - bowl(b.radius), before = a.height - bowl(a.radius);
        if (d.flying && lift < 0.0012f && before > lift) sound(Noise::Tick, vec(space.out(ballAt(b))), std::clamp(0.25f + speed * 0.3f, 0.3f, 0.8f), 1);
        d.flying = lift > 0.002f;
    }
    if (d.playing && d.since >= d.path->landed && d.since - dt < d.path->landed) sound(Noise::Drop, vec(space.out(ballAt(d.path->at(d.since)))), 0.6f, 1);
    rolling(i, rolls, vec(space.out({made.wheelX, made.wheelHigh, made.wheelZ})), speed);
}

static void dress(const Frame& f, Desk& d, int i) {
    Desk3 space;
    if (!deskSpace(i, space)) return;
    Moment m = d.moment();
    if (d.playing && m.stage == Stage::Betting) d.playing = false, d.cloth.reset(), d.side.clear(), m = {};
    if (!d.playing) d.side.trim(d.table.slip, limits[i]);
    std::vector<Pile> side = d.side.piles();
    if (!d.playing) d.cloth.sync(d.table.slip, limits[i], side);
    else if (m.stage != Stage::Clearing) d.cloth.sync(d.spun, limits[i], side);
    else if (!d.cloth.clearing()) d.cloth.settle(d.spun, d.path->number, payOf(d.spun, d.path->number), limits[i], side);
    d.cloth.step(std::min(f.dt, 0.05f));
    d.cloth.poses(d.poses);
    Showing s;
    s.hover = seated == i && !d.playing ? d.hover : -1;
    if (m.marker > 0) {
        float away = d.cloth.clearing() ? ease((d.cloth.clearTime - 1.9f) / 0.35f) : 0;
        s.number = d.path->number, s.marker = 1 - away, s.markerHigh = d.cloth.top(s.number) + 0.12f * (1 - m.marker) + 0.15f * away;
        if (away >= 1) s.number = -1;
    }
    propsTick(i, d.poses, s);
    hear(d, i, space, f.dt);
}

static void enter(const Frame& f) {
    for (int i = 0; i < 2; i++) {
        Desk& d = desks[i];
        if (!f.host) d.vault.close();
        if (!d.vault.loaded) d.table = {};
        fresh(d), d.nearby = d.up = d.live = false;
    }
    inWorld = true, inWorldFor = told = 0, seated = -1;
}

static void leave() {
    inWorld = false, seated = -1;
    seatLeave(), silence(), returning = false;
    for (int i = 0; i < 2; i++) {
        Desk& d = desks[i];
        d.vault.close(), d.seat.remove();
        clearCroupier(i);
        d.table = {}, fresh(d), d.up = d.nearby = d.live = false;
    }
    forgetProps(), clearDesks();
    std::lock_guard g(lock);
    actions.clear(), shared = {}, noteTime = 0;
}

static bool near_(Desk& d, int i, Vec3 me, float& away) {
    Vec3 at;
    float yaw = 0;
    if (!deskPlace(i, at, yaw)) return false;
    away = std::hypot(me.x - at.x, me.z - at.z);
    return d.nearby = away < (d.nearby ? wentAway : cameNear);
}

static void sit(const Frame& f, bool opened) {
    Pointer p;
    {
        std::lock_guard g(lock);
        p = pointer;
    }
    int i = seated;
    for (int k = 0; k < 2; k++)
        if (k != i) desks[k].call.stop();
    Eye eye, target;
    if (i >= 0) {
        Desk& d = desks[i];
        P3 at;
        if (d.playing) {
            Sample s = d.path->at(d.since);
            at = {std::cos(s.angle) * s.radius, 0, std::sin(s.angle) * s.radius};
        }
        follow = mix(follow, at, 1 - std::exp(-f.dt * 5));
        target = tableEye(p, d);
    }
    bool on = seatTick(f, i, target, eye);
    returning = seatBusy();
    if (i < 0) return;
    Desk& d = desks[i];
    if (!on) return d.call.stop(), void(seated = -1);
    bool settled = std::fabs(length(eye.at - target.at)) < 0.01f;
    d.hover = p.on && settled && !d.playing ? spotUnder(eye, p.aspect, p.x, p.y) : -1;
    if (settled) obey(opened, eye, p);
    count(f, opened, settled);
    show(opened, eye, settled);
}

static void tick(const Frame& f) {
    if (dirty.exchange(false)) save();
    if (!inWorld || !il::alive(f.player)) return;
    inWorldFor += f.dt, told = std::max(0.f, told - f.dt);
    Vec3 me = nights::feet(f);
    int now = timeNow();
    bool here = false;
    for (int i = 0; i < 2; i++) {
        Desk& d = desks[i];
        float away = 99;
        bool opened = options.on && (i ? backroom::openAt(now) : openAt(now));
        bool wanted = options.on && near_(d, i, me, away) && (!i || backroom::roomUp());
        d.since += f.dt, d.breath += f.dt, d.home += f.dt * 1.6f;
        P3 hand;
        Desk3 space;
        bool known = wanted && deskSpace(i, space);
        Croupier pose = croupierAt(d.moment(), d.since, d.path && !d.path->samples.empty() ? d.path->samples.front().angle : throwFrom, d.breath, known ? space.scale : 1);
        d.dealer = croupierTick(f, i, wanted && d.up && opened && f.host, pose, hand);
        bool was = d.up;
        d.up = deskTick(i, wanted, d.path ? d.path->at(d.since).rotor : idleSpeed * d.since, ballNow(d, d.dealer, hand));
        d.live = d.up && opened && f.host;
        guestsAlone(f, d, i);
        if (d.up) dress(f, d, i);
        else if (was) {
            clearProps(i), rolling(i, false, {}, 0);
            if (d.playing && !d.table.round.on) d.playing = false, d.cloth.reset(), d.side.wipe();
        }
        if (f.host && d.vault.loaded) giveBack(d), finish(d, i);
        prompt(f, d, i, opened);
        if (seated != i) continue;
        here = opened;
        if (!d.up || away > 4 || (!opened && !d.playing)) seated = -1;
    }
    sit(f, here);
}

int guestPlaces(int desk, std::vector<GuestPlace>& out) {
    out.clear();
    Desk3 d;
    if (desk < 0 || desk > 1 || !desks[desk].live || !deskSpace(desk, d)) return 0;
    for (P3 p : standing(desk, d.scale)) {
        P3 way{std::clamp(p.x, -made.halfLong, made.halfLong) - p.x, 0, std::clamp(p.z, -made.halfDeep, made.halfDeep) - p.z};
        out.push_back({vec(d.at + d.wayOut(p * d.scale)), std::remainder(d.yaw + std::atan2(way.x, way.z) * 57.29578f, 360.f)});
    }
    return (int)out.size();
}
bool guestTakes(int spot) { return sideSlots(spot) > 0; }
bool guestBet(int desk, int guest, int spot, int amount, const Vec3* from) {
    if (guestRound(desk).phase != Phase::Open || nights::saving()) return false;
    Desk& d = desks[desk];
    Desk3 space;
    P3 start;
    bool known = from && deskSpace(desk, space);
    if (known) start = space.in(local(*from));
    return d.side.put(guest, spot, amount, limits[desk], d.table.slip, known ? &start : nullptr);
}
void guestAway(int desk, int guest) {
    if (desk == 0 || desk == 1) desks[desk].side.away(guest);
}
GuestRound guestRound(int desk) {
    if (desk < 0 || desk > 1 || !desks[desk].live) return {};
    Desk& d = desks[desk];
    if (!d.playing) return {Phase::Open, d.side.round, seated == desk ? d.call.left : d.side.call.left, -1};
    if (d.since < letGo) return {Phase::Closed, d.side.round, 0, -1};
    bool landed = d.since >= d.path->landed;
    return {landed ? Phase::Settled : Phase::Spinning, d.side.round, 0, landed ? d.path->number : -1};
}

void act(const Order& order) {
    std::lock_guard g(lock);
    if (actions.size() < 24) actions.push_back(order);
}
void point(const Pointer& p) {
    std::lock_guard g(lock);
    pointer = p;
}
static bool covering() { return seated >= 0 || returning; }
void close() { seated = -1; }

static void play(float dt) {
    static bool still;
    Desk& d = desks[0];
    d.since += still ? 0 : dt;
    if (d.playing && d.since > d.path->landed + 0.8f) still = true;
    if (still && d.table.round.on) {
        d.outcome = {true, 17, payOf(d.spun, 17), sum(d.spun), d.spun};
        settle(d.table);
    }
    Eye eye = tableEye(pointer, d);
    d.hover = pointer.on && !d.playing ? spotUnder(eye, pointer.aspect, pointer.x, pointer.y) : -1;
    told = std::max(0.f, told - dt);
    for (auto& o : actions)
        if (o.verb != "spin" && !d.playing) say(change(d.table, limits[0], d.call, o.verb, spotUnder(eye, pointer.aspect, o.x, o.y), o.amount));
    actions.clear();
    d.call.step(dt, d.playing);
    shared = {0, d.hover, d.table, d.outcome, d.moment(), eye, true, true, 18250, told, d.call.left, words};
}

static void draw() {
    static float shown;
    float dt = ImGui::GetIO().DeltaTime, left = 0;
    View v;
    std::string line;
    {
        std::lock_guard g(lock);
        if (demoOnly) play(dt);
        v = shared, line = note, left = noteTime = std::max(0.f, noteTime - dt);
    }
    bool open = seated >= 0 && v.settled;
    shown += ((open ? 1.f : 0.f) - shown) * std::min(1.f, dt * 13);
    if (!open && shown < 0.01f) shown = 0;
    ui::G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    nights::drawPrompt();
    if (seated >= 0 || shown > 0) overlay(v, shown);
    if (left > 0) fights::banner("Roulette", line, std::min(1.f, left * 2));
}

static void settings() {
    bool on = options.on;
    if (ui::gameTick("Roulette", on)) options.on = on, dirty = true;
    ui::hintText("One table in the casino hall for $10 to $1,000 a spin and a high table in the back room for $500 to $5,000. One zero. Wins in the hall count towards the invitation to the back room. Host only.");
}

static void demo() {
    static bool begun;
    if (std::exchange(begun, true)) return;
    char text[16] = "";
    GetEnvironmentVariableA("LEET_ROULETTE", text, sizeof text);
    if (!*text) return;
    std::string mode = text;
    Desk& d = desks[0];
    d.table = {}, d.table.history = {17, 0, 32, 5, 26, 11, 20, 36, 9, 14};
    for (auto [x, y, amount] : {std::tuple{5.5f, 1.5f, 100}, {2.f, 1.f, 50}, {7.5f, 3.f, 10}, {9.f, 4.2f, 100}, {12.5f, 0.5f, 50}, {6.f, 3.4f, 10}}) change(d.table, limits[0], d.call, "put", spotAt(x, y), amount);
    if (mode != "bets") {
        d.spun = d.table.slip;
        spin(d.table, limits[0], 1e6f, 77), d.call.stop();
        d.path = std::make_shared<const Path>(run(17, 77, 0)), d.table.round.number = 17, d.playing = true;
        d.since = mode == "spin" ? 1 : d.path->landed + 0.8f;
    }
    demoOnly = true, seated = 0;
}
}

extern const Module rouletteModule;
const Module rouletteModule = {.name = "Roulette", .load = roulette::load, .save = roulette::save, .enter = roulette::enter, .tick = roulette::tick, .leave = roulette::leave, .draw = roulette::draw, .settings = roulette::settings, .covers = roulette::covering, .close = roulette::close, .demo = roulette::demo};
