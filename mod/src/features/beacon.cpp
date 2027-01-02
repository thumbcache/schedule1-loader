#include "beacon.hpp"
#include "models.hpp"
#include "places_build.hpp"
#include "raid_road.hpp"
#include <memory>
#include <utility>

namespace beacon {
struct Bar { il::Held van, made, renderer, lamps[2], voice; Kind kind = Kind::Medic; int lit = -1; bool loud = false; float idle = 0; };
static auto& bars = *new std::vector<std::unique_ptr<Bar>>;
static float clockNow, tidyWait;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static void drop(il::Held& h) {
    if (il::alive(h.object)) il::callStatic(unity("Object"), "Destroy", {h.object}, "Object");
    h.set(nullptr);
}
static std::vector<Object*> looks(std::initializer_list<const char*> names) {
    std::vector<Object*> all;
    for (const char* n : names)
        if (Object* m = places::paint(n)) all.push_back(m);
    return all.size() == names.size() ? all : std::vector<Object*>{};
}

static float roofOf(Object* van, float ahead) {
    Object *box = il::get<Object*>(van, "boundingBox", nullptr), *t = places::transformOf(van);
    if (!il::alive(box)) return 2;
    Vec3 middle = il::value(il::call(box, "get_center"), Vec3{0, 1, 0}), size = il::value(il::call(box, "get_size"), Vec3{2, 2, 4});
    Vec3 top = il::value(il::call(places::transformOf(box), "TransformPoint", {&middle}, "Vector3"), road::spotOf(van));
    Vec3 up = il::value(il::call(t, "get_up"), Vec3{0, 1, 0}), on = road::spotOf(van) + il::value(il::call(t, "get_forward"), Vec3{0, 0, 1}) * ahead;
    Vec3 high = on + up * (top.y - road::spotOf(van).y + size.y * 0.5f + 0.5f), way = up * -1.f;
    struct { Vec3 at, normal; unsigned face; float away; float uv[2]; int collider; } hit{};
    static_assert(sizeof hit == 44);
    float reach = size.y + 0.5f;
    int mask = -1, ignore = 1;
    float plain = top.y + size.y * 0.5f;
    bool found = il::value(il::callStatic(unity("Physics"), "Raycast", {&high, &way, &hit, &reach, &mask, &ignore}, "Vector3,Vector3,RaycastHit,Single,Int32,QueryTriggerInteraction"), false);
    Vec3 world = found && hit.away > 0.02f && hit.away < 1.3f ? hit.at : Vec3{on.x, plain, on.z};
    return il::value(il::call(t, "InverseTransformPoint", {&world}, "Vector3"), Vec3{0, 2, 0}).y;
}

static Object* lampOn(Object* bar, int side, Kind kind) {
    Object* o = il::create(unity("GameObject"));
    bool ok = false, keep = false;
    il::call(o, ".ctor", {il::str("lamp")}, "String", &ok);
    if (!ok) return nullptr;
    Object* t = places::transformOf(o);
    il::call(t, "SetParent", {places::transformOf(bar), &keep}, "Transform,Boolean");
    Vec3 at{side ? 0.38f : -0.38f, 0.32f, 0};
    il::call(t, "set_localPosition", {&at});
    Object* light = il::call(o, "AddComponent", {il::typeOf(unity("Light"))}, "Type");
    if (!il::alive(light)) return nullptr;
    bool amber = kind == Kind::Cash;
    float color[4] = {amber ? 1 : side ? 0.12f : 1, amber ? 0.55f : side ? 0.25f : 0.08f, amber ? 0.08f : side ? 1 : 0.06f, 1}, range = 17, dark = 0;
    il::call(light, "set_color", {color}), il::call(light, "set_range", {&range}), il::call(light, "set_intensity", {&dark});
    return light;
}

static Object* sirenClip() {
    static auto& kept = *new il::Held;
    if (il::alive(kept.object)) return kept.object;
    for (Object* lamp : il::array(il::callStatic(unity("Resources"), "FindObjectsOfTypeAll", {il::typeOf(il::cls("ScheduleOne.Lighting", "PoliceLight"))}, "Type"))) {
        Object* siren = il::alive(lamp) ? il::get<Object*>(lamp, "Siren", nullptr) : nullptr;
        Object* source = il::alive(siren) ? il::get<Object*>(siren, "_audioSource", nullptr) : nullptr;
        Object* clip = il::alive(source) ? il::call(source, "get_clip") : nullptr;
        if (il::alive(clip)) return kept.set(clip), clip;
    }
    return nullptr;
}

static void wail(Bar& b) {
    Object *manager = il::singleton(il::cls("ScheduleOne.Audio", "AudioManager")), *clip = sirenClip();
    int kind = 2;
    float loud = 0.55f, pitch = 1.12f;
    bool on = true;
    static bool told;
    if (!std::exchange(told, true)) logf("beacon: siren %s", clip ? "ok" : "not found");
    Object* fresh = manager && clip ? il::call(manager, "CreateAudioSourceController", {&kind, clip, &loud, &on}) : nullptr;
    if (!il::alive(fresh)) return;
    if (Object* source = il::get<Object*>(fresh, "_audioSource", nullptr); il::alive(source)) il::call(source, "set_pitch", {&pitch});
    il::call(fresh, "SetLoop", {&on});
    b.voice.set(fresh);
}

static void takeOff(Bar& b) {
    if (il::alive(b.voice.object)) il::call(b.voice.object, "Stop"), il::callStatic(unity("Object"), "Destroy", {il::call(b.voice.object, "get_gameObject")}, "Object");
    drop(b.made);
    for (il::Held* h : {&b.van, &b.renderer, &b.lamps[0], &b.lamps[1], &b.voice}) h->set(nullptr);
}

void wear(Object* van, Kind kind) {
    for (auto& b : bars)
        if (b->van.object == van) return;
    bool amber = kind == Kind::Cash;
    auto paints = looks({amber ? "paint-a85c08" : "paint-a01010", amber ? "paint-a85c08" : "paint-1028a0", "paint-d8dde0", "bag_black", "farm_steel"});
    Object* mesh = models::mesh("jobs/ambulance_bar.mesh");
    Object* made = mesh && !paints.empty() ? models::attach(places::transformOf(van), "leet light bar", mesh, paints, 0) : nullptr;
    if (!made) return;
    float ahead = 0.55f;
    Vec3 at{0, roofOf(van, ahead) + 0.03f, ahead};
    il::call(places::transformOf(made), "set_localPosition", {&at});
    auto& b = bars.emplace_back(std::make_unique<Bar>());
    b->kind = kind, b->van.set(van), b->made.set(made), b->renderer.set(il::call(made, "GetComponent", {il::typeOf(unity("MeshRenderer"))}, "Type"));
    for (int i = 0; i < 2; i++) b->lamps[i].set(lampOn(made, i, kind));
    if (kind == Kind::Medic) wail(*b);
    logf("beacon: light bar on the roof at %.2f m", at.y);
}

static void blink(Bar& b) {
    bool amber = b.kind == Kind::Cash;
    int beat = int(clockNow * (amber ? 4 : 7)) % 8, lit = beat == 0 || beat == 2 ? 0 : beat == 4 || beat == 6 ? 1 : 2;
    if (b.idle > 20) lit = 2;
    if (std::exchange(b.lit, lit) == lit) return;
    auto paints = looks({lit == 0 ? (amber ? "neon-ff9a10" : "neon-ff1a10") : amber ? "paint-a85c08" : "paint-a01010", lit == 1 ? (amber ? "neon-ff9a10" : "neon-2050ff") : amber ? "paint-a85c08" : "paint-1028a0", "paint-d8dde0", "bag_black", "farm_steel"});
    if (Object* list = paints.empty() ? nullptr : il::newArray(unity("Material"), paints.size()); list && il::alive(b.renderer.object)) {
        for (size_t i = 0; i < paints.size(); i++) il::put(list, i, paints[i]);
        il::call(b.renderer.object, "set_sharedMaterials", {list});
    }
    for (int i = 0; i < 2; i++) {
        float power = i == lit ? 3.2f : 0;
        if (il::alive(b.lamps[i].object)) il::call(b.lamps[i].object, "set_intensity", {&power});
    }
}

static void ring(Bar& b, float dt) {
    bool driven = false;
    for (Object* n : il::array(il::call(b.van.object, "get_OccupantNPCs"))) driven |= il::alive(n);
    b.idle = driven ? 0 : b.idle + dt;
    bool loud = driven && road::speedOf(b.van.object) > 8;
    if (!il::alive(b.voice.object)) return;
    Vec3 at = road::spotOf(b.van.object);
    il::call(places::transformOf(b.voice.object), "set_position", {&at});
    if (std::exchange(b.loud, loud) != loud) il::call(b.voice.object, loud ? "Play" : "Stop");
}

void tick(float dt) {
    clockNow += dt;
    for (auto& b : bars)
        if (il::alive(b->van.object) && il::alive(b->made.object)) blink(*b), ring(*b, dt);
    if ((tidyWait += dt) < 0.5f) return;
    tidyWait = 0;
    std::erase_if(bars, [](auto& b) {
        if (il::alive(b->van.object) && il::alive(b->made.object)) return false;
        takeOff(*b);
        return true;
    });
}

void leave() {
    for (auto& b : bars) takeOff(*b);
    bars.clear();
}
}
