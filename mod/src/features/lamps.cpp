#include "lamps.hpp"
#include "exhaust.hpp"
#include "frame.hpp"
#include "glass_break.hpp"
#include "lamps_core.hpp"
#include "models.hpp"
#include "module.hpp"
#include "places_build.hpp"
#include "sparks.hpp"
#include <memory>
#include <random>

namespace lamps {
struct Post {
    il::Held root, made;
    std::vector<std::unique_ptr<il::Held>> hidden;
    Vec3 foot, way;
    float yaw = 0, time = 0;
    int since = 0;
    bool down = false;
};
struct Lamp {
    il::Held light, sources, meshes, on;
    Vec3 at;
    float radius = 0;
    int post = -1, since = 0;
    bool broken = false;
};
struct Chip { il::Held object; Vec3 at, speed; float left = 0; };

static auto& lights = *new std::vector<std::unique_ptr<Lamp>>;
static auto& posts = *new std::vector<std::unique_ptr<Post>>;
static auto& chips = *new std::vector<std::unique_ptr<Chip>>;
static auto& held = *new std::vector<std::unique_ptr<il::Held>>;
static size_t read_;
static bool listed;
static float age;
static int minutes;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Class* kind() { return il::cls("ScheduleOne.Misc", "ToggleableLight"); }
static P core(Vec3 v) { return {v.x, v.y, v.z}; }
static std::string nameOf(Object* o) { return il::alive(o) ? il::text(il::call(o, "get_name")) : ""; }
static std::vector<Object*> under(Object* root, const char* type) {
    return il::under(root, unity(type));
}
struct Box { Vec3 middle, half; };
static Box boundsOf(Object* part) { return il::value(il::call(part, "get_bounds"), Box{}); }

static bool place(Lamp& l) {
    for (Object* m : il::array(il::get<Object*>(l.light.object, "lightSurfacesMeshes", nullptr))) {
        if (!il::alive(m)) continue;
        Box b = boundsOf(m);
        l.at = b.middle, l.radius = std::clamp(std::max({b.half.x, b.half.y, b.half.z}), 0.16f, 0.7f);
        return true;
    }
    return false;
}

static int postOf(Object* street) {
    Object* t = places::transformOf(street);
    if (!t) return -1;
    bool metal = false;
    for (Object* r : under(street, "MeshRenderer")) metal |= nameOf(r).rfind("Streetlight01", 0) == 0;
    if (!metal) return -1;
    auto& p = posts.emplace_back(std::make_unique<Post>());
    p->root.set(street), p->foot = places::vec(t, "get_position");
    return (int)posts.size() - 1;
}

static void list() {
    listed = true;
    for (Object* l : frame::findAll(kind()))
        if (il::alive(l)) held.emplace_back(std::make_unique<il::Held>())->set(l);
    int streets = 0;
    for (Object* s : frame::findAll(il::cls("ScheduleOne.Map.Infrastructure", "StreetLight"))) {
        int post = postOf(s);
        streets++;
        for (Object* l : il::array(il::get<Object*>(s, "_lights", nullptr))) {
            auto& lamp = lights.emplace_back(std::make_unique<Lamp>());
            lamp->light.set(l), lamp->post = post;
            if (!il::alive(l) || !place(*lamp)) { lights.pop_back(); continue; }
            if (post < 0) continue;
            Post& p = *posts[post];
            p.yaw = std::atan2(lamp->at.x - p.foot.x, lamp->at.z - p.foot.z);
        }
    }
    logf("lamps: %d lamps, %d street lights, %d posts that can fall", (int)held.size(), streets, (int)posts.size());
}

static void readSome() {
    for (int i = 0; i < 12 && read_ < held.size(); i++, read_++) {
        Object* l = held[read_]->object;
        if (!il::alive(l) || std::any_of(lights.begin(), lights.end(), [&](auto& x) { return x->light.object == l; })) continue;
        auto lamp = std::make_unique<Lamp>();
        lamp->light.set(l);
        if (place(*lamp)) lights.push_back(std::move(lamp));
    }
}

static Object* ground() {
    static auto& root = *new il::Held;
    if (!il::alive(root.object)) {
        Object* made = il::create(unity("GameObject"));
        bool ok = false;
        il::call(made, ".ctor", {il::str("leet lamps")}, "String", &ok);
        root.set(ok ? made : nullptr);
    }
    return il::alive(root.object) ? places::transformOf(root.object) : nullptr;
}

static void spray(Vec3 at, Vec3 way) {
    static std::minstd_rand dice{7};
    auto roll = [](float low, float high) { return std::uniform_real_distribution<float>(low, high)(dice); };
    Object *mesh = models::mesh("street/chip.mesh"), *bright = places::paint("neon-ffd27a"), *dull = places::paint("paint-cfd8dc");
    if (!mesh || !bright || !dull) return;
    for (int i = 0; i < 12 && chips.size() < 60; i++) {
        Object* made = models::attach(ground(), "leet chip", mesh, {i % 3 ? dull : bright}, 0);
        if (!il::alive(made)) return;
        auto& c = chips.emplace_back(std::make_unique<Chip>());
        c->object.set(made), c->at = at, c->left = roll(0.7f, 1.3f);
        c->speed = {way.x * 1.5f + roll(-1.6f, 1.6f), roll(-0.4f, 1.8f), way.z * 1.5f + roll(-1.6f, 1.6f)};
    }
}

void sparks(Vec3 at, Vec3 way) { ::sparks::burst({at.x, at.y, at.z}, {way.x, way.y, way.z}, 45); }

static void darken(Lamp& l, Vec3 way) {
    if (l.broken || !il::alive(l.light.object)) return;
    Object* light = l.light.object;
    bool off = false;
    l.sources.set(il::get<Object*>(light, "lightSources", nullptr)), l.meshes.set(il::get<Object*>(light, "_renderersToEnable", nullptr)), l.on.set(il::get<Object*>(light, "lightOnMat", nullptr));
    il::call(light, "set_isOn", {&off});
    il::call(light, "SetLights");
    Object *noSources = il::newArray(il::cls("ScheduleOne.DevUtilities", "OptimizedLight"), 0), *noMeshes = il::newArray(unity("MeshRenderer"), 0);
    if (!noSources || !noMeshes) return logf("lamps: a lamp could not be broken");
    il::write(light, "lightSources", noSources), il::write(light, "_renderersToEnable", noMeshes), il::write(light, "lightOnMat", il::get<Object*>(light, "lightOffMat", nullptr));
    l.broken = true, l.since = minutes;
    panes::play(panes::Noise::Small, l.at, 0.8f);
    spray(l.at, way);
}

static void restore(Lamp& l) {
    if (!l.broken) return;
    l.broken = false;
    if (!il::alive(l.light.object)) return;
    il::write(l.light.object, "lightSources", l.sources.object), il::write(l.light.object, "_renderersToEnable", l.meshes.object), il::write(l.light.object, "lightOnMat", l.on.object);
    il::call(l.light.object, "SetLights");
}

static Quat around(Vec3 axis, float angle) {
    float s = std::sin(angle / 2);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(angle / 2)};
}

