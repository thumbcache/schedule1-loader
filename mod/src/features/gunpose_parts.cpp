#include "gunpose_parts.hpp"
#include "models.hpp"

namespace gunpose {
V vec(Object* t, const char* getter) { return il::value(il::call(t, getter), V{}); }
Q quat(Object* t, const char* getter) { return il::value(il::call(t, getter), Q{}); }
void put(Object* t, const char* setter, V v) { il::call(t, setter, {&v}); }
void put(Object* t, const char* setter, Q q) { il::call(t, setter, {&q}); }
Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }

static Object* childOf(Object* t, int i) {
    Object* child = il::call(t, "GetChild", {&i});
    return il::alive(child) ? child : nullptr;
}
static int childCount(Object* t) { return il::value(il::call(t, "get_childCount"), 0); }

Object* named(Object* t, const char* name, int depth) {
    if (!il::alive(t)) return nullptr;
    for (int i = 0, count = childCount(t); i < count; i++) {
        Object* child = childOf(t, i);
        if (!child) continue;
        if (il::text(il::call(child, "get_name")) == name) return child;
        if (Object* deeper = depth ? named(child, name, depth - 1) : nullptr) return deeper;
    }
    return nullptr;
}

static Object* component(Object* t, const char* type) {
    Object* found = il::call(t, "GetComponent", {il::typeOf(il::cls("UnityEngine", type))}, "Type");
    return il::alive(found) ? found : nullptr;
}

void eachMesh(Object* t, int depth, const std::function<void(Object*, Object*, Object*)>& visit) {
    if (!il::alive(t) || !il::value(il::call(il::call(t, "get_gameObject"), "get_activeSelf"), false)) return;
    Object *filter = component(t, "MeshFilter"), *renderer = component(t, "MeshRenderer");
    Object* mesh = filter && renderer && il::value(il::call(renderer, "get_enabled"), false) ? il::call(filter, "get_sharedMesh") : nullptr;
    if (il::alive(mesh)) visit(t, mesh, renderer);
    for (int i = 0, count = depth ? childCount(t) : 0; i < count; i++)
        if (Object* child = childOf(t, i)) eachMesh(child, depth - 1, visit);
}

static V point(Object* t, const char* name, V v) { return il::value(il::call(t, name, {&v}), V{}); }

void extents(Object* gun, float& top, float& rear) {
    top = -1, rear = 1;
    eachMesh(gun, 7, [&](Object* t, Object* mesh, Object*) {
        struct { V center, extent; } box = {};
        box = il::value(il::call(mesh, "get_bounds"), box);
        for (int i = 0; i < 8; i++) {
            V corner = box.center + V{i & 1 ? box.extent.x : -box.extent.x, i & 2 ? box.extent.y : -box.extent.y, i & 4 ? box.extent.z : -box.extent.z};
            V at = point(gun, "InverseTransformPoint", point(t, "TransformPoint", corner));
            top = std::max(top, at.y), rear = std::min(rear, at.z);
        }
    });
}

static void keep(Movers::Part& part, Object* node) {
    if (!node) return;
    part.node.set(node);
    part.at = vec(node, "get_localPosition"), part.turn = quat(node, "get_localRotation");
}

void Movers::find(Object* gun) {
    forget();
    keep(bolt, named(gun, "leet bolt", 7)), keep(magazine, named(gun, "leet mag", 7)), keep(lever, named(gun, "leet lever", 7));
    keep(barrel, named(gun, "leet barrel", 7)), keep(bead, barrel.node.object ? named(gun, "leet sight", 7) : nullptr);
    keep(flip, named(gun, "Flip", 7)), keep(cylinder, named(gun, "RevolverCylinder", 7));
    Object *shotgun = named(gun, "shotty", 5), *pistol = named(gun, "M1911", 3);
    if (shotgun && !bolt.node.object) keep(pump, named(shotgun, "Grip", 1));
    if (!pistol) return;
    keep(slide, named(named(pistol, "1911", 1), "Slide", 1));
    for (int i = 0, count = childCount(pistol); i < count; i++)
        if (Object* child = childOf(pistol, i); child && il::text(il::call(child, "get_name")) == "Magazine") keep(clip, child);
    if (clip.node.object) magazine.node.set(nullptr);
}

void Movers::read(Clock& clock) {
    if (il::alive(flip.node.object)) {
        Q now = quat(flip.node.object, "get_localRotation");
        clock.flip = flipping.read(std::clamp(2 * std::atan2(std::abs(now.z), std::abs(now.w)) * feel::degrees / flipOpen, 0.f, 1.f));
    }
    if (il::alive(pump.node.object)) clock.pump = pumping.read(std::clamp(vec(pump.node.object, "get_localPosition").x - pump.at.x, 0.f, 0.1f));
}

