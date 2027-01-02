#include "exhaust.hpp"
#include "camera.hpp"
#include "camera_cast.hpp"
#include "cars.hpp"
#include "exhaust_core.hpp"
#include "garage.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include "moves.hpp"
#include <cstring>
#include <map>

namespace exhaust {
using use::Q;
struct Pipes { std::vector<V> at; V way{0, 0, -1}; il::Held vehicle; float owed[2] = {}, much = 0, hard = 0, age = 0, haze = 0, owedHaze[2] = {}, tyre[4] = {}, owedTyre[4] = {}; V road[4]; V last; bool moved = false; };
static auto& pipes = *new std::map<Object*, Pipes>;
static auto& plume = *new Plume;
static auto& sheet = *new Sheet;
static il::Held object, mesh, images[3], looks[bands], lamp;
static bool failed, shown;
static float glow;
static V glowAt;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static void destroy(il::Held& h) {
    if (il::alive(h.object)) il::callStatic(unity("Object"), "Destroy", {h.object}, "Object");
    h.set(nullptr);
}

void soot(Object* vehicle, float much) {
    Pipes& p = pipes[vehicle];
    p.much = much, p.age = 0;
}
void haze(Object* vehicle, float much) {
    Pipes& p = pipes[vehicle];
    p.haze = much, p.age = 0;
}
void rubber(Object* vehicle, int wheel, float x, float y, float z, float much) {
    if (wheel < 0 || wheel > 3) return;
    Pipes& p = pipes[vehicle];
    p.road[wheel] = {x, y, z}, p.tyre[wheel] = much, p.age = 0;
}
void flame(Object* vehicle, float hard) {
    Pipes& p = pipes[vehicle];
    p.hard = std::max(p.hard, hard), p.age = 0;
}

void dust(float x, float y, float z, float wx, float wy, float wz, float much) { plume.dust({x, y, z}, use::unit(V{wx, wy, wz}), use::clamp01(much)); }

static float breathing, smouldering, owedBreath, owedWisp;
static Breath breathKind;
static V tip, walked;
void breathe(float much, int kind) { breathing = std::max(breathing, much), breathKind = (Breath)std::clamp(kind, 0, (int)Pipe); }
void smoulder(float x, float y, float z, float much) { tip = {x, y, z}, smouldering = much; }

static void mouth(const Frame& f) {
    V feet = moves::feetNow(), body = f.dt > 0.001f ? (feet - walked) * (1 / f.dt) : V{};
    walked = feet;
    if (use::length(body) > 12) body = {};
    if (breathing <= 0.02f && smouldering <= 0.02f) return;
    Object* eye = camera::transformOf(f.camera);
    V at = camera::vec(eye, "get_position"), head = feet + V{0, 1.6f, 0};
    Q turn = camera::quat(eye, "get_rotation");
    bool outside = use::length({at.x - head.x, 0, at.z - head.z}) > 0.7f;
    if (outside) turn = camera::quat(camera::transformOf(f.player), "get_rotation"), at = head;
    V ahead = use::turn(turn, use::unit(V{0, -0.06f, 1}));
    if (breathing > 0.02f) plume.breath(at + use::turn(turn, {0, -0.085f, 0.1f}), ahead, body, breathing, breathKind, f.dt, owedBreath);
    if (smouldering > 0.02f) plume.wisp(at + use::turn(turn, tip), body, smouldering, f.dt, owedWisp);
    breathing = smouldering = 0;
}

static void find(Pipes& p, Object* vehicle) {
    p.vehicle.set(vehicle);
    Object* root = cars::transformOf(vehicle);
    Vec3 size = il::value(il::call(vehicle, "get_BoundingBoxDimensions"), Vec3{1.8f, 1.4f, 4});
    bool hidden = true, own = cars::find(cars::styleOf(vehicle)) != nullptr;
    Object* effects = il::call(vehicle, "GetComponentInChildren", {il::typeOf(il::cls("ScheduleOne.Vehicles", "VehicleFX")), &hidden}, "Type,Boolean");
    V at = camera::vec(root, "get_position");
    Q turn = use::inverse(camera::quat(root, "get_rotation"));
    if (!own && il::alive(effects))
        for (Object* one : il::array(il::get<Object*>(effects, "exhaustFX", nullptr)))
            if (il::alive(one) && p.at.size() < 2) p.at.push_back(use::turn(turn, camera::vec(cars::transformOf(one), "get_position") - at));
    std::erase_if(p.at, [&](V v) { return std::fabs(v.x) > size.x || std::fabs(v.z) > size.z; });
    if (p.at.empty()) p.at = {{-size.x * 0.28f, 0.34f, -size.z * 0.5f}, {size.x * 0.28f, 0.34f, -size.z * 0.5f}};
    logf("exhaust: %s has %d pipes, first %.2f %.2f %.2f", cars::styleOf(vehicle).c_str(), (int)p.at.size(), p.at[0].x, p.at[0].y, p.at[0].z);
}

static Object* image(bool fire, bool pale) {
    il::Held& held = images[pale ? 2 : fire];
    if (il::alive(held.object)) return held.object;
    int size = 256, rgba = 4, keep = 32;
    bool mips = false, linear = false, sealed = true, ok = false;
    Object *made = il::create(unity("Texture2D")), *raw = il::newArray(il::cls("System", "Byte"), (size_t)size * size * 4);
    if (made) il::call(made, ".ctor", {&size, &size, &rgba, &mips, &linear}, "Int32,Int32,TextureFormat,Boolean,Boolean", &ok);
    if (!ok || !raw) return nullptr;
    auto bytes = picture(size);
    if (fire)
        for (size_t i = 0; i < bytes.size(); i += 4) bytes[i] = bytes[i + 1] = bytes[i + 2] = bytes[i + 3];
    if (pale)
        for (size_t i = 0; i < bytes.size(); i++) if (i % 4 < 3) bytes[i] = (unsigned char)(168 + bytes[i] / 3);
    memcpy((char*)raw + 0x20, bytes.data(), bytes.size());
    il::call(made, "LoadRawTextureData", {raw}, "Byte[]", &ok);
    if (ok) il::call(made, "Apply", {&mips, &sealed}, "Boolean,Boolean", &ok);
    if (!ok) return nullptr;
    il::call(made, "set_hideFlags", {&keep});
    held.set(made);
    return made;
}

static void number(Object* m, const char* name, float v) { il::call(m, "SetFloat", {il::str(name), &v}, "String,Single"); }
static void word(Object* m, const char* name) { il::call(m, "EnableKeyword", {il::str(name)}, "String"); }
static void colour(Object* m, const char* name, float r, float g, float b, float a) {
    float c[4] = {r, g, b, a};
    il::call(m, "SetColor", {il::str(name), c}, "String,Color");
}

static Object* look(int band) {
    bool pale = band >= paleFirst, fire = band >= smokeBands && !pale, lit = !fire;
    Object* shader = fire ? il::callStatic(unity("Shader"), "Find", {il::str("Universal Render Pipeline/Particles/Unlit")}) : nullptr;
    if (!il::alive(shader)) shader = il::callStatic(unity("Shader"), "Find", {il::str("Universal Render Pipeline/Lit")}), lit = true;
    Object *made = il::alive(shader) ? il::create(unity("Material")) : nullptr, *picture_ = image(fire, pale);
    bool ok = false, off = false;
    int keep = 32, queue = fire ? 3005 : 3002;
    if (made) il::call(made, ".ctor", {shader}, "Shader", &ok);
    if (!ok || !picture_) return nullptr;
    if (fire && band == smokeBands) logf("exhaust: flames use the %s shader", lit ? "lit" : "particle");
    for (auto [name, v] : {std::pair{"_Surface", 1.f}, {"_Blend", 0.f}, {"_ZWrite", 0.f}, {"_AlphaClip", 0.f}, {"_Cull", 0.f}, {"_Metallic", 0.f}, {"_Smoothness", 0.f}, {"_SrcBlend", 1.f}, {"_DstBlend", fire ? 1.f : 10.f}}) number(made, name, v);
    for (const char* w : {"_SURFACE_TYPE_TRANSPARENT", "_ALPHAPREMULTIPLY_ON"}) word(made, w);
    il::call(made, "SetTexture", {il::str("_BaseMap"), picture_}, "String,Texture");
    if (pale) colour(made, "_BaseColor", 0.9f, 0.91f, 0.93f, levelOf(band - paleFirst, true));
    else if (!fire) colour(made, "_BaseColor", 0.045f, 0.042f, 0.04f, levelOf(band));
    else if (!lit) band == smokeBands ? colour(made, "_BaseColor", 1.25f, 0.72f, 0.3f, 1) : colour(made, "_BaseColor", 0.8f, 0.24f, 0.05f, 1);
    else {
        colour(made, "_BaseColor", 0, 0, 0, 0), word(made, "_EMISSION");
        il::call(made, "SetTexture", {il::str("_EmissionMap"), picture_}, "String,Texture");
        band == smokeBands ? colour(made, "_EmissionColor", 1.25f, 0.72f, 0.3f, 1) : colour(made, "_EmissionColor", 0.8f, 0.24f, 0.05f, 1);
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
    for (int i = 0; i < bands; i++) {
        destroy(looks[i]), looks[i].set(look(i));
        if (!il::alive(looks[i].object)) return logf("exhaust: smoke could not be made"), false;
    }
    Object *m = il::create(unity("Mesh")), *made = il::create(unity("GameObject")), *list = il::newArray(unity("Material"), bands);
    bool a = false, b = false;
    int none = 0;
    if (m) il::call(m, ".ctor", {}, nullptr, &a);
    if (made) il::call(made, ".ctor", {il::str("leet exhaust")}, "String", &b);
    if (!a || !b || !list) return false;
    mesh.set(m), object.set(made);
    il::call(m, "MarkDynamic");
    Object *filter = il::call(made, "AddComponent", {il::typeOf(unity("MeshFilter"))}, "Type"), *renderer = il::call(made, "AddComponent", {il::typeOf(unity("MeshRenderer"))}, "Type");
    if (!il::alive(filter) || !il::alive(renderer)) return destroy(object), false;
    for (int i = 0; i < bands; i++) il::put(list, i, looks[i].object);
    il::call(filter, "set_sharedMesh", {m}), il::call(renderer, "set_sharedMaterials", {list}), il::call(renderer, "set_shadowCastingMode", {&none});
    failed = false, shown = true;
    return true;
}

static Object* arrayOf(Class* type, const void* data, size_t count, size_t each) {
    Object* made = il::newArray(type, count);
    if (made && count) memcpy((char*)made + 0x20, data, count * each);
    return made;
}

static void draw(V eye, Q turn) {
    plume.draw(eye, use::turn(turn, {1, 0, 0}), use::turn(turn, {0, 1, 0}), sheet);
    bool any = !sheet.points.empty();
    if (any != shown) il::call(object.object, "SetActive", {&any}), shown = any;
    if (!any) return;
    std::vector<V> normals(sheet.points.size(), use::unit(V{0, 1, 0} - use::turn(turn, {0, 0, 1}) * 0.6f));
    Object* m = mesh.object;
    Object *points = arrayOf(unity("Vector3"), sheet.points.data(), sheet.points.size(), 12), *facing = arrayOf(unity("Vector3"), normals.data(), normals.size(), 12), *uv = arrayOf(unity("Vector2"), sheet.uv.data(), sheet.uv.size() / 2, 8);
    if (!points || !facing || !uv) return;
    bool keep = false;
    int parts = bands;
    il::call(m, "Clear");
    il::call(m, "set_vertices", {points}), il::call(m, "set_normals", {facing}), il::call(m, "set_uv", {uv}), il::call(m, "set_subMeshCount", {&parts});
    for (int i = 0; i < bands; i++)
        if (Object* index = arrayOf(il::cls("System", "Int32"), sheet.index[i].data(), sheet.index[i].size(), 4)) il::call(m, "SetTriangles", {index, &i, &keep}, "Int32[],Int32,Boolean");
    il::call(m, "RecalculateBounds");
}

static void flash(float dt) {
    static auto kind = (void (*)(Object*, int))il::engine("UnityEngine.Light::set_type");
    if (glow <= 0) return;
    if (!il::alive(lamp.object)) {
        Object* made = il::create(unity("GameObject"));
        bool ok = false;
        int plain = 0;
        if (made) il::call(made, ".ctor", {il::str("leet exhaust flash")}, "String", &ok);
        Object* light = ok ? il::call(made, "AddComponent", {il::typeOf(unity("Light"))}, "Type") : nullptr;
        if (!il::alive(light)) return void(glow = 0);
        float range = 7, warm[4] = {1, 0.52f, 0.18f, 1};
        if (kind) kind(light, 2);
        il::call(light, "set_range", {&range}), il::call(light, "set_color", {warm}), il::call(light, "set_shadows", {&plain});
        lamp.set(light);
    }
    glow = std::max(0.f, glow - dt * 14);
    float power = 5 * glow;
    camera::put(camera::transformOf(lamp.object), "set_position", glowAt);
    il::call(lamp.object, "set_intensity", {&power});
}

static void leave() {
    pipes.clear(), plume.puffs.clear();
    destroy(object), destroy(mesh);
    if (il::alive(lamp.object)) il::callStatic(unity("Object"), "Destroy", {il::call(lamp.object, "get_gameObject")}, "Object");
    lamp.set(nullptr), glow = 0, failed = shown = false;
}

static void tick(const Frame& f) {
    if (f.paused || !il::alive(f.camera)) return;
    std::erase_if(pipes, [&](auto& one) { return !il::alive(one.first) || (one.second.age += f.dt) > 5; });
    for (auto& [vehicle, p] : pipes) {
        if (p.at.empty()) find(p, vehicle);
        Object* root = cars::transformOf(vehicle);
        V at = camera::vec(root, "get_position"), car = p.moved && f.dt > 0.001f ? (at - p.last) * (1 / f.dt) : V{};
        if (use::length(car) > 120) car = {};
        Q turn = camera::quat(root, "get_rotation");
        V way = use::turn(turn, use::unit(V{0, 0.12f, -1}));
        for (size_t i = 0; i < p.at.size(); i++) {
            V pipe = at + use::turn(turn, p.at[i]);
            if (p.much > 0.02f) plume.soot(pipe, way, car, p.at.size() > 1 ? p.much * 0.6f : p.much, f.dt, p.owed[i]);
            if (p.haze > 0.02f) plume.haze(pipe, way, car, p.at.size() > 1 ? p.haze * 0.6f : p.haze, f.dt, p.owedHaze[i]);
            if (p.hard > 0) plume.flame(pipe, way, car, p.hard), glow = std::max(glow, p.hard), glowAt = pipe + way * 0.35f;
        }
        for (int i = 0; i < 4; i++)
            if (p.tyre[i] > 0.02f) plume.rubber(p.road[i], use::turn(turn, {0, 0, -1}), car, p.tyre[i], f.dt, p.owedTyre[i]), p.tyre[i] = 0;
        p.last = at, p.moved = true, p.much = p.hard = p.haze = 0;
    }
    mouth(f), flash(f.dt);
    if (plume.puffs.empty() && !shown) return;
    if (!build()) return plume.puffs.clear();
    plume.step(f.dt, {0.35f, 0, 0.2f});
    Object* eye = camera::transformOf(f.camera);
    draw(camera::vec(eye, "get_position"), camera::quat(eye, "get_rotation"));
}
}

extern const Module exhaustModule;
const Module exhaustModule{.name = "Exhaust", .tick = exhaust::tick, .leave = exhaust::leave};
