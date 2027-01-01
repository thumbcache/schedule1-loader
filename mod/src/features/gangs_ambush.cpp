#include "fights.hpp"
#include "gangs.hpp"
#include "gangs_trouble.hpp"
#include "il2cpp.hpp"
#include <algorithm>
#include <cmath>
#include <deque>
#include <memory>
#include <optional>
#include <utility>

namespace gangs {
struct Thug { npcs::Id id = 0; bool out = false, gone = false, armed = false, seated = false; float asked = 0; };
struct Crowd {
    int gang = 0, serial = 0;
    std::vector<Thug> people;
    float age = 0, aimed = 0;
};
struct Trouble {
    std::unique_ptr<Crowd> crowd;
    std::optional<Holdup> holdup;
    std::optional<Chase> chase;
    il::Held car;
    Vec3 driven;
    float navigated = 0, held = 0;
    bool paid = false;
};
static Trouble& now = *new Trouble;
static Planner& planner = *new Planner;
static std::vector<il::Held> leftCars;
static std::deque<Vec3> trail;
static float clockNow;
static int serial;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Vec3 spot(Object* o) { return il::alive(o) ? il::value(il::call(il::call(o, "get_transform"), "get_position"), Vec3{}) : Vec3{}; }
static float flat(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
static float roll() { return (rand() % 10000) / 10000.f; }
static Object* vehicles() { return il::singleton(il::cls("ScheduleOne.Vehicles", "VehicleManager")); }

static const Soul* mine() {
    for (auto& s : souls())
        if (s.local) return &s;
    return nullptr;
}

static Object* carOf(Object* player) {
    if (!il::value(il::call(player, "get_IsInVehicle"), false)) return nullptr;
    Object* net = il::call(player, "get_CurrentVehicle");
    Object* car = il::alive(net) ? il::call(net, "GetComponent", {il::typeOf(il::cls("ScheduleOne.Vehicles", "LandVehicle"))}, "Type") : nullptr;
    return il::alive(car) ? car : nullptr;
}
static bool drives(Object* car) { return car && il::value(il::call(car, "get_LocalPlayerIsDriver"), false); }
static float speedOf(Object* car) { return il::alive(car) ? std::fabs(il::value(il::call(car, "get_Speed_Kmh"), 0.f)) : 0; }

static bool walkable(Vec3 wanted, Vec3& found) {
    struct Hit { Vec3 at, normal; float distance; int mask, hit; } hit{};
    float reach = 4;
    int all = -1;
    if (!il::value(il::callStatic(il::cls("UnityEngine.AI", "NavMesh"), "SamplePosition", {&wanted, &hit, &reach, &all}), false)) return false;
    return found = hit.at, true;
}

static bool blocked(Vec3 from, Vec3 to) {
    int mask = 1, ignore = 1;
    return il::value(il::callStatic(unity("Physics"), "Linecast", {&from, &to, &mask, &ignore}, "Vector3"), true);
}
static bool outside(Vec3 at) { return !blocked(at + Vec3{0, 2, 0}, at + Vec3{0, 30, 0}); }

static int angriest(const Board& b) {
    int best = -1;
    for (int i = 0; i < crews; i++)
        if (!peaceful(b, i) && (best < 0 || b.gangs[i].heat > b.gangs[best].heat)) best = i;
    return best;
}

static bool gatherAt(int gang, Vec3 at, int count) {
    auto c = std::make_unique<Crowd>();
    c->gang = gang, c->serial = ++serial;
    for (int i = 0; i < count; i++) {
        npcs::Spec s;
        s.place = {at.x + i * 1.2f, at.y, at.z}, s.health = 100;
        s.look = npcs::Look((int)npcs::Look::Masked1 + gang), s.sex = npcs::Sex::Male;
        npcs::Id id = npcs::spawn(s);
        if (!id) continue;
        c->people.push_back({.id = id});
        npcs::whenOver(id, [mark = c->serial, id](npcs::End how) {
            if (!now.crowd || now.crowd->serial != mark) return;
            for (auto& t : now.crowd->people)
                if (t.id == id) (how == npcs::End::Removed ? t.gone : t.out) = true;
        });
    }
    if (c->people.empty()) return false;
    now.crowd = std::move(c);
    return true;
}

template <class F> static void each(F&& f) {
    if (!now.crowd) return;
    for (auto& t : now.crowd->people)
        if (!t.out && !t.gone) f(t);
}
static int standing() {
    int count = 0;
    each([&](Thug&) { count++; });
    return count;
}

static void stepOut(Thug& t) {
    Object* body = npcs::object(t.id);
    if (body && il::value(il::call(body, "get_IsInVehicle"), false)) il::call(body, "ExitVehicle");
    t.seated = false;
}
static void stopCar() {
    Object* agent = il::alive(now.car.object) ? il::get<Object*>(now.car.object, "Agent", nullptr) : nullptr;
    if (il::alive(agent)) il::call(agent, "StopNavigating");
}
static void giveUpCar() {
    stopCar();
    if (now.car.object) leftCars.emplace_back(), leftCars.back().set(now.car.object);
    now.car.set(nullptr);
}

static void finish(bool gone) {
    each([&](Thug& t) { stepOut(t), lowerGun(npcs::object(t.id)); });
    auto people = now.crowd ? std::move(now.crowd->people) : std::vector<Thug>{};
    giveUpCar();
    now.crowd.reset(), now.holdup.reset(), now.chase.reset();
    now.paid = false, now.held = 0;
    for (auto& t : people)
        if (!t.out && !t.gone) gone ? npcs::remove(t.id) : void(npcs::leave(t.id));
}

static void tell(const char* title, const std::string& line) { notify({0, title, line}); }

static void sayFirst(const char* line) {
    bool said = false;
    each([&](Thug& t) { if (!std::exchange(said, true)) npcs::say(t.id, line, 4); });
}

static void attackAll(const Soul& me) {
    each([&](Thug& t) {
        Object* body = npcs::object(t.id);
        if (!body || clockNow - t.asked < 3 || fighting(body)) return;
        t.asked = clockNow;
        npcs::fight(t.id, me.player);
    });
}

static void armAll(int guns) {
    if (!now.crowd) return;
    for (size_t i = 0; i < now.crowd->people.size(); i++) {
        Thug& t = now.crowd->people[i];
        Object* body = t.armed || t.out || t.gone ? nullptr : npcs::object(t.id);
        if (body) arm(body, (int)i < guns ? 3 : 1), t.armed = true;
    }
}

static bool distantOrHidden(Vec3 at) { return souls().size() < 2 || unseen(at); }

static bool startHoldup(const Frame& f, const Board& b, const World& w, const Soul& me) {
    int gang = angriest(b), price = priceFor(cashNow());
    if (gang < 0 || !price || me.down || carOf(me.player) || il::alive(il::call(me.player, "get_CurrentProperty")) || !outside(me.at)) return false;
    Vec3 ahead = il::value(il::call(il::call(f.camera, "get_transform"), "get_forward"), Vec3{0, 0, 1});
    float size = std::max(std::hypot(ahead.x, ahead.z), 0.01f), turn = (roll() - 0.5f) * 1.4f;
    Vec3 back{-ahead.x / size, 0, -ahead.z / size}, way{back.x * std::cos(turn) + back.z * std::sin(turn), 0, back.z * std::cos(turn) - back.x * std::sin(turn)}, at;
    if (!walkable(me.at + way * 24, at) || flat(at, me.at) < 16 || !distantOrHidden(at) || std::fabs(at.y - me.at.y) > 5 || !outside(at)) return false;
    if (!gatherAt(gang, at, w.rank >= 3 ? 2 : 1)) return false;
    now.holdup = Holdup{.price = price};
    logf("gangs: hold-up by %s, %d people, asking %d", crewList[gang].name, (int)now.crowd->people.size(), price);
    return true;
}

static HoldupEye lookHoldup(const Frame& f, const World& w, const Soul& me) {
    HoldupEye e;
    e.busy = !w.free || !w.awake, e.down = me.down, e.gun = il::alive(f.gun), e.paid = std::exchange(now.paid, false);
    e.standing = standing(), e.holder = !now.crowd->people[0].out;
    each([&](Thug& t) {
        Object* body = npcs::object(t.id);
        if (body) e.away = std::min(e.away, flat(npcs::placeOf(t.id), me.at)), e.hurt |= fighting(body);
    });
    if (now.crowd->age < 8 && e.away > 1e8f) e.away = 30;
    return e;
}

static void take(Holdup& h) {
    int price = std::min(h.price, priceFor(cashNow()));
    if (!price || !payCash(price)) return;
    h.taken = price;
    tell("Robbed", "They took $" + std::to_string(price) + ". The one with the gun has it.");
    logf("gangs: hold-up took %d", price);
}

static void walkAway(Thug& t) { npcs::leave(t.id); }

static void holdupTick(const Frame& f, Board& b, const World& w, const Soul& me, float dt) {
    Holdup& h = *now.holdup;
    armAll(1);
    HoldupEye e = lookHoldup(f, w, me);
    switch (step(h, e, dt)) {
        case Move::Ask:
            each([&](Thug& t) { npcs::wait(t.id); });
            if (!now.crowd->people[0].out) raiseGun(npcs::object(now.crowd->people[0].id));
            sayFirst("Hands up. Your cash, now.");
            logf("gangs: hold-up reached you");
            break;
        case Move::Warn: sayFirst("Put that away or I shoot!"); break;
        case Move::Attack: sayFirst("Wrong answer."), provoke(b, now.crowd->gang, 5); break;
        case Move::Take:
            take(h);
            each([&](Thug& t) { lowerGun(npcs::object(t.id)), walkAway(t); });
            break;
        case Move::Go: each(walkAway); break;
        case Move::Beaten:
            if (h.taken) game::addCash((float)h.taken), tell("Street", "You got your $" + std::to_string(h.taken) + " back");
            b.won++;
            logf("gangs: hold-up beaten");
            return finish(false);
        case Move::End: return finish(false);
        default: break;
    }
    if (h.stage == Demand::Fighting) attackAll(me);
    if (h.stage == Demand::Coming && clockNow - now.crowd->aimed > 2) now.crowd->aimed = clockNow, each([&](Thug& t) { npcs::follow(t.id, me.player); });
    if (h.stage == Demand::Asking)
        each([&](Thug& t) {
            Object* body = npcs::object(t.id);
            Vec3 face = me.at + Vec3{0, 1.4f, 0};
            float time = 0.25f;
            if (body) il::call(il::call(body, "get_Movement"), "FacePoint", {&face, &time});
        });
}

static void remember(const Soul& me) {
    Object* car = carOf(me.player);
    if (!drives(car)) return trail.clear();
    Vec3 at = spot(car);
    if (!trail.empty() && flat(trail.back(), at) > 25) trail.clear();
    if (trail.empty() || flat(trail.back(), at) > 3) trail.push_back(at);
    if (trail.size() > 60) trail.pop_front();
}

static bool behind(Vec3 me, Vec3& at, float& yaw) {
    float gone = 0;
    for (size_t i = trail.size(); i-- > 1;) {
        gone += flat(trail[i], trail[i - 1]);
        if (gone < 60 || flat(trail[i - 1], me) < 45) continue;
        at = trail[i - 1];
        Vec3 way = trail[i] - at;
        yaw = std::atan2(way.x, way.z);
        for (Object* c : il::list(il::get<Object*>(vehicles(), "AllVehicles", nullptr)))
            if (il::alive(c) && flat(spot(c), at) < 7) return false;
        return distanceTo(at) > 40;
    }
    return false;
}

static bool prepareDriver(Object* car) {
    Object* agent = il::get<Object*>(car, "Agent", nullptr);
    Object* flags = il::alive(agent) ? il::get<Object*>(agent, "Flags", nullptr) : nullptr;
    if (!flags) return false;
    il::write(flags, "OverrideSpeed", true), il::write(flags, "OverriddenSpeed", 70.f), il::write(flags, "OverriddenReverseSpeed", 20.f);
    il::write(flags, "AutoBrakeAtDestination", false), il::write(flags, "IgnoreTrafficLights", true), il::write(flags, "UseRoads", false), il::write(flags, "ObstacleMode", 2);
    return true;
}

static bool startChase(const Board& b, const World& w, const Soul& me) {
    static const char* const codes[] = {"hounddog", "shitbox", "bruiser"};
    Object* car = carOf(me.player);
    int gang = angriest(b);
    Vec3 at;
    float yaw = 0;
    if (gang < 0 || me.down || !drives(car) || speedOf(car) < 20 || !vehicles() || !behind(me.at, at, yaw)) return false;
    at.y += 0.4f;
    Quat turn{0, std::sin(yaw / 2), 0, std::cos(yaw / 2)};
    bool owned = false;
    Object* made = il::call(vehicles(), "SpawnAndReturnVehicle", {il::str(codes[gang % 3]), &at, &turn, &owned});
    if (!il::alive(made)) return logf("gangs: the car for a chase could not be made"), false;
    now.car.set(made);
    if (!prepareDriver(made) || !gatherAt(gang, at + Vec3{std::cos(yaw) * 2.4f, 0, -std::sin(yaw) * 2.4f}, w.rank >= 4 ? 3 : 2)) return finish(true), false;
    now.chase = Chase{};
    now.driven = {}, now.navigated = 0;
    logf("gangs: chase by %s in a %s", crewList[gang].name, codes[gang % 3]);
    return true;
}

static bool boarded() {
    bool all = true;
    each([&](Thug& t) {
        Object* body = t.seated ? nullptr : npcs::object(t.id);
        if (body) npcs::wait(t.id), il::call(body, "EnterVehicle", {nullptr, now.car.object}), t.seated = true, raiseGun(body);
        all &= t.seated;
    });
    return all;
}

static void drive(Vec3 to, float speed) {
    Object* agent = il::get<Object*>(now.car.object, "Agent", nullptr);
    Object* flags = il::alive(agent) ? il::get<Object*>(agent, "Flags", nullptr) : nullptr;
    if (!flags) return;
    il::write(flags, "OverriddenSpeed", std::clamp(speed * 1.12f + 8, 40.f, 85.f));
    if (flat(to, now.driven) < 4 || clockNow - now.navigated < 0.4f || il::value(il::call(agent, "get_NavigationCalculationInProgress"), false)) return;
    now.driven = to, now.navigated = clockNow;
    il::call(agent, "Navigate", {&to, nullptr, nullptr});
}

static void shootAt(const Soul& me, float speed) {
    if (now.crowd->people.size() < 2) return;
    Thug& t = now.crowd->people[1];
    Object* body = t.out || t.gone ? nullptr : npcs::object(t.id);
    Vec3 from = spot(now.car.object) + Vec3{0, 1.3f, 0}, to = me.at + Vec3{0, 1.1f, 0};
    if (!body || blocked(from, to)) return;
    bool hit = roll() < (speed > 40 ? 0.22f : 0.35f);
    if (!hit) to = to + Vec3{roll() * 3 - 1.5f, roll() + 0.6f, roll() * 3 - 1.5f};
    il::call(body, "SendEquippableMessage_Networked_Vector", {nullptr, il::str("Shoot"), &to});
    Object* health = hit ? il::get<Object*>(me.player, "Health", nullptr) : nullptr;
    if (!il::alive(health) || il::value(il::call(health, "get_CurrentHealth"), 0.f) < 30) return;
    float damage = 7;
    bool flinch = true, mist = false;
    il::call(health, "TakeDamage", {&damage, &flinch, &mist});
}

static void chaseTick(Board& b, const World& w, const Soul& me, float dt) {
    Chase& c = *now.chase;
    if (!il::alive(now.car.object)) return finish(true);
    armAll(2);
    if (!c.foot && !boarded()) return now.crowd->age > 12 ? finish(true) : void();
    Object* car = carOf(me.player);
    ChaseEye e;
    e.standing = standing(), e.speed = speedOf(car), e.theirs = speedOf(now.car.object), e.driving = car != nullptr;
    e.busy = !w.free, e.down = me.down;
    if (c.foot) each([&](Thug& t) { e.away = std::min(e.away, flat(npcs::placeOf(t.id), me.at)); });
    else e.away = flat(spot(now.car.object), me.at);
    float away = e.away;
    switch (step(c, e, dt)) {
        case Move::Shoot: shootAt(me, e.speed); break;
        case Move::GetOut:
            stopCar();
            each([&](Thug& t) { stepOut(t), t.asked = 0; });
            sayFirst(crewList[now.crowd->gang].angry);
            logf("gangs: the chase stopped, they get out");
            break;
        case Move::Beaten:
            tell("Car chase", std::string(crewList[now.crowd->gang].name) + " are down"), b.won++;
            return finish(false);
        case Move::Escaped:
            tell("Car chase", "You lost them");
            logf("gangs: chase over, %.0f m away", away);
            return finish(away > 80);
        case Move::End: b.lost++; return finish(false);
        default: break;
    }
    if (c.foot) return attackAll(me);
    drive(car ? spot(car) : me.at, e.speed);
}

static void tidyCars() {
    static float last;
    if (leftCars.empty() || std::fabs(clockNow - last) < 2) return;
    last = clockNow;
    std::erase_if(leftCars, [](il::Held& h) {
        bool there = il::alive(h.object);
        if (there && (il::value(il::call(h.object, "get_IsOccupied"), true) || distanceTo(spot(h.object)) < 70)) return false;
        if (there) il::call(h.object, "DestroyVehicle");
        h.set(nullptr);
        return true;
    });
}

static void payWatch(const Frame& f, const World& w) {
    int interact = 10;
    bool asks = now.holdup && now.holdup->stage == Demand::Asking && w.free && f.focused && !f.covered;
    bool down = asks && il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "GetButton", {&interact}), false);
    now.held = down ? now.held + f.dt : 0;
    if (now.held > 0.8f) now.held = 0, now.paid = true;
}