static void shift(const Movers::Part& part, V by) {
    if (il::alive(part.node.object)) put(part.node.object, "set_localPosition", part.at + by);
}
static void carry(const Movers::Part& part, V pivot, V by, Q turn) {
    if (!il::alive(part.node.object)) return;
    put(part.node.object, "set_localPosition", pivot + feel::turn(turn, part.at - pivot) + by);
    put(part.node.object, "set_localRotation", feel::unit(turn * part.turn));
}
static void swing(const Movers::Part& part, V hinge, float degrees) {
    if (!il::alive(part.node.object)) return;
    Q turn = feel::euler({0, 0, degrees});
    V pivot{-hinge.z, hinge.y, hinge.x};
    put(part.node.object, "set_localPosition", pivot + feel::turn(turn, part.at - pivot));
    put(part.node.object, "set_localRotation", feel::unit(turn * part.turn));
}

void Movers::apply(const Parts& p, const Hold& hold, const Clock& clock) {
    shift(bolt, {p.bolt, 0, 0});
    V m = hold.magLow, by = p.magazine;
    Q turn = feel::euler(p.magazineTurn);
    carry(magazine, {-m.z, m.y, m.x}, {-by.z, by.y, by.x}, {-turn.z, turn.y, turn.x, turn.w});
    swing(lever, hold.hinge, leverOpen * p.lever);
    swing(barrel, hold.hinge, breakOpenTurn * p.hinge), swing(bead, hold.hinge, breakOpenTurn * p.hinge);
    bool busy = hold.feed == Box && (clock.phase == Swap || p.slide > 0 || feel::size(p.magazine) > 0);
    if (busy || moved) {
        shift(slide, {0, 0, p.slide});
        carry(clip, {-m.x, m.y, -m.z}, {-by.x, by.y, -by.z}, {-turn.x, turn.y, -turn.z, turn.w});
    }
    moved = busy;
    shareOut(p, clock);
}

void Movers::shareOut(const Parts& p, const Clock& clock) {
    bool open = p.flip > 0, turned = p.spin != 0, racked = clock.inspect >= 0 && p.bolt > 0;
    float opened = std::max(p.flip, clock.flip);
    if (flipping.write(opened, open) && il::alive(flip.node.object)) put(flip.node.object, "set_localRotation", feel::unit(flip.turn * feel::euler({0, 0, flipOpen * opened})));
    float back = racked ? p.bolt : clock.pump;
    if (pumping.write(back, racked)) shift(pump, {back, 0, 0});
    if (turned && !spinning.on && il::alive(cylinder.node.object)) cylinder.turn = quat(cylinder.node.object, "get_localRotation");
    if (spinning.write(p.spin, turned) && il::alive(cylinder.node.object)) put(cylinder.node.object, "set_localRotation", feel::unit(feel::euler({0, 0, p.spin}) * cylinder.turn));
}

void Movers::forget() {
    for (Part* p : {&bolt, &magazine, &slide, &clip, &lever, &barrel, &bead, &flip, &pump, &cylinder}) p->node.set(nullptr);
    *this = {};
}

static float ratio(float a, float b) { return std::abs(b) > 1e-6f ? a / b : 1; }

bool Copy::make(Object* hand, Object* gun) {
    destroy();
    if (!il::alive(hand) || !il::alive(gun)) return false;
    Object* made = il::create(il::cls("UnityEngine", "GameObject"));
    bool ok = false, world = false;
    il::call(made, ".ctor", {il::str("leet holster")}, "String", &ok);
    if (!ok) return false;
    root.set(il::call(made, "get_transform"));
    il::call(root.object, "SetParent", {hand, &world}, "Transform,Boolean");
    put(root.object, "set_localPosition", vec(gun, "get_localPosition")), put(root.object, "set_localRotation", quat(gun, "get_localRotation"));
    put(root.object, "set_localScale", vec(gun, "get_localScale"));
    V whole = vec(root.object, "get_lossyScale");
    int layer = 0, count = 0;
    eachMesh(gun, 7, [&](Object* t, Object* mesh, Object* renderer) {
        if (count >= 24) return;
        layer = il::value(il::call(il::call(t, "get_gameObject"), "get_layer"), 0);
        Object* copy = models::attach(root.object, "leet part", mesh, il::array(il::call(renderer, "get_sharedMaterials")), layer);
        Object* at = transformOf(copy);
        if (!at) return;
        V size = vec(t, "get_lossyScale");
        size = {ratio(size.x, whole.x), ratio(size.y, whole.y), ratio(size.z, whole.z)};
        put(at, "set_position", vec(t, "get_position")), put(at, "set_rotation", quat(t, "get_rotation")), put(at, "set_localScale", size);
        count++;
    });
    if (!count) destroy();
    return count > 0;
}

void Copy::destroy() {
    if (il::alive(root.object)) il::callStatic(il::cls("UnityEngine", "Object"), "Destroy", {il::call(root.object, "get_gameObject")}, "Object");
    root.set(nullptr);
}
}