static void fell(int index, Vec3 way) {
    Post& p = *posts[index];
    if (p.down || !il::alive(p.root.object)) return;
    Object *mesh = models::mesh("street/post.mesh"), *steel = places::paint("paint-5d6468"), *dark = places::paint("paint-33383b");
    Object* made = mesh && steel && dark ? models::attach(ground(), "leet post", mesh, {steel, dark}, 0) : nullptr;
    if (!il::alive(made)) return logf("lamps: the falling post could not be made");
    float size = std::hypot(way.x, way.z);
    p.way = size > 0.01f ? Vec3{way.x / size, 0, way.z / size} : Vec3{0, 0, 1};
    p.made.set(made), p.down = true, p.time = 0, p.since = minutes;
    bool off = false;
    for (const char* type : {"MeshRenderer", "Collider"})
        for (Object* part : under(p.root.object, type))
            if (il::alive(part) && il::value(il::call(part, "get_enabled"), false)) il::call(part, "set_enabled", {&off}), p.hidden.emplace_back(std::make_unique<il::Held>())->set(part);
    il::call(places::transformOf(made), "set_position", {&p.foot});
    for (auto& l : lights)
        if (l->post == index) darken(*l, way);
    panes::play(panes::Noise::Thump, p.foot, 1, 2);
}

static void raise(Post& p) {
    bool on = true;
    for (auto& h : p.hidden)
        if (il::alive(h->object)) il::call(h->object, "set_enabled", {&on});
    if (il::alive(p.made.object)) panes::destroy(p.made.object);
    p.made.set(nullptr), p.hidden.clear(), p.down = false;
}

static void tip(Post& p, float dt) {
    if (!p.down || p.time > 3 || !il::alive(p.made.object)) return;
    bool landed = p.time < 1.5f && p.time + dt >= 1.5f;
    p.time += dt;
    Quat lean = around({p.way.z, 0, -p.way.x}, fallen(p.time) * 0.0174533f), q = panes::times(lean, around({0, 1, 0}, p.yaw));
    il::call(places::transformOf(p.made.object), "set_rotation", {&q});
    if (!landed) return;
    panes::play(panes::Noise::Fall, p.foot + p.way * 5, 1, 2);
    for (float along : {1.5f, 3.f, 4.5f, 6.f}) {
        Vec3 at = p.foot + p.way * along;
        exhaust::dust(at.x, at.y + 0.05f, at.z, 0, 1, 0, 0.9f);
    }
    ::sparks::burst({p.foot.x + p.way.x * 5, p.foot.y + 0.1f, p.foot.z + p.way.z * 5}, {0, 1, 0}, 40);
}

