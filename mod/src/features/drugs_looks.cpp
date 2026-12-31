#include "drugs.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "models.hpp"
#include "weapons.hpp"

namespace drugs {
enum class Place { Single, Held, Shelf, Jar, Brick };
static const std::string mark = "leet look ";

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }
Object* objectOf(Object* o) { return il::alive(o) ? il::call(o, "get_gameObject") : nullptr; }
std::string nameOf(Object* o) { return il::alive(o) ? il::text(il::call(o, "get_name")) : ""; }
static bool begins(const std::string& text, const std::string& start) { return !text.rfind(start, 0); }

Object* litMaterial() {
    static il::Held kept;
    if (il::alive(kept.object)) return kept.object;
    Object* gun = weapons::findDefinition("m1911");
    Object* stored = objectOf(gun ? il::get<Object*>(gun, "StoredItem", nullptr) : nullptr);
    bool yes = true, no = false;
    if (!stored) return nullptr;
    for (Object* r : il::array(il::call(stored, "GetComponentsInternal", {il::typeOf(unity("MeshRenderer")), &yes, &yes, &yes, &no, nullptr}))) {
        Object* m = il::call(r, "get_sharedMaterial");
        if (!il::alive(m) || !il::value(il::call(m, "HasProperty", {il::str("_MetallicGlossMap")}, "String"), false)) continue;
        kept.set(m);
        return m;
    }
    return nullptr;
}

static std::vector<Object*> materialsOf(const Look& look) {
    Object* lit = litMaterial();
    if (!lit) return {};
    Object *first, *second, *third = nullptr;
    if (look.family == Family::Vial) {
        first = models::material(lit, "", 0.40f, 0.19f, 0.045f, 0, 0.93f);
        second = models::material(lit, "", 0.025f, 0.025f, 0.028f, 0, 0.35f);
        third = models::material(lit, "drugs/label.jpg", 1, 1, 1, 0, 0.3f);
        if (!third) return {};
    } else {
        first = models::material(lit, std::string("drugs/blotter_") + art(look.art).id + ".jpg", 1, 1, 1, 0, 0.08f);
        second = models::material(lit, "", 0.86f, 0.84f, 0.79f, 0, 0.05f);
    }
    if (!first || !second) return {};
    return third ? std::vector<Object*>{first, second, third} : std::vector<Object*>{first, second};
}

static const char* meshOf(const Look& look, Place place) {
    bool vial = look.family == Family::Vial;
    if (place == Place::Jar) return vial ? "drugs/vial_jar.mesh" : "drugs/tab_jar.mesh";
    if (place == Place::Brick) return vial ? "drugs/vial_brick.mesh" : "drugs/tab_brick.mesh";
    return vial ? "drugs/vial.mesh" : "drugs/tab.mesh";
}

static std::vector<Object*> renderersOf(Object* setter) {
    std::vector<Object*> out;
    for (Object* each : il::array(il::get<Object*>(setter, "_meshes", nullptr)))
        if (Object* r = each ? il::get<Object*>(each, "Mesh", nullptr) : nullptr; il::alive(r) && nameOf(r) != "Wrapping") out.push_back(r);
    return out;
}

static Place placeOf(Object* parent, Object* renderer) {
    std::string mesh = nameOf(renderer), holder = nameOf(parent);
    if (begins(mesh, "Mushrooms_")) return Place::Brick;
    if (begins(mesh, "Shrooms_")) return Place::Jar;
    if (begins(holder, "Shroom_Stored")) return Place::Shelf;
    return begins(holder, "Shroom_Equippable") ? Place::Held : Place::Single;
}

static void pose(Object* made, const Look& look, Place place) {
    Object* t = transformOf(made);
    bool vial = look.family == Family::Vial;
    Vec3 at{}, turn{};
    if (place == Place::Shelf) at = {0, vial ? 0.0475f : 0.0012f, 0}, turn = {vial ? 0.f : 90.f, 0, 0};
    if (place == Place::Held) turn = {vial ? 6.f : 18.f, 40, vial ? -8.f : 0.f};
    il::call(t, "set_localPosition", {&at});
    il::call(t, "set_localEulerAngles", {&turn});
}