void ambushTick(const Frame& f, Board& b, const World& w) {
    static float gathered;
    clockNow = f.seconds;
    const Soul* me = mine();
    if (!me) return;
    if (!ready(w) || !f.host) return ambushClear();
    payWatch(f, w);
    if ((gathered += f.dt) < 0.1f) return;
    float dt = std::min(std::exchange(gathered, 0.f), 0.5f);
    tidyCars(), remember(*me);
    if (now.crowd) now.crowd->age += dt;
    if (now.holdup) return holdupTick(f, b, w, *me, dt);
    if (now.chase) return chaseTick(b, w, *me, dt);
    int gang = angriest(b);
    plan(planner, w, {options.holdups, options.chases, gang >= 0 && b.gangs[gang].heat >= hostileHeat}, roll);
    static float tried;
    if (!w.free || !w.awake || fights::underway() || defence::raided() || peopleOut() > 0 || crime::stars() > 0 || std::fabs(clockNow - tried) < 3) return;
    tried = clockNow;
    if (wantsChase(planner) && startChase(b, w, *me)) return happened(planner, true);
    if (wantsHoldup(planner) && startHoldup(f, b, w, *me)) happened(planner, false);
}

Scare scareNow() {
    Scare s;
    if (now.holdup && now.holdup->stage == Demand::Asking) s = {1, now.crowd->gang, now.holdup->price, 1 - now.holdup->clock / askTime, std::min(1.f, now.held / 0.8f)};
    if (now.chase && !now.chase->over) s = {2, now.crowd->gang, now.chase->foot, 0, 0};
    return s;
}

void ambushClear() {
    if (now.crowd || now.car.object) finish(true);
}
void ambushForget() {
    now.crowd.reset(), now.holdup.reset(), now.chase.reset(), now.car.set(nullptr);
    for (auto& h : leftCars) h.set(nullptr);
    leftCars.clear(), trail.clear();
    planner = {};
}
}
