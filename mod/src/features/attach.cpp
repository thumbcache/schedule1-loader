#include "attach_bench.hpp"
#include "attach_boxes.hpp"
#include "attach_items.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "models.hpp"
#include "module.hpp"
#include "places.hpp"
#include "weapons.hpp"
#include <cmath>

namespace attach {
static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }

static float loudness = 1;
static Vec3 ears;
static bool pointing;
static void* heldNative;
static il::Held spot;

using NoiseFn = void (*)(Vec3*, int, float, Object*, Method*);
static NoiseFn originalNoise;

static void onNoise(Vec3* from, int type, float range, Object* source, Method* method) {
    if (places::hush(type, source)) return;
    Vec3 d = *from - ears;
    bool mine = type == 1 && loudness != 1 && d.x * d.x + d.y * d.y + d.z * d.z < 9;
    if (mine) {
        static bool told;
        if (!told) told = true, logf("attach: shot heard at %.0f m instead of %.0f", range * loudness, range);
    }
    originalNoise(from, type, mine ? range * loudness : range, source, method);
}

static void hookNoise() {
    static bool tried;
    if (tried) return;
    tried = true;
    bool ok = il::detour(il::code(il::method(il::cls("ScheduleOne.Noise", "NoiseUtility"), "EmitNoise", 4)), (void*)onNoise, (void**)&originalNoise);
    logf("attach: noise hook %s", ok ? "ok" : "failed, a suppressor only sounds quieter");
}

static Object* spotTransform() {
    if (il::alive(spot.object)) return transformOf(spot.object);
    static bool failed;
    if (failed) return nullptr;
    failed = true;
    Object* made = il::create(unity("GameObject"));
    bool ok = false;
    il::call(made, ".ctor", {il::str("leet laser")}, "String", &ok);
    Object *mesh = models::mesh("attach/glow_spot.mesh"), *look = glow(9);
    Object* shape = ok && mesh && look ? models::attach(transformOf(made), "leet laser spot", mesh, {look}, 0) : nullptr;
    if (!shape) return logf("attach: laser spot failed"), nullptr;
    int none = 0;
    bool off = false;
    if (Object* r = il::call(shape, "GetComponent", {il::typeOf(unity("MeshRenderer"))}, "Type")) il::call(r, "set_shadowCastingMode", {&none}), il::call(r, "set_receiveShadows", {&off});
    il::callStatic(unity("Object"), "DontDestroyOnLoad", {made});
    spot.set(made);
    failed = false;
    logf("attach: laser spot ok");
    return transformOf(made);
}

static void showSpot(bool on) {
    static bool shown = true;
    if (shown == on || !il::alive(spot.object)) return;
    shown = on;
    il::call(spot.object, "SetActive", {&shown});
}

static void point(Object* camera) {
    struct { Vec3 point, normal; uint32_t face; float distance; Vec2 uv; int32_t collider; int32_t spare[4]; } hit{};
    Object *eye = transformOf(camera), *t = spotTransform();
    if (!eye || !t) return;
    Vec3 from = il::value(il::call(eye, "get_position"), Vec3{}), along = il::value(il::call(eye, "get_forward"), Vec3{0, 0, 1});
    float reach = 60;
    int mask = 0;
    if (Object* fights = il::singleton(il::cls("ScheduleOne.Combat", "CombatManager"))) mask = il::get<int>(fights, "RangedWeaponLayerMask", 0);
    bool found = mask && il::value(il::callStatic(unity("Physics"), "Raycast", {&from, &along, &hit, &reach, &mask}, "Vector3,Vector3,RaycastHit,Single,Int32"), false);
    showSpot(found);
    if (!found) return;
    Vec3 at = hit.point + hit.normal * 0.004f, back = hit.normal * -1;
    float wide = 0.0035f + hit.distance * 0.0009f;
    Vec3 size{wide, wide, wide};
    Object* turn = il::callStatic(unity("Quaternion"), "LookRotation", {&back}, "Vector3");
    il::call(t, "set_position", {&at});
    if (turn) il::call(t, "set_rotation", {il::unbox(turn)});
    il::call(t, "set_localScale", {&size});
}

static void take(Object* gun) {
    heldNative = il::nativePtr(gun);
    Effect e = gun ? effectOf(weapons::idOf(il::get<Object*>(gun, "itemInstance", nullptr))) : Effect{};
    loudness = e.noise;
    pointing = e.laser;
    if (!pointing) showSpot(false);
}

static void menu() {
    static DWORD last;
    if (GetTickCount() - last < 250) return;
    last = GetTickCount();
    hookItems();
    registerParts();
}

static void tick(const ::Frame& f) {
    static float wait;
    hookNoise();
    if ((wait += f.dt) > 0.5f) wait = 0, registerParts();
    Object* gun = il::alive(f.gun) ? f.gun : nullptr;
    if (il::nativePtr(gun) != heldNative) take(gun);
    if (loudness != 1)
        if (Object* me = transformOf(f.camera)) ears = il::value(il::call(me, "get_position"), ears);
    if (pointing && !f.paused) point(f.camera);
    boxed::tick(f);
    bench::tick(f);
}

static void leave() {
    take(nullptr);
    boxed::leave();
    bench::leave();
}

static void draw() {
    boxed::draw();
    bench::draw();
}
}

extern const Module attachModule;
const Module attachModule{.name = "attach", .load = attach::bench::load, .save = attach::bench::save, .menu = attach::menu, .tick = attach::tick, .leave = attach::leave, .draw = attach::draw, .settings = attach::bench::settings, .covers = attach::bench::isOpen, .close = attach::bench::close, .key = attach::bench::key, .demo = attach::bench::demo};
