#include "gangs.hpp"
#include "gangs_turf.hpp"
#include <cstring>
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

static il::Held area, areaPart, sheetPicture;
static Turf turf;
static std::string drawn;
static constexpr int fine = 384;

static Flat mapped(Object* tool, float x, float z, bool& ok) {
    Vec3 at{x, 0, z};
    Object* got = il::call(tool, "GetMapPosition", {&at});
    ok &= got != nullptr;
    return il::value(got, Flat{});
}

static bool buildArea() {
    static DWORD last;
    if (il::alive(area.object)) return true;
    if (GetTickCount() - last < 3000) return false;
    last = GetTickCount();
    Object *tool = il::singleton(il::cls("ScheduleOne.Map", "MapPositionUtility")), *app = il::singleton(il::cls("ScheduleOne.UI.Phone.Map", "MapApp"));
    Object* place = il::alive(app) ? il::call(app, "get_PoIContainer") : nullptr;
    if (!il::alive(tool) || !il::alive(place)) return false;
    bool ok = true, world = false, off = false;
    Sheet s;
    s.at = mapped(tool, 0, 0, ok);
    Flat x = mapped(tool, 100, 0, ok), z = mapped(tool, 0, 100, ok);
    s.right = {(x.x - s.at.x) / 100, (x.y - s.at.y) / 100}, s.forward = {(z.x - s.at.x) / 100, (z.y - s.at.y) / 100};
    if (!ok || !sound(s)) return false;
    Flat low{0.5f, 0.5f}, high = low, half = low;
    if (int first = 0; il::value(il::call(place, "get_childCount"), 0) > 0)
        if (Object* icon = il::call(place, "GetChild", {&first}); il::alive(icon)) low = il::value(il::call(icon, "get_anchorMin"), low), high = il::value(il::call(icon, "get_anchorMax"), high);
    if (!turf.size) turf = survey(s, fine);
    Object* made = il::create(unity("GameObject"));
    if (made) il::call(made, ".ctor", {il::str("leet turf")}, "String", &ok);
    Object* part = ok && made ? il::call(made, "AddComponent", {il::typeOf(il::cls("UnityEngine.UI", "RawImage"))}, "Type") : nullptr;
    Object* t = il::alive(part) ? transformOf(made) : nullptr;
    if (!il::alive(t)) return false;
    area.set(made), areaPart.set(part);
    Flat size{turf.high.x - turf.low.x, turf.high.y - turf.low.y}, mid{(turf.high.x + turf.low.x) / 2, (turf.high.y + turf.low.y) / 2};
    il::call(t, "SetParent", {place, &world}, "Transform,Boolean");
    il::call(t, "set_anchorMin", {&low}), il::call(t, "set_anchorMax", {&high}), il::call(t, "set_pivot", {&half});
    il::call(t, "set_anchoredPosition", {&mid}), il::call(t, "set_sizeDelta", {&size});
    il::call(t, "SetAsFirstSibling");
    il::call(part, "set_raycastTarget", {&off});
    show(made, false);
    drawn.clear();
    logf("gangs: map areas ready, %.0f x %.0f", size.x, size.y);
    return true;
}

static bool fillArea(const std::vector<Shade>& how) {
    int size = fine, rgba = 4, keep = 32;
    bool mips = false, linear = false, sealed = false, ok = true;
    if (!il::alive(sheetPicture.object)) {
        Object* made = il::create(unity("Texture2D"));
        if (made) il::call(made, ".ctor", {&size, &size, &rgba, &mips, &linear}, "Int32,Int32,TextureFormat,Boolean,Boolean", &ok);
        if (!made || !ok) return false;
        il::call(made, "set_hideFlags", {&keep});
        sheetPicture.set(made);
    }
    auto bytes = paintTurf(turf, how);
    Object* raw = il::newArray(il::cls("System", "Byte"), bytes.size());
    if (!raw) return false;
    memcpy((char*)raw + 0x20, bytes.data(), bytes.size());
    il::call(sheetPicture.object, "LoadRawTextureData", {raw}, "Byte[]", &ok);
    if (ok) il::call(sheetPicture.object, "Apply", {&mips, &sealed}, "Boolean,Boolean", &ok);
    if (ok) il::call(areaPart.object, "set_texture", {sheetPicture.object});
    return ok;
}

static void showAreas(const Board& b, const World& w, bool wanted) {
    if (!wanted || !b.begun) {
        if (il::alive(area.object) && !drawn.empty()) show(area.object, false), drawn.clear();
        return;
    }
    if (!buildArea()) return;
    auto how = shades(b, w.open);
    std::string now;
    for (auto& s : how) now += char('a' + s.owner + 1), now += char('a' + s.rival + 1);
    if (now == drawn) return;
    drawn = now;
    bool ok = fillArea(how);
    show(area.object, ok);
    static bool told;
    if (!told || !ok) told = true, logf("gangs: map areas painted %s", ok ? "ok" : "failed");
}

void showMap(const Board& b, const World& w, bool wanted) {
    showAreas(b, w, wanted);
    if (!wanted && !holder.object) return;
    if (!build()) return;
    for (int s = 0; s < (int)streets.size(); s++) {
        int owner = wanted && b.begun && w.open[streets[s].region] ? ownerOf(b, s) : -1;
        refresh(labels[s], owner, std::string(streets[s].name) + ": " + (owner == 0 ? "yours" : owner > 0 ? crewList[owner - 1].shortName : ""));
    }
}

void clearMap() {
    for (il::Held* h : {&area, &sheetPicture}) {
        if (il::alive(h->object)) il::callStatic(unity("Object"), "Destroy", {h->object}, "Object");
        h->set(nullptr);
    }
    areaPart.set(nullptr), drawn.clear();
    for (auto& l : labels) l.object.set(nullptr), l.part.set(nullptr);
    labels.clear();
    if (il::alive(holder.object)) il::callStatic(unity("Object"), "Destroy", {holder.object}, "Object");
    holder.set(nullptr), failed = false;
}
}
