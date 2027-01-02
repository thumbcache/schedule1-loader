#include "toss.hpp"
#include "camera_cast.hpp"
#include "glass_break.hpp"
#include "il2cpp.hpp"
#include "models.hpp"
#include "module.hpp"
#include "toss_core.hpp"
#include <memory>

namespace toss {
struct Thing { il::Held object; Flight fly; bool glass = true; };
static auto& things = *new std::vector<std::unique_ptr<Thing>>;

static P p(camera::V v) { return {v.x, v.y, v.z}; }
static camera::V v(P a) { return {a.x, a.y, a.z}; }
static Vec3 w(P a) { return {a.x, a.y, a.z}; }

static void drop(Thing& t) {
    if (il::alive(t.object.object)) panes::destroy(t.object.object);
    t.object.set(nullptr);
}

static void shatter(P at, P normal, P speed) {
    static panes::Pane pane = [] {
        panes::Pane a;
        a.flags = panes::Open | panes::Breakable, a.normal = {0, 0, 1};
        a.rim = {{-0.07f, -0.07f, 0}, {0.07f, -0.07f, 0}, {0.07f, 0.07f, 0}, {-0.07f, 0.07f, 0}};
        return a;
    }();
    static uint32_t seed = 77;
    panes::Site s;
    s.pane = &pane, s.flat = panes::flatten(pane, {1, 1, 1});
    P away = speed - normal * (2 * dot(speed, normal)), push = away * (1 / std::max(0.1f, length(away)));
    P side = std::fabs(normal.y) > 0.9f ? P{1, 0, 0} : P{normal.z, 0, -normal.x};
    side = side * (1 / std::max(0.01f, length(side)));
    P up{normal.y * side.z - normal.z * side.y, normal.z * side.x - normal.x * side.z, normal.x * side.y - normal.y * side.x};
    panes::Pose pose;
    pose.at = w(at + normal * 0.05f), pose.turn = panes::facing(w(side), w(up), w(normal));
    panes::burst(s, pose, {{0, 0}, w(push), std::min(2.6f, length(speed) * 0.28f), seed += 13, 34, true});
    panes::play(panes::Noise::Small, w(at), 0.85f, 0.3f);
}

static Object* copyOf(Object* equippable) {
    Object *root = il::create(panes::engineClass("GameObject")), *base = panes::transformOf(equippable);
    bool ok = false;
    il::call(root, ".ctor", {il::str("leet thrown")}, "String", &ok);
    if (!ok || !base) return nullptr;
    Object* top = panes::transformOf(root);
    int parts = 0;
    for (Object* r : il::under(equippable, panes::engineClass("MeshRenderer"))) {
        if (!il::alive(r) || !il::value(il::call(r, "get_enabled"), false)) continue;
        Object *t = panes::transformOf(r), *filter = panes::component(t, "MeshFilter"), *mesh = filter ? il::call(filter, "get_sharedMesh") : nullptr;
        auto materials = il::array(il::call(r, "get_sharedMaterials"));
        Object* made = il::alive(mesh) && !materials.empty() ? models::attach(top, "part", mesh, materials, 0) : nullptr;
        if (!made) continue;
        Vec3 at = il::value(il::call(t, "get_position"), Vec3{}), scale = il::value(il::call(t, "get_lossyScale"), Vec3{1, 1, 1}), local = il::value(il::call(base, "InverseTransformPoint", {&at}, "Vector3"), Vec3{});
        Object* mine = panes::transformOf(made);
        il::call(mine, "set_localPosition", {&local});
        il::call(mine, "set_localScale", {&scale});
        parts++;
    }
    if (parts) return root;
    panes::destroy(root);
    return nullptr;
}

bool away(const Frame& f, Object* equippable, bool glass) {
    if (!il::alive(equippable) || !il::alive(f.camera)) return false;
    Object *eye = camera::transformOf(f.camera), *made = copyOf(equippable);
    if (!made) return false;
    while (things.size() >= 12) drop(*things.front()), things.erase(things.begin());
    auto& t = *things.emplace_back(std::make_unique<Thing>());
    t.object.set(made), t.glass = glass;
    t.fly = thrown(p(camera::vec(eye, "get_position")), p(camera::vec(eye, "get_forward")), p(camera::vec(eye, "get_right")));
    return true;
}

static bool move(Thing& t, float dt) {
    if (!il::alive(t.object.object)) return false;
    if (t.fly.resting) return (t.fly.age += dt) < 90;
    for (float left = std::min(dt, 0.1f); left > 0; left -= 0.016f) {
        float part = std::min(left, 0.016f);
        P way = t.fly.next(part) - t.fly.at;
        float far_ = length(way);
        camera::Hit hit = far_ > 1e-5f ? camera::ray(v(t.fly.at), v(way * (1 / far_)), far_ + 0.03f, camera::SolidMark) : camera::Hit{};
        if (!hit.any) {
            t.fly.free(part);
            continue;
        }
        if (t.fly.breaks(p(hit.normal), t.glass)) return shatter(p(hit.point), p(hit.normal), t.fly.speed), false;
        float loud = std::min(0.6f, length(t.fly.speed) * 0.08f);
        t.fly.bounce(p(hit.point), p(hit.normal));
        if (loud > 0.1f) panes::play(t.glass ? panes::Noise::Fall : panes::Noise::Thump, w(t.fly.at), loud * 0.5f, 0.3f);
        if (t.fly.resting) break;
    }
    Object* top = panes::transformOf(t.object.object);
    Vec3 at = w(t.fly.at), turn{t.fly.turn, t.fly.turn * 0.37f, t.fly.resting ? 90 : 0.f};
    il::call(top, "set_position", {&at});
    il::call(top, "set_eulerAngles", {&turn});
    return t.fly.age < 20;
}

static void tick(const Frame& f) {
    for (size_t i = 0; i < things.size();)
        if (move(*things[i], f.dt)) i++;
        else drop(*things[i]), things.erase(things.begin() + i);
}

static void leave() {
    for (auto& t : things) drop(*t);
    things.clear();
}
}

extern const Module tossModule;
const Module tossModule{.name = "Toss", .tick = toss::tick, .leave = toss::leave};
