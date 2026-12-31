#include "glass_break.hpp"

namespace panes {
struct Burst {
    il::Held object, mesh, material;
    Swarm swarm;
    float age = 0;
    int look = 0, rest = 0;
    bool active = false, rang = false;
};
static constexpr float life = 16, fading = 3;
static Burst pool[10];

static void stop(Burst& b) {
    destroy(b.object.object);
    destroy(b.mesh.object);
    destroy(b.material.object);
    b.object.set(nullptr), b.mesh.set(nullptr), b.material.set(nullptr);
    b.swarm = {};
    b.active = false;
}

void clearShards() {
    for (auto& b : pool) stop(b);
}

static Burst& spare() {
    Burst* oldest = &pool[0];
    for (auto& b : pool) {
        if (!b.active) return b;
        if (b.age > oldest->age) oldest = &b;
    }
    stop(*oldest);
    return *oldest;
}

static bool show(Burst& b) {
    Sheet now = b.swarm.posed();
    now.uv = b.swarm.base.uv;
    now.faces = b.swarm.base.faces;
    Object* mesh = meshOf(now);
    Object* material = mesh ? ownCopy(b.look) : nullptr;
    Object* made = material ? il::create(engineClass("GameObject")) : nullptr;
    b.mesh.set(mesh), b.material.set(material);
    bool ok = false;
    if (made) il::call(made, ".ctor", {il::str("leet glass shards")}, "String", &ok);
    if (!ok) return false;
    b.object.set(made);
    il::call(transformOf(made), "set_position", {&b.swarm.origin});
    Object* filter = il::call(made, "AddComponent", {il::typeOf(engineClass("MeshFilter"))}, "Type");
    Object* renderer = il::call(made, "AddComponent", {il::typeOf(engineClass("MeshRenderer"))}, "Type");
    if (!il::alive(filter) || !il::alive(renderer)) return false;
    il::call(mesh, "MarkDynamic");
    il::call(filter, "set_sharedMesh", {mesh});
    il::call(renderer, "set_sharedMaterial", {material});
    int none = 0;
    il::call(renderer, "set_shadowCastingMode", {&none});
    return true;
}

void burst(const Flat& flat, const Pose& pose, cut::P hit, Vec3 push, float force, uint32_t seed, bool open, int wanted) {
    if (!look(Clear)) return;
    Burst& b = spare();
    b.look = open ? Clear : Tinted;
    b.age = 0, b.rest = 0, b.active = true, b.rang = false;
    b.swarm = swarmOf(flat, pose, hit, push, force, seed, open, wanted);
    if (b.swarm.shards.empty() || !show(b)) stop(b);
}

static void askFloor(Shard& s) {
    s.asked = true;
    struct { Vec3 point, normal; uint32_t face; float distance; Vec2 uv; int32_t collider; int32_t spare[4]; } hit{};
    Vec3 from = s.at + Vec3{s.speed.x * 0.4f, 0.05f, s.speed.z * 0.4f}, downward{0, -1, 0};
    float farness = 40;
    int mask = 1 | 1 << 24 | 1 << 15 | 1 << 18;
    if (il::value(il::callStatic(engineClass("Physics"), "Raycast", {&from, &downward, &hit, &farness, &mask}, "Vector3,Vector3,RaycastHit,Single,Int32"), false)) s.floor = hit.point.y;
    else if (il::value(il::callStatic(engineClass("Physics"), "Raycast", {&s.at, &downward, &hit, &farness, &mask}, "Vector3,Vector3,RaycastHit,Single,Int32"), false)) s.floor = hit.point.y;
}

static void run(Burst& b, float dt, int& asks) {
    b.age += dt;
    if (b.age > life || !il::alive(b.object.object) || !il::alive(b.mesh.object)) return stop(b);
    if (b.age > life - fading) fade(b.material.object, b.look, (life - b.age) / fading);
    if (b.rest == (int)b.swarm.shards.size()) return;
    b.rest = 0;
    int landed = 0;
    for (auto& s : b.swarm.shards) {
        if (!s.asked && asks > 0) asks--, askFloor(s);
        if (s.still) {
            b.rest++;
            continue;
        }
        glide(s, dt);
        if (s.at.y < b.swarm.origin.y - 60) s.still = true;
        landed += s.bounced || s.down;
    }
    if (!b.rang && landed * 5 > (int)b.swarm.shards.size()) {
        b.rang = true;
        play(Noise::Tinkle, {b.swarm.origin.x, b.swarm.shards[0].floor > -1e20f ? b.swarm.shards[0].floor : b.swarm.origin.y, b.swarm.origin.z}, 0.6f);
    }
    fill(b.mesh.object, b.swarm.posed(), false);
    il::call(b.mesh.object, "RecalculateBounds");
}

void fly(float dt) {
    int asks = 12;
    dt = std::min(dt, 0.05f);
    for (auto& b : pool)
        if (b.active) run(b, dt, asks);
}
}
