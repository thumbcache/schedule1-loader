#include "spew.hpp"
#include "camera_cast.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include "places_build.hpp"
#include "spew_core.hpp"
#include <cstring>
#include <utility>

namespace spew {
static auto& flow = *new Flow;
static auto& sheet = *new Sheet;
static il::Held object, mesh;
static bool failed, shown, still;
static float settled;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static void destroy(il::Held& h) {
    if (il::alive(h.object)) il::callStatic(unity("Object"), "Destroy", {h.object}, "Object");
    h.set(nullptr);
}

void pour(V mouth, V way, float much, float dt) { flow.pour(mouth, use::unit(way), much, dt); }

static bool build() {
    if (il::alive(object.object)) return true;
    if (std::exchange(failed, true)) return false;
    Object *wet = places::paint("paint-a07f34"), *bits = places::paint("paint-8a4a22"), *m = il::create(unity("Mesh")), *made = il::create(unity("GameObject")), *list = il::newArray(unity("Material"), 2);
    bool a = false, b = false, off = false;
    if (m) il::call(m, ".ctor", {}, nullptr, &a);
    if (made) il::call(made, ".ctor", {il::str("leet sick")}, "String", &b);
    if (!a || !b || !list || !wet || !bits) return logf("spew: could not be made"), false;
    mesh.set(m), object.set(made);
    float shine = 0.88f;
    for (Object* look : {wet, bits}) il::call(look, "SetFloat", {il::str("_Smoothness"), &shine}, "String,Single");
    il::call(m, "MarkDynamic");
    Object *filter = il::call(made, "AddComponent", {il::typeOf(unity("MeshFilter"))}, "Type"), *renderer = il::call(made, "AddComponent", {il::typeOf(unity("MeshRenderer"))}, "Type");
    if (!il::alive(filter) || !il::alive(renderer)) return destroy(object), false;
    il::put(list, 0, wet), il::put(list, 1, bits);
    il::call(filter, "set_sharedMesh", {m}), il::call(renderer, "set_sharedMaterials", {list});
    il::call(made, "SetActive", {&off});
    failed = shown = false;
    logf("spew: ok");
    return true;
}

static Object* arrayOf(Class* type, const void* data, size_t count, size_t each) {
    Object* made = il::newArray(type, count);
    if (made && count) memcpy((char*)made + 0x20, data, count * each);
    return made;
}

static void draw() {
    flow.draw(sheet);
    bool any = !sheet.points.empty(), keep = false;
    if (any != shown) il::call(object.object, "SetActive", {&any}), shown = any;
    if (!any) return;
    Object *m = mesh.object, *points = arrayOf(unity("Vector3"), sheet.points.data(), sheet.points.size(), 12), *normals = arrayOf(unity("Vector3"), sheet.normals.data(), sheet.normals.size(), 12);
    if (!points || !normals) return;
    int parts = 2, wide = 1;
    il::call(m, "Clear");
    il::call(m, "set_indexFormat", {&wide});
    il::call(m, "set_vertices", {points}), il::call(m, "set_normals", {normals}), il::call(m, "set_subMeshCount", {&parts});
    for (int i = 0; i < parts; i++)
        if (Object* index = arrayOf(il::cls("System", "Int32"), sheet.index[i].data(), sheet.index[i].size(), 4)) il::call(m, "SetTriangles", {index, &i, &keep}, "Int32[],Int32,Boolean");
    il::call(m, "RecalculateBounds");
}

static void tick(const Frame& f) {
    if (f.paused || (flow.idle() && !shown)) return;
    if (!build()) return flow.drops.clear(), flow.splats.clear();
    size_t before = flow.splats.size();
    for (size_t i = 0; i < flow.drops.size();) {
        Drop& d = flow.drops[i];
        float length = use::length(d.speed) * f.dt + 0.01f;
        camera::Hit hit = camera::ray(d.at, use::unit(d.speed), length, camera::SolidMark);
        if (!hit.any) { i++; continue; }
        flow.land(d, hit.point, hit.normal), flow.drops.erase(flow.drops.begin() + i);
    }
    flow.step(f.dt);
    settled = flow.drops.empty() && flow.splats.size() == before ? settled + f.dt : 0;
    still = settled > 2 && flow.splats.size() && flow.splats.front().age < 225;
    if (!still) draw();
}

static void leave() {
    flow = {}, settled = 0;
    destroy(object), destroy(mesh), failed = shown = false;
}
}

extern const Module spewModule;
const Module spewModule{.name = "Sick", .tick = spew::tick, .leave = spew::leave};
