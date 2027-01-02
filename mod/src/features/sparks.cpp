#include "sparks.hpp"
#include "camera.hpp"
#include "camera_cast.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include "sparks_core.hpp"
#include <cstring>

namespace sparks {
static auto& shower = *new Shower;
static auto& sheet = *new Sheet;
static il::Held object, mesh, image, looks[heats], lamp;
static bool failed, shown;
static float floorAt, lookDown;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static void destroy(il::Held& h) {
    if (il::alive(h.object)) il::callStatic(unity("Object"), "Destroy", {h.object}, "Object");
    h.set(nullptr);
}

static void floorBelow(V at) {
    if (lookDown > 0) return;
    lookDown = 0.25f;
    camera::Hit hit = camera::ray(at, {0, -1, 0}, 6, camera::SolidView);
    floorAt = hit.any ? hit.point.y : at.y - 6;
}

void grind(V at, V way, float much, float dt) { floorBelow(at), shower.grind(at, use::unit(way), much, dt); }
void burst(V at, V way, int count) { lookDown = 0, floorBelow(at), shower.burst(at, use::unit(way), count); }

static Object* texture() {
    if (il::alive(image.object)) return image.object;
    int size = 64, rgba = 4, keep = 32;
    bool mips = false, linear = false, sealed = true, ok = false;
    Object *made = il::create(unity("Texture2D")), *raw = il::newArray(il::cls("System", "Byte"), (size_t)size * size * 4);
    if (made) il::call(made, ".ctor", {&size, &size, &rgba, &mips, &linear}, "Int32,Int32,TextureFormat,Boolean,Boolean", &ok);
    if (!ok || !raw) return nullptr;
    auto bytes = picture(size);
    memcpy((char*)raw + 0x20, bytes.data(), bytes.size());
    il::call(made, "LoadRawTextureData", {raw}, "Byte[]", &ok);
    if (ok) il::call(made, "Apply", {&mips, &sealed}, "Boolean,Boolean", &ok);
    if (!ok) return nullptr;
    il::call(made, "set_hideFlags", {&keep});
    image.set(made);
    return made;
}

static void number(Object* m, const char* name, float v) { il::call(m, "SetFloat", {il::str(name), &v}, "String,Single"); }
static void colour(Object* m, const char* name, const float* rgb, float a) {
    float c[4] = {rgb[0], rgb[1], rgb[2], a};
    il::call(m, "SetColor", {il::str(name), c}, "String,Color");
}

static Object* look(int heat) {
    static const float hot[heats][3] = {{4.2f, 3.3f, 1.9f}, {3.4f, 1.9f, 0.62f}, {2.2f, 0.78f, 0.15f}, {0.95f, 0.2f, 0.03f}};
    bool lit = false, ok = false, off = false;
    Object *shader = il::callStatic(unity("Shader"), "Find", {il::str("Universal Render Pipeline/Particles/Unlit")}), *picture_ = texture();
    if (!il::alive(shader)) shader = il::callStatic(unity("Shader"), "Find", {il::str("Universal Render Pipeline/Lit")}), lit = true;
    Object* made = il::alive(shader) ? il::create(unity("Material")) : nullptr;
    int keep = 32, queue = 3006;
    if (made) il::call(made, ".ctor", {shader}, "Shader", &ok);
    if (!ok || !picture_) return nullptr;
    for (auto [name, v] : {std::pair{"_Surface", 1.f}, {"_Blend", 0.f}, {"_ZWrite", 0.f}, {"_AlphaClip", 0.f}, {"_Cull", 0.f}, {"_Metallic", 0.f}, {"_Smoothness", 0.f}, {"_SrcBlend", 1.f}, {"_DstBlend", 1.f}}) number(made, name, v);
    for (const char* w : {"_SURFACE_TYPE_TRANSPARENT", "_ALPHAPREMULTIPLY_ON"}) il::call(made, "EnableKeyword", {il::str(w)}, "String");
    il::call(made, "SetTexture", {il::str("_BaseMap"), picture_}, "String,Texture");
    static const float black[3] = {};
    if (!lit) colour(made, "_BaseColor", hot[heat], 1);
    else {
        colour(made, "_BaseColor", black, 0), colour(made, "_EmissionColor", hot[heat], 1);
        il::call(made, "EnableKeyword", {il::str("_EMISSION")}, "String");
        il::call(made, "SetTexture", {il::str("_EmissionMap"), picture_}, "String,Texture");
    }
    il::call(made, "set_renderQueue", {&queue});
    il::call(made, "SetShaderPassEnabled", {il::str("ShadowCaster"), &off});
    il::call(made, "set_hideFlags", {&keep});
    return made;
}

static bool build() {
    if (il::alive(object.object)) return true;
    if (failed) return false;
    failed = true;
    for (int i = 0; i < heats; i++) {
        destroy(looks[i]), looks[i].set(look(i));
        if (!il::alive(looks[i].object)) return logf("sparks: could not be made"), false;
    }
    Object *m = il::create(unity("Mesh")), *made = il::create(unity("GameObject")), *list = il::newArray(unity("Material"), heats);
    bool a = false, b = false;
    int none = 0;
    if (m) il::call(m, ".ctor", {}, nullptr, &a);
    if (made) il::call(made, ".ctor", {il::str("leet sparks")}, "String", &b);
    if (!a || !b || !list) return false;
    mesh.set(m), object.set(made);
    il::call(m, "MarkDynamic");
    Object *filter = il::call(made, "AddComponent", {il::typeOf(unity("MeshFilter"))}, "Type"), *renderer = il::call(made, "AddComponent", {il::typeOf(unity("MeshRenderer"))}, "Type");
    if (!il::alive(filter) || !il::alive(renderer)) return destroy(object), false;
    for (int i = 0; i < heats; i++) il::put(list, i, looks[i].object);
    il::call(filter, "set_sharedMesh", {m}), il::call(renderer, "set_sharedMaterials", {list}), il::call(renderer, "set_shadowCastingMode", {&none});
    failed = false, shown = true;
    logf("sparks: ok");
    return true;
}

static Object* arrayOf(Class* type, const void* data, size_t count, size_t each) {
    Object* made = il::newArray(type, count);
    if (made && count) memcpy((char*)made + 0x20, data, count * each);
    return made;
}

static void draw(V eye, use::Q turn) {
    shower.draw(eye, use::turn(turn, {1, 0, 0}), use::turn(turn, {0, 1, 0}), sheet);
    bool any = !sheet.points.empty();
    if (any != shown) il::call(object.object, "SetActive", {&any}), shown = any;
    if (!any) return;
    Object* m = mesh.object;
    Object *points = arrayOf(unity("Vector3"), sheet.points.data(), sheet.points.size(), 12), *uv = arrayOf(unity("Vector2"), sheet.uv.data(), sheet.uv.size() / 2, 8);
    if (!points || !uv) return;
    bool keep = false;
    int parts = heats;
    il::call(m, "Clear");
    il::call(m, "set_vertices", {points}), il::call(m, "set_uv", {uv}), il::call(m, "set_subMeshCount", {&parts});
    for (int i = 0; i < heats; i++)
        if (Object* index = arrayOf(il::cls("System", "Int32"), sheet.index[i].data(), sheet.index[i].size(), 4)) il::call(m, "SetTriangles", {index, &i, &keep}, "Int32[],Int32,Boolean");
    il::call(m, "RecalculateBounds");
}

static void glow() {
    static auto kind = (void (*)(Object*, int))il::engine("UnityEngine.Light::set_type");
    if (!il::alive(lamp.object)) {
        if (shower.flicker <= 0.05f) return;
        Object* made = il::create(unity("GameObject"));
        bool ok = false;
        int plain = 0;
        if (made) il::call(made, ".ctor", {il::str("leet sparks light")}, "String", &ok);
        Object* light = ok ? il::call(made, "AddComponent", {il::typeOf(unity("Light"))}, "Type") : nullptr;
        if (!il::alive(light)) return;
        float range = 3.5f, warm[4] = {1, 0.66f, 0.3f, 1};
        if (kind) kind(light, 2);
        il::call(light, "set_range", {&range}), il::call(light, "set_color", {warm}), il::call(light, "set_shadows", {&plain});
        lamp.set(light);
    }
    float power = 2.2f * std::min(shower.flicker, 1.2f);
    camera::put(camera::transformOf(lamp.object), "set_position", shower.source + V{0, 0.03f, 0});
    il::call(lamp.object, "set_intensity", {&power});
}

static void leave() {
    shower.list.clear(), shower.flicker = 0;
    destroy(object), destroy(mesh);
    if (il::alive(lamp.object)) il::callStatic(unity("Object"), "Destroy", {il::call(lamp.object, "get_gameObject")}, "Object");
    lamp.set(nullptr), failed = shown = false;
}

static void tick(const Frame& f) {
    if (f.paused || !il::alive(f.camera)) return;
    lookDown -= f.dt;
    if (shower.list.empty() && shower.flicker <= 0 && !shown) return;
    if (!build()) return shower.list.clear();
    glow();
    shower.step(f.dt, floorAt);
    Object* eye = camera::transformOf(f.camera);
    draw(camera::vec(eye, "get_position"), camera::quat(eye, "get_rotation"));
}
}

extern const Module sparksModule;
const Module sparksModule{.name = "Sparks", .tick = sparks::tick, .leave = sparks::leave};
