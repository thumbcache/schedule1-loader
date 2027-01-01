#include "frame.hpp"
#include "glass_break.hpp"
#include "insides_core.hpp"
#include "lamps.hpp"
#include "lamps_core.hpp"
#include "locks_world.hpp"
#include "models.hpp"
#include "module.hpp"
#include "club_door.hpp"
#include "places_build.hpp"
#include "robbery.hpp"
#include <memory>

namespace locks {
struct Shutter {
    Gate gate;
    il::Held root, curtain, lock, box;
    float down = 0;
    bool built = false, set = false;
};
struct Camera {
    Eye eye;
    il::Held root;
    float seen = 0;
    bool built = false, sent = false;
};
static auto& shutters = *new std::vector<std::unique_ptr<Shutter>>;
static auto& cameras = *new std::vector<std::unique_ptr<Camera>>;
static float wait;
static bool ready;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Object* clock() { return il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager")); }
static int minute() {
    int now = clock() ? il::value(il::call(clock(), "get_CurrentTime"), 1200) : 1200;
    return now / 100 * 60 + now % 100;
}

static Object* rootAt(const char* name, Spot at, float yaw) {
    Object* made = il::create(unity("GameObject"));
    bool ok = false;
    il::call(made, ".ctor", {il::str(name)}, "String", &ok);
    if (!ok) return nullptr;
    Vec3 p{at.x, at.y, at.z};
    Quat q{0, std::sin(yaw / 2), 0, std::cos(yaw / 2)};
    il::call(places::transformOf(made), "set_position", {&p}), il::call(places::transformOf(made), "set_rotation", {&q});
    return made;
}

static void scale(Object* o, Vec3 by) { il::call(places::transformOf(o), "set_localScale", {&by}); }
static void move(Object* o, Vec3 to) { il::call(places::transformOf(o), "set_localPosition", {&to}); }

static void build(Shutter& s) {
    s.built = true;
    Object *curtain = models::mesh("locks/curtain.mesh"), *rails = models::mesh("locks/rails.mesh"), *lock = models::mesh("locks/padlock.mesh");
    Object *steel = places::paint("paint-8a9096"), *dark = places::paint("paint-3b4046"), *brass = places::paint("paint-b99a55"), *shine = places::paint("paint-b9bcc0");
    Object* root = curtain && rails && lock && steel && dark && brass && shine ? rootAt("leet shutter", s.gate.at, s.gate.yaw) : nullptr;
    if (!root) return logf("locks: a shutter could not be made");
    s.root.set(root);
    Object* t = places::transformOf(root);
    Object *frame = models::attach(t, "leet rails", rails, {steel, dark}, 0), *sheet = models::attach(t, "leet curtain", curtain, {steel, dark}, 0), *hanging = models::attach(t, "leet padlock", lock, {brass, shine}, 0);
    if (!il::alive(frame) || !il::alive(sheet) || !il::alive(hanging)) return;
    scale(frame, {s.gate.width, 1, 1}), move(sheet, {0, 2.32f, 0}), move(hanging, {0, 0.02f, 0.06f});
    s.curtain.set(sheet), s.lock.set(hanging);
    Object* box = il::call(sheet, "AddComponent", {il::typeOf(unity("BoxCollider"))}, "Type");
    Vec3 middle{0, -1.15f, 0}, size{1, 2.3f, 0.08f};
    if (il::alive(box)) il::call(box, "set_center", {&middle}), il::call(box, "set_size", {&size}), s.box.set(box);
}

static bool within(int room, Vec3 me) {
    const insides::Inside& r = insides::rooms()[room];
    places::Spot l = places::toLocal(r.place, places::spot(me));
    return std::fabs(l.x - r.span.at.x) < r.span.size.x / 2 && std::fabs(l.z - r.span.at.z) < r.span.size.z / 2;
}
static bool insideShop(int shop, int room, Vec3 me) { return shop >= 0 ? robbery::insideOf({me.x, me.y, me.z}) == shop : within(room, me); }
static bool closed(int shop, int room) { return shop >= 0 ? robbery::shopClosed(shop) : !insides::openAt(insides::rooms()[room], minute()); }

static void tend(Shutter& s, Vec3 me, float dt) {
    if (std::hypot(s.gate.at.x - me.x, s.gate.at.z - me.z) > 90) return;
    if (!s.built) return build(s);
    if (!il::alive(s.curtain.object)) return;
    bool shut = closed(s.gate.shop, s.gate.room) && !robbery::usedToday(s.gate.key) && !insideShop(s.gate.shop, s.gate.room, me);
    float want = shut ? 1.f : 0.f, before = s.down;
    if (!s.set) s.down = want;
    bool moving = s.down != want;
    if (moving && before == 0) robbery::noise(robbery::Noise::Rattle, {s.gate.at.x, s.gate.at.y + 1.5f, s.gate.at.z}, 0.7f);
    s.down += std::clamp(want - s.down, -dt * 0.7f, dt * 0.7f);
    if (s.set && s.down == before) return;
    s.set = true;
    bool solid = s.down > 0.97f, hangs = s.down > 0.99f;
    scale(s.curtain.object, {s.gate.width, std::max(0.02f, s.down), 1});
    if (il::alive(s.box.object)) il::call(s.box.object, "set_enabled", {&solid});
    if (il::alive(s.lock.object)) il::call(s.lock.object, "SetActive", {&hangs});
}

static void mount(Camera& c) {
    c.built = true;
    Object *mesh = models::mesh("defence/camera.mesh"), *shell = places::paint("paint-d0d0c8"), *trim = places::paint("paint-1a1a1c"), *glass = places::paint("paint-05080f");
    Object* root = mesh && shell && trim && glass ? rootAt("leet camera", c.eye.at, c.eye.yaw) : nullptr;
    if (!root) return;
    c.root.set(root);
    models::attach(places::transformOf(root), "leet camera body", mesh, {shell, trim, glass}, 0);
}

static void droop(Camera& c, bool broken) {
    Quat q = broken ? Quat{std::sin(0.5f), 0, 0, std::cos(0.5f)} : Quat{0, 0, 0, 1};
    if (il::alive(c.root.object))
        if (Object* t = places::transformOf(c.root.object); il::value(il::call(t, "get_childCount"), 0) > 0) {
            int first = 0;
            il::call(il::call(t, "GetChild", {&first}), "set_localRotation", {&q});
        }
}

static void watch(Camera& c, Vec3 me, const robbery::Now& now, float dt) {
    if (std::hypot(c.eye.at.x - me.x, c.eye.at.z - me.z) > 60) return;
    if (!c.built) return mount(c);
    bool blind = robbery::usedToday(c.eye.key + blinded);
    droop(c, blind);
    bool home = c.eye.home >= 0, wrong = c.eye.inside ? insideShop(c.eye.shop, c.eye.room, me) && (home || closed(c.eye.shop, c.eye.room)) : now.working && (home || closed(c.eye.shop, c.eye.room));
    Vec3 eye{c.eye.at.x, c.eye.at.y, c.eye.at.z}, head = me + Vec3{0, 1.5f, 0};
    bool caught = wrong && !blind && !robbery::usedToday(c.eye.key) && sees(c.eye, {me.x, me.y, me.z}) && !panes::blocked(eye + panes::unit(head - eye) * 0.4f, head);
    c.seen = caught ? c.seen + dt : std::max(0.f, c.seen - dt);
    if (!caught && c.seen == 0) c.sent = false;
    if (c.seen < 2 || c.sent) return;
    c.sent = true;
    robbery::send("cctv " + std::to_string(c.eye.key));
}

void shot(Vec3 from, Vec3 way, float range) {
    way = panes::unit(way);
    for (auto& c : cameras) {
        float along = c->built ? lamps::struck({from.x, from.y, from.z}, {way.x, way.y, way.z}, range, {c->eye.at.x, c->eye.at.y, c->eye.at.z}, 0.22f) : -1;
        if (along < 0 || robbery::usedToday(c->eye.key + blinded) || (along > 0.6f && panes::blocked(from, from + way * (along - 0.5f)))) continue;
        lamps::sparks({c->eye.at.x, c->eye.at.y, c->eye.at.z}, way);
        panes::play(panes::Noise::Small, {c->eye.at.x, c->eye.at.y, c->eye.at.z}, 0.7f);
        robbery::send("blind " + std::to_string(c->eye.key));
    }
}

static void tick(const Frame& f) {
    robbery::Now now = robbery::current();
    if (!il::alive(f.player) || !now.known) return;
    if (!ready) {
        if ((wait += f.dt) < 3) return;
        ready = true;
        for (auto& g : gates()) shutters.emplace_back(std::make_unique<Shutter>())->gate = g;
        for (auto& e : eyes()) cameras.emplace_back(std::make_unique<Camera>())->eye = e;
        logf("locks: %d shutters, %d cameras", (int)shutters.size(), (int)cameras.size());
    }
    if (f.paused) return;
    Vec3 me = nights::feet(f);
    for (auto& s : shutters) tend(*s, me, f.dt);
    static float gathered, spark;
    if ((gathered += f.dt) > 0.2f) {
        for (auto& c : cameras) watch(*c, me, now, gathered);
        gathered = 0;
    }
    if (now.grinding && (spark -= f.dt) < 0) {
        Vec3 look = panes::turned(panes::poseOf(places::transformOf(f.camera)).turn, {0, 0, 1});
        lamps::sparks(me + Vec3{look.x * 0.75f, 0.9f, look.z * 0.75f}, look * -1.f);
        robbery::noise(robbery::Noise::Scratch, {me.x, me.y + 1, me.z}, 1);
        spark = 0.22f;
    }
}

static void leave() {
    for (auto& s : shutters)
        if (il::alive(s->root.object)) panes::destroy(s->root.object);
    for (auto& c : cameras)
        if (il::alive(c->root.object)) panes::destroy(c->root.object);
    shutters.clear(), cameras.clear();
    ready = false, wait = 0;
}
}

extern const Module locksModule;
const Module locksModule{.name = "Locks", .tick = locks::tick, .leave = locks::leave};
