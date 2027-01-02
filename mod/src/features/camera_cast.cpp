#include "camera_cast.hpp"

namespace camera {
struct Raw {
    V point, normal;
    uint32_t face;
    float distance, spare[2];
    int32_t collider, rest[4];
};

static Class* physics() { return il::cls("UnityEngine", "Physics"); }

static int layers(std::initializer_list<const char*> names) {
    int mask = 0;
    for (const char* name : names) {
        int layer = il::value(il::callStatic(il::cls("UnityEngine", "LayerMask"), "NameToLayer", {il::str(name)}), -1);
        if (layer >= 0) mask |= 1 << layer;
    }
    return mask;
}

int maskOf(Solid kind) {
    static int masks[5];
    if (!masks[0]) {
        masks[SolidView] = layers({"Default", "Terrain", "Door", "Glass", "Tile", "Vehicle", "Pallet", "VehicleObstacle"});
        masks[SolidBody] = masks[SolidView] | layers({"PlayerBlocker"});
        masks[SolidAim] = masks[SolidView] | layers({"NPC", "StoredItem", "Trash"});
        masks[SolidMark] = layers({"Default", "Terrain", "Door", "Tile"});
        masks[SolidLedge] = layers({"Default", "Terrain", "Tile", "Pallet", "Vehicle"});
        logf("camera: layers %x, %x, %x, %x", masks[0], masks[1], masks[2], masks[3]);
    }
    return masks[kind];
}

static Hit read(bool any, const Raw& raw) { return any ? Hit{raw.point, raw.normal, raw.distance, true} : Hit{}; }

Hit ray(V from, V way, float length, Solid kind) {
    Raw raw{};
    int mask = maskOf(kind), triggers = 1;
    if (!mask || length <= 0) return {};
    return read(il::value(il::callStatic(physics(), "Raycast", {&from, &way, &raw, &length, &mask, &triggers}, "Vector3,Vector3,RaycastHit,Single,Int32,QueryTriggerInteraction"), false), raw);
}

Hit sphere(V from, V way, float radius, float length, Solid kind) {
    Raw raw{};
    int mask = maskOf(kind), triggers = 1;
    if (!mask || length <= 0) return {};
    return read(il::value(il::callStatic(physics(), "SphereCast", {&from, &radius, &way, &raw, &length, &mask, &triggers}, "Vector3,Single,Vector3,RaycastHit,Single,Int32,QueryTriggerInteraction"), false), raw);
}

bool roomFor(V low, V high, float radius) {
    int mask = maskOf(SolidBody), triggers = 1;
    return mask && !il::value(il::callStatic(physics(), "CheckCapsule", {&low, &high, &radius, &mask, &triggers}, "Vector3,Vector3,Single,Int32,QueryTriggerInteraction"), true);
}

Object* transformOf(Object* component) {
    Object* t = il::alive(component) ? il::call(component, "get_transform") : nullptr;
    return il::alive(t) ? t : nullptr;
}
V vec(Object* o, const char* getter) { return il::value(il::call(o, getter), V{}); }
Q quat(Object* o, const char* getter) { return il::value(il::call(o, getter), Q{}); }
void put(Object* o, const char* setter, V v) { il::call(o, setter, {&v}); }
void put(Object* o, const char* setter, Q q) { il::call(o, setter, {&q}); }
}