Object* prepared(Object* anchor, const std::string& wanted, bool* any) {
    Object* found = nullptr;
    int count = il::value(il::call(anchor, "get_childCount"), 0);
    bool yes = true, no = false;
    for (int i = count - 1; i >= 0; i--) {
        Object* child = il::call(anchor, "GetChild", {&i});
        std::string name = nameOf(child);
        if (!begins(name, mark)) continue;
        if (any) *any = true;
        bool same = !wanted.empty() && begins(name, wanted) && !found;
        il::call(objectOf(child), "SetActive", {same ? &yes : &no});
        if (same) {
            found = child;
            continue;
        }
        il::call(child, "set_name", {il::str("leet gone")});
        il::callStatic(unity("Object"), "Destroy", {objectOf(child)}, "Object");
    }
    return found;
}

static bool show(Object* anchor, const Look& look, Place place, Object* like) {
    std::string name = mark + prefixOf(look);
    if (prepared(anchor, name)) return true;
    Object* mesh = models::mesh(meshOf(look, place));
    auto materials = materialsOf(look);
    int layer = il::value(il::call(objectOf(like), "get_layer"), 0);
    Object* made = mesh && !materials.empty() ? models::attach(anchor, name, mesh, materials, layer) : nullptr;
    if (made) pose(made, look, place);
    static bool told;
    if (!told) logf("drugs: model of liquid acid %s", made ? "ok" : "failed, it looks like a mushroom");
    told = true;
    return made;
}

static void dress(Object* setter, const Look& look) {
    auto renderers = renderersOf(setter);
    Object* own = transformOf(setter);
    Object* parent = own ? il::call(own, "get_parent") : nullptr;
    if (!own || renderers.empty()) return;
    Place place = placeOf(parent, renderers[0]);
    Object* anchor = place == Place::Shelf ? parent : own;
    bool ours = look.family != Family::Plain && show(anchor, look, place, renderers[0]);
    bool dressed = ours, visible = !ours;
    if (!ours) prepared(anchor, "", &dressed);
    if (anchor != own) prepared(own, "", &dressed);
    if (!dressed) return;
    for (Object* r : renderers) il::call(r, "set_enabled", {&visible});
}

using VisualFn = void (*)(Object*, Object*, Method*);
static VisualFn originalVisual;
static void onVisual(Object* self, Object* definition, Method* m) {
    originalVisual(self, definition, m);
    const Look* next = pending();
    Look look = next ? *next : lookOf(idOf(definition));
    if (!kindOf(look.family)) return dress(self, look);
    Object* own = transformOf(self);
    Object* parent = own ? il::call(own, "get_parent") : nullptr;
    bool dressed = false, yes = true;
    if (begins(nameOf(parent), "Shroom_Stored")) prepared(parent, "", &dressed);
    if (dressed)
        for (Object* r : renderersOf(self)) il::call(r, "set_enabled", {&yes});
    dressKind(self, look, "_meshes");
}

std::string iconOf(const Look& look) {
    if (look.family == Family::Plain) return "";
    if (const Kind* k = kindOf(look.family)) return "drugs/icons/" + k->icon + variant(look).id + ".png";
    return look.family == Family::Vial ? "drugs/icons/vial.png" : std::string("drugs/icons/blotter_") + art(look.art).id + ".png";
}

using IconFn = void (*)(Object*, Object*, Method*);
static IconFn originalIcon;
static void onIcon(Object* self, Object* sprite, Method* m) {
    std::string file = iconOf(lookOf(idOf(self)));
    Object* own = file.empty() ? nullptr : models::sprite(file);
    originalIcon(self, own ? own : sprite, m);
}

void hookLooks() {
    static bool tried;
    if (tried) return;
    tried = true;
    Method* m = il::method(il::cls("ScheduleOne.Product", "ShroomVisualsSetter"), "ApplyVisuals", 1, "ProductDefinition");
    bool ok = m && il::detour(il::code(m), (void*)onVisual, (void**)&originalVisual);
    Method* icon = il::method(il::cls("ScheduleOne.Product", "ProductDefinition"), "SetIcon", 1);
    bool icons = icon && il::detour(il::code(icon), (void*)onIcon, (void**)&originalIcon);
    logf("drugs: look hook %s, icon hook %s", ok ? "ok" : "failed", icons ? "ok" : "failed");
}
}
