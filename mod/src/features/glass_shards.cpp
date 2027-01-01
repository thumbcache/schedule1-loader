#include "glass_break.hpp"
#include <cstring>

namespace panes {
struct Slot {
    il::Held object, mesh, plain, edge, cloud, haze, points, normals;
    Swarm swarm;
    Landing landed;
    float age = 0, rang = 0;
    int look = 0, falls = 0;
    size_t next = 0;
    bool active = false, shown = false, misty = false;
};
static constexpr float life = 75, fading = 4, mist = 1.1f, farthest = 75;
static constexpr int mostShards = 1400, mostAsks = 14, mostRechecks = 2;
static Slot pool[12];
static il::Held puff, soft;

static void show(il::Held& held, bool on) {
    if (il::alive(held.object)) il::call(held.object, "SetActive", {&on});
}

static void stop(Slot& b) {
    show(b.object, false);
    show(b.cloud, false);
    b.points.set(nullptr), b.normals.set(nullptr);
    b.swarm = {};
    b.active = b.shown = b.misty = false;
}

void clearShards() {
    for (auto& b : pool) {
        stop(b);
        for (il::Held* h : {&b.object, &b.cloud, &b.mesh, &b.plain, &b.edge, &b.haze}) destroy(h->object), h->set(nullptr);
    }
}

int liveShards() {
    int sum = 0;
    for (auto& b : pool)
        if (b.active) sum += (int)b.swarm.shards.size();
    return sum;
}

static Slot& spare(int wanted) {
    while (true) {
        Slot *oldest = nullptr, *unused = nullptr;
        for (auto& b : pool) {
            if (!b.active) unused = unused ? unused : &b;
            else if (!oldest || b.age > oldest->age) oldest = &b;
        }
        if (unused && (!oldest || liveShards() + wanted <= mostShards)) return *unused;
        stop(*oldest);
    }
}

static Object* shell(const char* name, Object* mesh, const std::vector<Object*>& materials) {
    Object* made = il::create(engineClass("GameObject"));
    bool ok = false, on = false;
    int none = 0;
    if (made) il::call(made, ".ctor", {il::str(name)}, "String", &ok);
    if (!ok) return nullptr;
    il::call(made, "SetActive", {&on});
    Object* filter = il::call(made, "AddComponent", {il::typeOf(engineClass("MeshFilter"))}, "Type");
    Object* renderer = il::call(made, "AddComponent", {il::typeOf(engineClass("MeshRenderer"))}, "Type");
    Object* list = il::newArray(engineClass("Material"), materials.size());
    if (!il::alive(filter) || !il::alive(renderer) || !list) return destroy(made), nullptr;
    memcpy((char*)list + 0x20, materials.data(), materials.size() * sizeof(Object*));
    il::call(filter, "set_sharedMesh", {mesh});
    il::call(renderer, "set_sharedMaterials", {list});
    il::call(renderer, "set_shadowCastingMode", {&none});
    return made;
}

static bool ready(Slot& b) {
    if (il::alive(b.object.object) && il::alive(b.mesh.object) && il::alive(b.plain.object) && il::alive(b.edge.object)) return true;
    for (il::Held* h : {&b.object, &b.mesh, &b.plain, &b.edge}) destroy(h->object), h->set(nullptr);
    Object* mesh = il::create(engineClass("Mesh"));
    bool ok = false;
    if (mesh) il::call(mesh, ".ctor", {}, nullptr, &ok);
    if (!ok) return false;
    b.mesh.set(mesh);
    il::call(mesh, "MarkDynamic");
    b.plain.set(ownCopy(Clear)), b.edge.set(ownCopy(Edge));
    if (!il::alive(b.plain.object) || !il::alive(b.edge.object)) return false;
    b.object.set(shell("leet glass shards", mesh, {b.plain.object, b.edge.object}));
    return il::alive(b.object.object);
}

static Object* softImage() {
    if (il::alive(soft.object)) return soft.object;
    static constexpr int wide = 64;
    int size = wide, rgba = 4, keep = 32;
    bool mips = false, linear = false, sealed = true, ok = false;
    Object* made = il::create(engineClass("Texture2D"));
    if (made) il::call(made, ".ctor", {&size, &size, &rgba, &mips, &linear}, "Int32,Int32,TextureFormat,Boolean,Boolean", &ok);
    Object* raw = ok ? il::newArray(il::cls("System", "Byte"), wide * wide * 4) : nullptr;
    if (!raw) return nullptr;
    auto* out = (uint8_t*)raw + 0x20;
    for (int y = 0; y < wide; y++)
        for (int x = 0; x < wide; x++, out += 4) {
            float dx = (x + 0.5f) / wide * 2 - 1, dy = (y + 0.5f) / wide * 2 - 1, away = std::min(1.f, dx * dx + dy * dy);
            out[0] = out[1] = out[2] = 255, out[3] = (uint8_t)(255 * (1 - away) * (1 - away));
        }
    il::call(made, "LoadRawTextureData", {raw}, "Byte[]", &ok);
    if (ok) il::call(made, "Apply", {&mips, &sealed}, "Boolean,Boolean", &ok);
    if (!ok) return nullptr;
    il::call(made, "set_hideFlags", {&keep});
    soft.set(made);
    return made;
}

static Object* puffMesh() {
    if (il::alive(puff.object)) return puff.object;
    Sheet s;
    cut::Dice dice(5);
    for (int i = 0; i < 7; i++) {
        Vec3 at{dice.range(-0.5f, 0.5f), dice.range(-0.45f, 0.45f), dice.range(-0.1f, 0.1f)};
        float half = dice.range(0.3f, 0.6f), turn = dice.range(0, 1.5f), c = std::cos(turn) * half, d = std::sin(turn) * half;
        Vec3 p[4] = {at + Vec3{-c + d, -d - c, 0}, at + Vec3{c + d, d - c, 0}, at + Vec3{c - d, d + c, 0}, at + Vec3{-c - d, -d + c, 0}};
        static constexpr Vec2 corner[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (auto t : {std::array<int, 3>{0, 2, 1}, std::array<int, 3>{0, 3, 2}}) {
            size_t first = s.uv.size();
            s.triangle(0, p[t[0]], p[t[1]], p[t[2]], {0, 0.7f, -0.7f});
            for (int k = 0; k < 3; k++) s.uv[first + k] = corner[t[k]];
        }
    }
    int keep = 32;
    Object* made = meshOf(s);
    if (made) il::call(made, "set_hideFlags", {&keep});
    puff.set(made);
    return made;
}

static void startMist(Slot& b) {
    if (!il::alive(b.cloud.object) || !il::alive(b.haze.object)) {
        destroy(b.haze.object), b.haze.set(nullptr);
        Object *mesh = puffMesh(), *image = softImage();
        if (!mesh || !image) return;
        b.haze.set(ownCopy(Dust));
        if (!il::alive(b.haze.object)) return;
        il::call(b.haze.object, "SetTexture", {il::str("_BaseMap"), image}, "String,Texture");
        b.cloud.set(shell("leet glass dust", mesh, {b.haze.object}));
    }
    b.misty = il::alive(b.cloud.object);
    fade(b.haze.object, Dust, 0);
    show(b.cloud, true);
}

static void drift(Slot& b, float room, const Pose& eye) {
    if (!b.misty) return;
    if (b.age > mist) {
        b.misty = false;
        return show(b.cloud, false);
    }
    float part = b.age / mist, size = room * (0.35f + 0.75f * std::sqrt(part));
    Vec3 at = b.swarm.origin + Vec3{0, -0.35f * part * room, 0}, scale{size, size, size};
    Quat turn = eye.turn;
    Object* t = transformOf(b.cloud.object);
    il::call(t, "SetPositionAndRotation", {&at, &turn});
    il::call(t, "set_localScale", {&scale});
    fade(b.haze.object, Dust, (1 - part) * (1 - part) * std::min(1.f, b.age * 25));
}

static bool rides(int collider) {
    Object* c = il::callStatic(engineClass("Object"), "FindObjectFromInstanceID", {&collider});
    return il::alive(c) && il::alive(il::call(c, "get_attachedRigidbody"));
}

static bool ray(Vec3 from, Vec3 way, float range, Vec3& point, Vec3& normal) {
    way = unit(way);
    for (int tries = 0; tries < 6 && range > 0.01f; tries++) {
        struct { Vec3 point, normal; uint32_t face; float distance; Vec2 uv; int32_t collider; int32_t spare[4]; } hit{};
        int mask = 1 | 1 << 24 | 1 << 15 | 1 << 18, solidOnly = 1;
        if (!il::value(il::callStatic(engineClass("Physics"), "Raycast", {&from, &way, &hit, &range, &mask, &solidOnly}, "Vector3,Vector3,RaycastHit,Single,Int32,QueryTriggerInteraction"), false)) return false;
        if (!rides(hit.collider)) {
            point = hit.point, normal = hit.normal;
            return true;
        }
        from = hit.point + way * 0.03f, range -= hit.distance + 0.03f;
    }
    return false;
}

static float groundUnder(Vec3 at, Vec3 speed, float otherwise) {
    Vec3 point, normal, down{0, -1, 0};
    for (Vec3 from : {at + Vec3{speed.x * 0.35f, 0.05f, speed.z * 0.35f}, at})
        if (ray(from, down, 40, point, normal) && normal.y > 0.6f) return point.y;
    return otherwise;
}

static bool start(Slot& b) {
    Sheet now = b.swarm.posed();
    now.uv = b.swarm.base.uv;
    now.faces = std::move(b.swarm.base.faces);
    il::call(b.mesh.object, "Clear");
    if (!fill(b.mesh.object, now)) return false;
    b.points.set(pointsOf(now.points)), b.normals.set(pointsOf(now.normals));
    il::call(transformOf(b.object.object), "set_position", {&b.swarm.origin});
    fade(b.plain.object, b.look, 1), fade(b.edge.object, Edge, 1);
    show(b.object, true);
    b.shown = true;
    return b.points.object && b.normals.object;
}

void burst(const Site& site, const Pose& pose, const Blow& blow) {
    if (!look(Clear)) return;
    Slot& b = spare(site.make == cut::Make::Plain ? blow.wanted * 3 : 300);
    b.look = blow.open ? Clear : Tinted;
    b.age = b.rang = 0, b.falls = 0, b.landed = {}, b.active = true;
    b.swarm = swarmOf(site, pose, blow);
    if (b.swarm.shards.empty() || !ready(b) || !start(b)) return stop(b);
    Vec3 point, normal;
    if (blow.open && ray(b.swarm.origin + blow.push * 0.15f, blow.push, 6, point, normal) && std::fabs(normal.y) < 0.5f) b.swarm.walled = true, b.swarm.wall = point, b.swarm.wallFace = normal;
    b.swarm.floor = groundUnder(b.swarm.origin, blow.push * blow.force, b.swarm.origin.y - 1);
    startMist(b);
}

static void askFloors(Swarm& w, int& asks) {
    for (auto& c : w.clumps) {
        if (asks <= 0) return;
        if (c.asked) continue;
        asks--, c.asked = true;
        c.floor = groundUnder(c.at, c.speed, w.floor);
    }
    for (auto& s : w.shards) {
        if (asks <= 0) return;
        if (s.asked || s.chip || s.clump >= 0) continue;
        asks--, s.asked = true;
        Vec3 point, normal;
        if (ray(s.at + Vec3{0, 0.25f, 0}, {0, -1, 0}, 40, point, normal) && normal.y > 0.6f && point.y < s.floor + 0.3f) {
            if (std::fabs(point.y - s.floor) > 0.02f) s.still = s.down = false;
            s.floor = point.y;
        }
    }
}

static void recheck(Slot& b) {
    Swarm& w = b.swarm;
    for (int left = mostRechecks; left > 0 && !w.shards.empty(); left--) {
        Shard& s = w.shards[b.next++ % w.shards.size()];
        Vec3 point, normal;
        if (!s.still || !ray(s.at + Vec3{0, 0.1f, 0}, {0, -1, 0}, 40, point, normal) || point.y > s.floor - 0.05f) continue;
        s.floor = point.y, s.asked = true, s.still = s.down = false, s.bounces = 0, s.speed = s.spin = {};
        w.still--;
    }
}

static void ring(Slot& b, const Pose& eye) {
    if (!b.landed.count || b.falls >= 7 || b.age - b.rang < 0.17f) return;
    if (length(b.landed.at - eye.at) < 45) {
        float loud = std::clamp(0.22f + b.landed.size * 0.9f + b.landed.count * 0.03f, 0.2f, 1.f);
        play(Noise::Fall, b.landed.at, b.falls ? loud * 0.7f : loud, std::clamp(b.landed.size * 2, 0.2f, 1.6f));
    }
    b.falls++, b.rang = b.age, b.landed = {};
}

static void run(Slot& b, float dt, int& asks, const Pose& eye) {
    b.age += dt;
    if (b.age > life || !il::alive(b.object.object) || !il::alive(b.mesh.object)) return stop(b);
    bool nearby = length(b.swarm.origin - eye.at) < farthest;
    if (nearby != b.shown) show(b.object, b.shown = nearby);
    drift(b, std::max(0.25f, 0.5f * b.swarm.reach), eye);
    if (b.age > life - fading) {
        float left = (life - b.age) / fading;
        fade(b.plain.object, b.look, left), fade(b.edge.object, Edge, left);
    }
    recheck(b);
    if (b.swarm.resting()) return;
    askFloors(b.swarm, asks);
    b.swarm.step(dt, b.landed);
    ring(b, eye);
    b.swarm.pose((Vec3*)((char*)b.points.object + 0x20), (Vec3*)((char*)b.normals.object + 0x20));
    il::call(b.mesh.object, "set_vertices", {b.points.object});
    il::call(b.mesh.object, "set_normals", {b.normals.object});
    il::call(b.mesh.object, "RecalculateBounds");
}

static void walk(Vec3 eye) {
    static Vec3 last;
    float moved = std::hypot(eye.x - last.x, eye.z - last.z);
    if (moved < 0.6f) return;
    last = eye;
    if (moved > 4) return;
    int under = 0;
    Vec3 at = eye;
    for (auto& b : pool) {
        if (!b.active || length(b.swarm.origin - eye) > 12) continue;
        for (auto& s : b.swarm.shards) {
            float high = eye.y - s.at.y;
            if (!s.still || high < 0.5f || high > 2.2f || std::hypot(s.at.x - eye.x, s.at.z - eye.z) > 0.34f) continue;
            under += s.chip ? 1 : 3, at = s.at;
        }
    }
    if (under) play(Noise::Crunch, at, std::clamp(0.2f + under * 0.035f, 0.2f, 0.8f));
}

void fly(float dt, const Pose& eye) {
    int asks = mostAsks;
    dt = std::min(dt, 0.05f);
    if (dt <= 0) return;
    for (auto& b : pool)
        if (b.active) run(b, dt, asks, eye);
    walk(eye.at);
}
}