static void hit(Vec3 from, Vec3 way, float range) {
    Lamp* first = nullptr;
    float closest = range + 1;
    for (auto& l : lights) {
        if (l->broken) continue;
        float along = struck(core(from), core(way), range, core(l->at), l->radius);
        if (along >= 0 && along < closest) closest = along, first = l.get();
    }
    if (!first || !il::alive(first->light.object)) return;
    Vec3 old = first->at;
    if (!place(*first) || panes::length(first->at - old) > 0.3f) return;
    if (closest > first->radius + 0.35f && panes::blocked(from, from + way * (closest - first->radius - 0.25f))) return;
    darken(*first, way);
}

void shot(Vec3 from, Vec3 way, float range) { hit(from, panes::unit(way), range); }
void blow(Vec3 from, Vec3 way, float range) { hit(from, panes::unit(way), range + 0.2f); }
void blast(Vec3 at, float radius) {
    for (auto& l : lights)
        if (panes::length(l->at - at) < radius) darken(*l, panes::unit(l->at - at));
}

static void watchCars(const Frame& f) {
    static size_t turn;
    Vec3 me = places::vec(places::transformOf(f.player), "get_position");
    for (size_t i = 0; i < posts.size(); i++) {
        size_t at = (turn + i) % posts.size();
        Post& p = *posts[at];
        if (p.down || std::hypot(p.foot.x - me.x, p.foot.z - me.z) > 60) continue;
        for (Object* c : panes::around({p.foot.x, p.foot.y + 0.9f, p.foot.z}, {1.1f, 0.6f, 1.1f}, {0, 0, 0, 1}, 1 | 1 << 9 | 1 << 10 | 1 << 15 | 1 << 16 | 1 << 17 | 1 << 28)) {
            Object* body = il::alive(c) ? il::call(c, "get_attachedRigidbody") : nullptr;
            if (!il::alive(body)) continue;
            Vec3 speed = il::value(il::call(body, "get_velocity"), Vec3{}), car = places::vec(places::transformOf(body), "get_position"), to = p.foot - car;
            if (!knocksDown(il::value(il::call(body, "get_mass"), 0.f), std::hypot(speed.x, speed.z)) || speed.x * to.x + speed.z * to.z <= 0) continue;
            fell((int)at, speed);
            break;
        }
    }
    turn++;
}

static void fly(float dt) {
    for (size_t i = chips.size(); i-- > 0;) {
        Chip& c = *chips[i];
        c.left -= dt;
        if (c.left <= 0 || !il::alive(c.object.object)) {
            if (il::alive(c.object.object)) panes::destroy(c.object.object);
            chips.erase(chips.begin() + i);
            continue;
        }
        c.speed.y -= 9.8f * dt, c.at = c.at + c.speed * dt;
        il::call(places::transformOf(c.object.object), "set_position", {&c.at});
    }
}

static void tick(const Frame& f) {
    if (!il::alive(f.player)) return;
    age += f.dt;
    if (!listed) {
        if (age > 4) list();
        return;
    }
    readSome();
    if (f.paused) return;
    static float clock;
    if ((clock += f.dt) > 1) {
        clock = 0;
        if (Object* time = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"))) minutes = il::value(il::call(time, "GetTotalMinSum"), minutes);
        Vec3 me = places::vec(places::transformOf(f.player), "get_position");
        for (auto& p : posts)
            if (p->down && mended(p->since, minutes, panes::length(p->foot - me))) raise(*p);
        for (auto& l : lights)
            if (l->broken && mended(l->since, minutes, panes::length(l->at - me)) && (l->post < 0 || !posts[l->post]->down)) restore(*l);
    }
    watchCars(f);
    for (auto& p : posts) tip(*p, f.dt);
    fly(f.dt);
}

static void leave() {
    for (auto& c : chips)
        if (il::alive(c->object.object)) panes::destroy(c->object.object);
    for (auto& p : posts)
        if (il::alive(p->made.object)) panes::destroy(p->made.object);
    chips.clear(), lights.clear(), posts.clear(), held.clear();
    read_ = 0, age = 0, listed = false;
}
}

extern const Module lampsModule;
const Module lampsModule{.name = "Lamps", .tick = lamps::tick, .leave = lamps::leave};
