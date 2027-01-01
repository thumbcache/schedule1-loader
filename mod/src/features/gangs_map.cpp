#include "gangs.hpp"
#include "il2cpp.hpp"

namespace gangs {
struct Tint { float r, g, b, a; };
struct Label { il::Held object, part; std::string text; int owner = -2; };
static il::Held holder;
static std::vector<Label> labels;
static bool failed;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }
static void show(Object* o, bool on) {
    if (il::alive(o)) il::call(o, "SetActive", {&on});
}

static Object* pattern() {
    bool hidden = false;
    int unsorted = 0;
    Object* type = il::typeOf(il::cls("ScheduleOne.Map", "MapLabel"));
    for (Object* l : il::array(il::callStatic(unity("Object"), "FindObjectsByType", {type, &hidden, &unsorted}, "Type,FindObjectsInactive,FindObjectsSortMode")))
        if (il::alive(l)) return il::call(l, "get_gameObject");
    return nullptr;
}

static bool addLabel(Object* source, int street) {
    Object* copy = il::callStatic(unity("Object"), "Instantiate", {source, transformOf(holder.object)}, "Object,Transform");
    if (!il::alive(copy)) return false;
    show(copy, false);
    const Point& p = streets[street].spots[0];
    Vec3 at{p.x, p.y, p.z};
    il::call(transformOf(copy), "set_position", {&at});
    Object* part = il::call(copy, "GetComponent", {il::typeOf(il::cls("ScheduleOne.Map", "MapLabel"))}, "Type");
    if (!il::alive(part)) return false;
    labels[street].object.set(copy), labels[street].part.set(part);
    return true;
}

static bool build() {
    if (holder.object || failed) return !failed;
    Object* source = pattern();
    failed = true;
    if (!source) return logf("gangs: the map has no name to copy"), false;
    Object* made = il::create(unity("GameObject"));
    if (made) il::call(made, ".ctor", {il::str("leet streets")}, "String");
    if (!il::alive(made)) return false;
    holder.set(made);
    show(made, false);
    labels = std::vector<Label>(streets.size());
    int count = 0;
    for (int s = 0; s < (int)streets.size(); s++) count += addLabel(source, s);
    show(made, true);
    logf("gangs: %d street names for the map", count);
    return failed = count == 0, !failed;
}

static Tint tint(int owner) {
    unsigned c = owner == 0 ? 0x7BD66B : crewList[owner - 1].colour;
    return {(c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f, 1};
}

static void refresh(Label& l, int owner, const std::string& text) {
    if (!il::alive(l.part.object) || (l.owner == owner && l.text == text)) return;
    l.owner = owner, l.text = text;
    show(l.object.object, false);
    if (owner < 0) return;
    Tint c = tint(owner);
    il::call(l.part.object, "set_Text", {il::str(text)});
    il::call(l.part.object, "set_Color", {&c});
    show(l.object.object, true);
}

void showMap(const Board& b, const World& w, bool wanted) {
    if (!wanted && !holder.object) return;
    if (!build()) return;
    for (int s = 0; s < (int)streets.size(); s++) {
        int owner = wanted && b.begun && w.open[streets[s].region] ? ownerOf(b, s) : -1;
        refresh(labels[s], owner, std::string(streets[s].name) + ": " + (owner == 0 ? "yours" : owner > 0 ? crewList[owner - 1].shortName : ""));
    }
}

void clearMap() {
    for (auto& l : labels) l.object.set(nullptr), l.part.set(nullptr);
    labels.clear();
    if (il::alive(holder.object)) il::callStatic(unity("Object"), "Destroy", {holder.object}, "Object");
    holder.set(nullptr), failed = false;
}
}
