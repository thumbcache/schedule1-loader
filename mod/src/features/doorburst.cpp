#include "doorburst.hpp"
#include "camera.hpp"
#include "camera_cast.hpp"
#include "frame.hpp"
#include "glass_break.hpp"
#include "il2cpp.hpp"
#include "moves.hpp"
#include "robbery.hpp"
#include "splinters_core.hpp"
#include "swing_core.hpp"
#include <cstring>
#include <memory>

namespace doorburst {
using splinters::looks;
using use::V;
struct Leaf {
    il::Held door, pivot, turning;
    std::vector<il::Held> boxes;
    insides::Burst burst;
    V lock, inward;
    float speed = 0, angle = 0, waited = 0;
    bool flying = false;
};
static auto& leaves = *new std::vector<std::unique_ptr<Leaf>>;
static auto& heap = *new splinters::Heap;
static auto& sheet = *new splinters::Sheet;
static auto& ground = *new splinters::Ground;
static il::Held object, mesh, image, paints[looks];
static bool failed, shown;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static void destroy(il::Held& h) {
    if (il::alive(h.object)) il::callStatic(unity("Object"), "Destroy", {h.object}, "Object");
    h.set(nullptr);
}
static void solid(Leaf& l, bool on) {
    bool through = !on;
    for (auto& b : l.boxes)
        if (il::alive(b.object)) il::call(b.object, "set_isTrigger", {&through});
}
static void letGo(Leaf& l) {
    solid(l, true);
    if (il::alive(l.pivot.object)) il::write(l.pivot.object, "SwingSpeed", l.speed);
    for (auto& b : l.boxes) b.set(nullptr);
    l.boxes.clear(), l.door.set(nullptr), l.pivot.set(nullptr), l.turning.set(nullptr);
}

static float floorUnder(V at) {
    camera::Hit hit = camera::ray(at, {0, -1, 0}, 3, camera::SolidView);
    return hit.any ? hit.point.y : at.y - 1;
}

void splinter(V lock, V inward) {
    V way = use::unit(V{inward.x, 0, inward.z}, {0, 0, 1});
    ground = {lock, way, floorUnder(lock + way * 0.9f), floorUnder(lock - way * 0.6f)};
    heap.burst(lock, way, 120);
}

static void crack(V lock, V inward) {
    V middle = lock + inward * 0.1f, gap = moves::feetNow() - lock;
    robbery::noise(robbery::Noise::Thud, {lock.x, lock.y, lock.z}, 1);
    panes::play(panes::Noise::Splinter, {middle.x, middle.y, middle.z}, 1, 2);
    splinter(lock, inward);
    if (std::hypot(gap.x, gap.z) < 4) moves::jolt(7, 1.5f, -3.5f);
}

static void blow(Leaf& l) {
    float from = use::twistOf(camera::quat(l.turning.object, "get_localRotation"));
    l.flying = true, l.burst.start(std::clamp(from / l.angle, 0.f, 0.9f), 7, 0), solid(l, false);
    crack(l.lock, l.inward);
}

void force(Object* door, V lock, V inward) {
    if (!il::alive(door)) return;
    if (il::value(il::call(door, "get_IsOpen"), false) && il::value(il::call(door, "get_timeInCurrentState"), 9.f) > 1.5f) return;
    Object* whole = il::call(door, "get_gameObject");
    bool turns = false;
    for (Object* pivot : il::under(whole, il::cls("ScheduleOne.Doors", "PivotDoor"))) {
        Object* turning = il::alive(pivot) ? il::get<Object*>(pivot, "DoorTransform", nullptr) : nullptr;
        turns |= il::alive(turning);
        if (!il::alive(turning) || std::any_of(leaves.begin(), leaves.end(), [&](auto& l) { return il::nativePtr(l->pivot.object) == il::nativePtr(pivot); })) continue;
        auto l = std::make_unique<Leaf>();
        l->door.set(door), l->pivot.set(pivot), l->turning.set(turning), l->lock = lock, l->inward = inward;
        l->speed = il::get<float>(pivot, "SwingSpeed", 5.f);
        for (Object* box : il::under(il::call(turning, "get_gameObject"), unity("Collider")))
            if (il::alive(box) && !il::value(il::call(box, "get_isTrigger"), true)) l->boxes.emplace_back().set(box);
        il::write(pivot, "SwingSpeed", 0.f);
        leaves.push_back(std::move(l));
    }
    if (!turns) logf("doorburst: this door has no turning leaf"), crack(lock, inward);
}

static bool swing(Leaf& l, float dt) {
    if (!il::alive(l.door.object) || !il::alive(l.pivot.object) || !il::alive(l.turning.object)) return false;
    bool opened = il::value(il::call(l.door.object, "get_IsOpen"), false);
    float angle = il::get<float>(l.pivot.object, "targetDoorAngle", 0.f);
    if (!l.flying) {
        if (!opened || std::abs(angle) < 1) return (l.waited += dt) < 5;
        l.angle = angle, blow(l);
    }
    if (!opened || angle != l.angle) return false;
    float hit = l.burst.step(dt);
    camera::put(l.turning.object, "set_localRotation", use::around({0, 1, 0}, l.angle * l.burst.at));
    if (hit > 0.6f) {
        float loud = std::min(1.f, hit / 7);
        robbery::noise(robbery::Noise::Thud, {l.lock.x, l.lock.y, l.lock.z}, loud), robbery::noise(robbery::Noise::Rattle, {l.lock.x, l.lock.y, l.lock.z}, loud * 0.8f);
    }
    return l.burst.on;
}

static Object* texture() {
    if (il::alive(image.object)) return image.object;
    int size = 64, rgba = 4, keep = 32;
    bool mips = false, linear = false, sealed = true, ok = false;
    Object *made = il::create(unity("Texture2D")), *raw = il::newArray(il::cls("System", "Byte"), (size_t)size * size * 4);
    if (made) il::call(made, ".ctor", {&size, &size, &rgba, &mips, &linear}, "Int32,Int32,TextureFormat,Boolean,Boolean", &ok);
    if (!ok || !raw) return nullptr;
    auto bytes = splinters::grain(size);
    memcpy((char*)raw + 0x20, bytes.data(), bytes.size());
    il::call(made, "LoadRawTextureData", {raw}, "Byte[]", &ok);
    if (ok) il::call(made, "Apply", {&mips, &sealed}, "Boolean,Boolean", &ok);
    if (!ok) return nullptr;
    il::call(made, "set_hideFlags", {&keep});
    image.set(made);
    return made;
}

static Object* paint(int look) {
    static const float tones[looks][4] = {{0.78f, 0.58f, 0.36f, 1}, {0.2f, 0.16f, 0.13f, 1}};
    Object *shader = il::callStatic(unity("Shader"), "Find", {il::str("Universal Render Pipeline/Lit")}), *picture = texture();
    Object* made = il::alive(shader) ? il::create(unity("Material")) : nullptr;
    bool ok = false;
    int keep = 32;
    if (made) il::call(made, ".ctor", {shader}, "Shader", &ok);
    if (!ok || !picture) return nullptr;
    float tone[4], rough = look ? 0.38f : 0.12f, both = 0;
    memcpy(tone, tones[look], sizeof tone);
    il::call(made, "SetColor", {il::str("_BaseColor"), tone}, "String,Color");
    il::call(made, "SetFloat", {il::str("_Smoothness"), &rough}, "String,Single");
    il::call(made, "SetFloat", {il::str("_Cull"), &both}, "String,Single");
    il::call(made, "SetTexture", {il::str("_BaseMap"), picture}, "String,Texture");
    il::call(made, "set_hideFlags", {&keep});
    return made;
}

static bool build() {
    if (il::alive(object.object)) return true;
    if (failed) return false;
    failed = true;
    for (int i = 0; i < looks; i++) {
        destroy(paints[i]), paints[i].set(paint(i));
        if (!il::alive(paints[i].object)) return logf("doorburst: splinters could not be made"), false;
    }
    Object *m = il::create(unity("Mesh")), *made = il::create(unity("GameObject")), *list = il::newArray(unity("Material"), looks);
    bool a = false, b = false;
    if (m) il::call(m, ".ctor", {}, nullptr, &a);
    if (made) il::call(made, ".ctor", {il::str("leet splinters")}, "String", &b);
    if (!a || !b || !list) return false;
    mesh.set(m), object.set(made);
    il::call(m, "MarkDynamic");
    Object *filter = il::call(made, "AddComponent", {il::typeOf(unity("MeshFilter"))}, "Type"), *renderer = il::call(made, "AddComponent", {il::typeOf(unity("MeshRenderer"))}, "Type");
    if (!il::alive(filter) || !il::alive(renderer)) return destroy(object), false;
    for (int i = 0; i < looks; i++) il::put(list, i, paints[i].object);
    il::call(filter, "set_sharedMesh", {m}), il::call(renderer, "set_sharedMaterials", {list});
    failed = false, shown = true;
    logf("doorburst: splinters ok");
    return true;
}

static Object* arrayOf(Class* type, const void* data, size_t count, size_t each) {
    Object* made = il::newArray(type, count);
    if (made && count) memcpy((char*)made + 0x20, data, count * each);
    return made;
}

static void draw() {
    bool any = !heap.list.empty();
    if (!build()) return heap.list.clear();
    if (any != shown) il::call(object.object, "SetActive", {&any}), shown = any;
    if (!any) return;
    heap.draw(sheet);
    Object* m = mesh.object;
    Object *points = arrayOf(unity("Vector3"), sheet.points.data(), sheet.points.size(), 12), *normals = arrayOf(unity("Vector3"), sheet.normals.data(), sheet.normals.size(), 12), *uv = arrayOf(unity("Vector2"), sheet.uv.data(), sheet.uv.size() / 2, 8);
    if (!points || !normals || !uv) return;
    bool keep = false;
    int parts = looks;
    il::call(m, "Clear");
    il::call(m, "set_vertices", {points}), il::call(m, "set_normals", {normals}), il::call(m, "set_uv", {uv}), il::call(m, "set_subMeshCount", {&parts});
    for (int i = 0; i < looks; i++)
        if (Object* index = arrayOf(il::cls("System", "Int32"), sheet.index[i].data(), sheet.index[i].size(), 4)) il::call(m, "SetTriangles", {index, &i, &keep}, "Int32[],Int32,Boolean");
    il::call(m, "RecalculateBounds");
}

void tick(const ::Frame& f) {
    std::erase_if(leaves, [&](auto& l) {
        bool stays = swing(*l, f.dt);
        if (!stays) letGo(*l);
        return !stays;
    });
    if (heap.list.empty()) return;
    bool moved = heap.step(f.dt, ground);
    if (moved || heap.list.empty()) draw();
}

void clear() {
    for (auto& l : leaves) letGo(*l);
    leaves.clear(), heap.list.clear();
    destroy(object), destroy(mesh), failed = false;
}
}
