#include "notes.hpp"
#include "camera_cast.hpp"
#include "props_world.hpp"
#include <algorithm>
#include <utility>

namespace notes {
using use::V;
static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Class* kind() { return il::cls("ScheduleOne.ObjectScripts.Cash", "CashStackVisuals"); }

static Object* source() {
    static il::Held found;
    static DWORD looked;
    if (il::alive(found.object)) return found.object;
    found.set(nullptr);
    if (looked && GetTickCount() - looked < 5000) return nullptr;
    looked = GetTickCount();
    bool also = true;
    for (Object* one : il::array(il::callStatic(unity("Resources"), "FindObjectsOfTypeAll", {il::typeOf(kind())}, "Type")))
        if (il::alive(one) && !il::alive(il::call(one, "GetComponentInParent", {il::typeOf(il::cls("FishNet.Object", "NetworkObject")), &also}, "Type,Boolean"))) { found.set(one); break; }
    return found.object;
}

Object* stack(Object* parent, V at, float turn, float amount) {
    Object* from = source();
    Object* body = from ? il::call(from, "get_gameObject") : nullptr;
    Object* copy = il::alive(body) ? il::callStatic(unity("Object"), "Instantiate", {body, parent}, "Object,Transform") : nullptr;
    if (!il::alive(copy)) return nullptr;
    bool on = true, off = false;
    props::set(copy, {at, use::around({0, 1, 0}, turn)});
    il::call(copy, "SetActive", {&on});
    Object* shown = il::call(copy, "GetComponent", {il::typeOf(kind())}, "Type");
    if (il::alive(shown)) il::call(shown, "ShowAmount", {&amount});
    for (Object* solid : il::under(copy, unity("Collider")))
        if (il::alive(solid)) il::call(solid, "set_enabled", {&off});
    return copy;
}

static V sizeOf(Object* thing) {
    struct Bounds { V middle, half; };
    V low{9, 9, 9}, high{-9, -9, -9};
    for (Object* r : il::under(thing, unity("MeshRenderer"))) {
        if (!il::alive(r) || !il::value(il::call(il::call(r, "get_gameObject"), "get_activeInHierarchy"), false)) continue;
        Bounds b = il::value(il::call(r, "get_bounds"), Bounds{});
        V a = b.middle - b.half, c = b.middle + b.half;
        low = {std::min(low.x, a.x), std::min(low.y, a.y), std::min(low.z, a.z)}, high = {std::max(high.x, c.x), std::max(high.y, c.y), std::max(high.z, c.z)};
    }
    return high - low;
}

Object* bundle(Object* parent, V size, float amount, int high) {
    Object* made = source() ? props::anchor("leet game cash", {}) : nullptr;
    if (!il::alive(made)) return nullptr;
    Object* t = camera::transformOf(made);
    Object* first = stack(t, {}, 0, amount);
    V is = first ? sizeOf(first) : V{};
    if (is.x < 0.02f || is.y < 0.002f || is.z < 0.02f || is.x > 1 || is.z > 1) return il::callStatic(unity("Object"), "Destroy", {made}, "Object"), nullptr;
    bool across = (is.x > is.z) != (size.x > size.z), stay = false;
    if (across) std::swap(is.x, is.z);
    V scale{across ? size.z / is.z : size.x / is.x, size.y / (is.y * (float)high), across ? size.x / is.x : size.z / is.z};
    for (int i = 0; i < high; i++) {
        Object* one = i ? stack(t, {}, 0, amount) : first;
        if (!il::alive(one)) break;
        camera::put(camera::transformOf(one), "set_localScale", scale);
        props::set(one, {{0.002f * (float)i, size.y / (float)high * (float)i, 0}, use::around({0, 1, 0}, (across ? 90.f : 0.f) + 4.f * (float)i)});
    }
    il::call(t, "SetParent", {parent, &stay}, "Transform,Boolean");
    return made;
}
}
