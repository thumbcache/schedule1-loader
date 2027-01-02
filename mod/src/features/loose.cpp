#include "atmos.hpp"
#include "atmos_core.hpp"
#include "camera_cast.hpp"
#include "frame.hpp"
#include "game.hpp"
#include "module.hpp"
#include <memory>

namespace loose {
using camera::V;
using camera::Q;
struct Thing { il::Held object, body; atmos::Loose kind; V home; Q turn; float rest = 0; bool moved = false; };
static auto& things = *new std::vector<std::unique_ptr<Thing>>;
static auto& waiting = *new std::vector<std::unique_ptr<il::Held>>;
static bool listed;
static float age;
static size_t turn_;
static V walked;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Object* above(Object* o, Class* kind) {
    bool hidden = true;
    return kind ? il::call(o, "GetComponentInParent", {il::typeOf(kind), &hidden}, "Type,Boolean") : nullptr;
}
static bool used(Object* root) {
    for (Class* kind : {il::cls("ScheduleOne.AvatarFramework.Animation", "AvatarSeat"), il::cls("ScheduleOne.EntityFramework", "BuildableItem"), unity("Rigidbody"), unity("Animator")}) {
        if (!kind) continue;
        if (il::alive(above(root, kind)) || !il::under(root, kind).empty()) return true;
    }
    return false;
}

static void read() {
    for (int i = 0; i < 250 && !waiting.empty(); i++) {
        Object* r = waiting.back()->object;
        if (il::alive(r)) {
            atmos::Loose kind = atmos::looseOf(il::text(il::call(r, "get_name")));
            if (kind.any() && !il::value(il::call(r, "get_isPartOfStaticBatch"), true)) {
                Object *group = above(r, unity("LODGroup")), *root = il::call(il::alive(group) ? group : r, "get_gameObject");
                bool known = std::any_of(things.begin(), things.end(), [&](auto& t) { return t->object.object == root; });
                if (il::alive(root) && !known && !used(root)) {
                    auto& t = things.emplace_back(std::make_unique<Thing>());
                    Object* at = camera::transformOf(root);
                    t->object.set(root), t->kind = kind, t->home = camera::vec(at, "get_position"), t->turn = camera::quat(at, "get_rotation");
                }
            }
        }
        waiting.pop_back();
        if (waiting.empty()) logf("loose: %d things can be knocked over", (int)things.size());
    }
}

static Object* addTo(Object* root, const char* kind) { return il::call(root, "AddComponent", {il::typeOf(unity(kind))}, "Type"); }
static bool solid(Object* root) {
    bool any = false, yes = true;
    for (Object* c : il::under(root, unity("Collider"))) {
        if (!il::alive(c) || il::value(il::call(c, "get_isTrigger"), false)) continue;
        if (il::isA(c, unity("MeshCollider"))) il::call(c, "set_convex", {&yes});
        any = true;
    }
    if (any) return true;
    auto shown = il::under(root, unity("MeshRenderer"));
    return !shown.empty() && il::alive(il::call(il::call(shown[0], "get_gameObject"), "AddComponent", {il::typeOf(unity("BoxCollider"))}, "Type"));
}

static void wake(Thing& t) {
    if (!solid(t.object.object)) return void(t.kind.mass = 0);
    Object* body = addTo(t.object.object, "Rigidbody");
    if (!il::alive(body)) return void(t.kind.mass = 0);
    int careful = 3;
    il::call(body, "set_mass", {&t.kind.mass}), il::call(body, "set_angularDrag", {&t.kind.drag});
    il::call(body, "set_collisionDetectionMode", {&careful});
    t.body.set(body);
}

static void push(Thing& t, V speed, V at) {
    int impulse = 1;
    Vec3 force{speed.x * t.kind.mass, speed.y * t.kind.mass, speed.z * t.kind.mass}, where{at.x, at.y, at.z};
    il::call(t.body.object, "AddForceAtPosition", {&force, &where, &impulse}, "Vector3,Vector3,ForceMode");
    t.moved = true, t.rest = 0;
}

void shot(use::V from, use::V way, float range) {
    way = use::unit(way);
    for (auto& t : things) {
        if (!il::alive(t->body.object)) continue;
        V at = camera::vec(camera::transformOf(t->object.object), "get_position") + V{0, t->kind.height * 0.5f, 0};
        float a[3] = {from.x, from.y, from.z}, w[3] = {way.x, way.y, way.z}, p[3] = {at.x, at.y, at.z}, hit[3];
        if (!atmos::onLine(a, w, range, p, 0.22f + t->kind.height * 0.35f, hit)) continue;
        float gap = use::length(at - from);
        camera::Hit wall = camera::ray(from, way, gap + 0.5f, camera::SolidView);
        if (wall.any && wall.distance < gap - 0.7f) continue;
        push(*t, way * (5.5f / std::sqrt(std::max(0.6f, t->kind.mass))) + V{0, 0.8f, 0}, {hit[0], hit[1], hit[2]});
        return;
    }
}

static void tick(const Frame& f) {
    if (!il::alive(f.player) || f.paused) return;
    if (!listed) {
        if ((age += f.dt) < 12) return;
        listed = true;
        for (Object* r : frame::findAll(unity("MeshRenderer")))
            if (il::alive(r)) waiting.emplace_back(std::make_unique<il::Held>())->set(r);
    }
    read();
    V me = camera::vec(camera::transformOf(f.player), "get_position"), speed = f.dt > 0.001f ? (me - walked) * (1 / f.dt) : V{};
    walked = me;
    if (use::length(speed) > 15) speed = {};
    bool riding = il::value(il::call(f.player, "get_IsInVehicle"), false);
    for (size_t i = 0; i < 20 && i < things.size(); i++) {
        Thing& t = *things[turn_++ % things.size()];
        if (!t.kind.any() || !il::alive(t.object.object)) continue;
        V at = camera::vec(camera::transformOf(t.object.object), "get_position");
        float away = use::length(at - me), homeAway = use::length(t.home - me);
        if (away < 28 && !t.body.object) wake(t);
        else if (il::alive(t.body.object) && ((away > 90 && homeAway > 90 && use::length(at - t.home) > 0.3f) || at.y < t.home.y - 20)) {
            Object* place = camera::transformOf(t.object.object);
            V still;
            camera::put(t.body.object, "set_velocity", still), camera::put(t.body.object, "set_angularVelocity", still);
            camera::put(place, "set_position", t.home), camera::put(place, "set_rotation", t.turn);
        }
    }
    if (riding || use::length(speed) < 0.8f) return;
    for (auto& t : things) {
        t->rest += f.dt;
        if (!il::alive(t->body.object) || t->rest < 0.3f) continue;
        V at = camera::vec(camera::transformOf(t->object.object), "get_position"), d = at - me;
        if (atmos::Kick k = atmos::kick(d.x, d.y, d.z, speed.x, speed.z, t->kind.mass); k.any) push(*t, {k.x, k.y, k.z}, at + V{0, t->kind.height * 0.4f, 0});
    }
}

static void leave() {
    for (auto& t : things) t->object.set(nullptr), t->body.set(nullptr);
    for (auto& w : waiting) w->set(nullptr);
    things.clear(), waiting.clear(), listed = false, age = 0, turn_ = 0;
}
}

extern const Module looseModule;
const Module looseModule{.name = "Loose things", .tick = loose::tick, .leave = loose::leave};
