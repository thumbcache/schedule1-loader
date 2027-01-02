#include "drugs.hpp"
#include "drugs_model.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "models.hpp"
#include <algorithm>
#include <cmath>

namespace drugs {
struct Spot { Vec3 at; Quat turn; float size; const char* mesh; };
struct Tint { float r, g, b; };

static Quat times(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
static Quat back(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }
static Vec3 turned(Quat q, Vec3 v) {
    Quat r = times(times(q, {v.x, v.y, v.z, 0}), back(q));
    return {r.x, r.y, r.z};
}
static bool begins(const std::string& text, const char* start) { return !text.rfind(start, 0); }
static bool ends(const std::string& text, const std::string& end) { return text.size() >= end.size() && !text.compare(text.size() - end.size(), end.size(), end); }

static Spot heldSpot(const std::string& holder, Family family) {
    if (begins(holder, "Meth_")) return {{}, {-0.610f, -0.723f, 0.2473f, 0.2098f}, 1.8f, ""};
    if (begins(holder, "Weed_")) return {{}, {-0.5449f, 0.7997f, -0.1621f, 0.1929f}, 1, ""};
    return {{}, {}, family == Family::Ketamine ? 1.1f : 1.f, ""};
}

static float restOf(const Look& look) {
    switch (look.family) {
    case Family::Pill: return 0.0078f;
    case Family::Hash: return 0.0095f;
    case Family::Dmt: return 0.0225f;
    case Family::Vape: return 0.0064f;
    case Family::Edible: return look.art > 2 ? 0.0118f : look.art == 0 ? 0.0082f : look.art == 1 ? 0.0066f : 0.0043f;
    default: return 0.022f;
    }
}

static Spot baggedSpot(const Look& look) {
    constexpr float half = 0.70711f;
    bool many = look.family == Family::Pill || (look.family == Family::Edible && look.art < 4);
    float size = many ? 1.f : look.family == Family::Vape ? 0.72f : look.family == Family::Hash ? 0.9f : 0.85f;
    return {{0, -0.024f, 0}, {0, 0, half, half}, size, many ? "_bag" : ""};
}

static Spot spotOf(const std::string& holder, const std::string& above, const Look& look) {
    constexpr float half = 0.70711f;
    if (begins(holder, "Baggie")) return baggedSpot(look);
    if (begins(holder, "Jar") && above == "Contents") return {{0, 0.03f, 0}, {}, 1.09f, "_jar"};
    if (begins(holder, "Jar")) return {{}, {}, 1, "_jar"};
    if (begins(holder, "Brick")) return {{}, {0, half, 0, half}, 1, "_brick"};
    if (ends(holder, "_Stored")) return {{0, restOf(look) - (begins(holder, "Weed") ? 0.025f : 0.f), 0}, {}, 1, ""};
    if (ends(holder, "_Equippable")) return heldSpot(holder, look.family);
    if (begins(holder, "Unpackaged")) return {{}, {0, 1, 0, 0}, 1.1f, ""};
    if (begins(above, "Shroom_StationItem")) return {{0, 0.027f, 0}, {}, 0.7f, ""};
    return {{}, {}, 1, ""};
}

static Tint tintOf(const Look& look) {
    static const Tint hash[] = {{0.72f, 0.52f, 0.27f}, {0.40f, 0.24f, 0.12f}, {0.13f, 0.095f, 0.075f}, {0.47f, 0.17f, 0.09f}};
    static const Tint ketamine[] = {{0.95f, 0.95f, 0.94f}, {0.68f, 0.84f, 0.95f}, {0.95f, 0.72f, 0.79f}, {0.70f, 0.91f, 0.79f}};
    static const Tint dmt[] = {{0.86f, 0.50f, 0.16f}, {0.93f, 0.70f, 0.30f}, {0.74f, 0.29f, 0.12f}, {0.94f, 0.86f, 0.66f}};
    static const Tint pill[] = {{0.93f, 0.48f, 0.63f}, {0.94f, 0.80f, 0.29f}, {0.36f, 0.59f, 0.86f}, {0.95f, 0.59f, 0.24f}, {0.67f, 0.55f, 0.84f}, {0.49f, 0.82f, 0.67f}, {0.87f, 0.33f, 0.29f}, {0.47f, 0.72f, 0.33f}};
    static const Tint edible[] = {{0.80f, 0.10f, 0.12f}, {1, 0.50f, 0.22f}, {0.20f, 0.62f, 0.20f}, {0.48f, 0.16f, 0.62f}, {0.28f, 0.15f, 0.08f}, {0.28f, 0.15f, 0.08f}, {0.95f, 0.62f, 0.74f}, {0.82f, 0.57f, 0.31f}};
    static const Tint vape[] = {{0.045f, 0.045f, 0.05f}, {0.74f, 0.75f, 0.77f}, {0.85f, 0.62f, 0.25f}, {0.86f, 0.45f, 0.50f}, {0.10f, 0.25f, 0.62f}, {0.10f, 0.42f, 0.27f}, {0.36f, 0.17f, 0.58f}, {0.93f, 0.93f, 0.92f}};
    static const Tint paper[] = {{0.98f, 0.63f, 0.18f}, {0.16f, 0.47f, 0.52f}, {0.60f, 0.45f, 0.45f}, {0.13f, 0.15f, 0.36f}, {0.98f, 0.77f, 0.27f}, {0.33f, 0.64f, 0.75f}, {0.91f, 0.64f, 0.75f}, {0.49f, 0.68f, 0.52f}};
    static const Tint coke[] = {{0.97f, 0.50f, 0.68f}, {0.42f, 0.67f, 0.95f}, {0.52f, 0.86f, 0.62f}, {0.66f, 0.47f, 0.87f}, {0.88f, 0.27f, 0.25f}, {0.10f, 0.10f, 0.11f}};
    static const Tint heroin[] = {{0.055f, 0.034f, 0.022f}, {0.55f, 0.39f, 0.25f}, {0.93f, 0.91f, 0.86f}};
    int i = std::max(look.art, 0);
    switch (look.family) {
    case Family::Coke: return coke[std::min(i, 5)];
    case Family::Heroin: return heroin[std::min(i, 2)];
    case Family::Crack: return {0.93f, 0.86f, 0.68f};
    case Family::Hash: return hash[i & 3];
    case Family::Ketamine: return ketamine[i & 3];
    case Family::Dmt: return dmt[i & 3];
    case Family::Pill: return pill[i & 7];
    case Family::Edible: return edible[i & 7];
    case Family::Vape: return vape[i & 7];
    case Family::Blotter: return paper[i & 7];
    default: return {0.40f, 0.19f, 0.045f};
    }
}

static std::vector<Paint> ediblePaints(const Look& look, const Tint& t) {
    std::string name = variant(look).id;
    if (look.art < 4) return {name == "gummyring" || name == "gummydrop" ? Paint{"drugs/sugar.jpg", t.r, t.g, t.b, 0, 0.35f} : Paint{"", t.r, t.g, t.b, 0, 0.8f}};
    return {{"drugs/" + name + ".jpg", 1, 1, 1, 0, name == "icedbrownie" ? 0.45f : 0.2f}, {name == "blondbrownie" ? "drugs/blondbrownie_side.jpg" : "drugs/brownie_side.jpg", 1, 1, 1, 0, 0.1f}};
}

static std::vector<Paint> paintsOf(const Look& look, const Tint& t) {
    std::string name = look.family == Family::Vial ? "" : variant(look).id;
    switch (look.family) {
    case Family::Vial: return {{"", t.r, t.g, t.b, 0, 0.93f}, {"", 0.025f, 0.025f, 0.028f, 0, 0.35f}, {"drugs/label.jpg", 1, 1, 1, 0, 0.3f}};
    case Family::Blotter: return {{"drugs/blotter_" + name + ".jpg", 1, 1, 1, 0, 0.08f}, {"", 0.86f, 0.84f, 0.79f, 0, 0.05f}};
    case Family::Pill: return {{"drugs/pill_" + name + ".jpg", 1, 1, 1, 0, 0.28f}};
    case Family::Hash:
        if (name == "black") return {{"drugs/hash_stamp_black.jpg", 1, 1, 1, 0, 0.42f}, {"drugs/hash.jpg", t.r, t.g, t.b, 0, 0.42f}};
        return {{"drugs/hash_stamp.jpg", t.r, t.g, t.b, 0, 0.42f}, {"drugs/hash.jpg", t.r, t.g, t.b, 0, 0.42f}};
    case Family::Edible: return ediblePaints(look, t);
    case Family::Vape: return {{"", t.r, t.g, t.b, look.art > 0 && look.art < 4 ? 0.6f : 0.f, 0.6f}, {"", 0.72f, 0.72f, 0.74f, 0.9f, 0.7f}, {"", 0.83f, 0.47f, 0.08f, 0, 0.93f}, {"", 0.03f, 0.03f, 0.032f, 0, 0.5f}};
    case Family::Coke: return {{"drugs/powder.jpg", t.r, t.g, t.b, 0, 0}};
    case Family::Heroin: return {look.art ? Paint{"drugs/powder.jpg", t.r, t.g, t.b, 0, 0} : Paint{"", t.r, t.g, t.b, 0, 0.86f}};
    case Family::Crack: return {{"drugs/powder.jpg", t.r, t.g, t.b, 0, 0.22f}};
    default: return {{"drugs/crystal.jpg", t.r, t.g, t.b, 0, look.family == Family::Dmt ? 0.55f : 0.62f}};
    }
}

static std::string meshOf(const Look& look) {
    switch (look.family) {
    case Family::Vial: return "drugs/vial";
    case Family::Blotter: return "drugs/tab";
    case Family::Pill: return std::string("drugs/pill_") + variant(look).id;
    case Family::Hash: return "drugs/hash";
    case Family::Dmt: return "drugs/dmt";
    case Family::Vape: return "drugs/vape";
    case Family::Edible: return look.art < 4 ? std::string("drugs/") + variant(look).id : "drugs/brownie";
    case Family::Coke: return "drugs/powder";
    case Family::Heroin: return look.art ? "drugs/powder" : "drugs/tar";
    case Family::Crack: return "drugs/rock";
    default: return "drugs/ketamine";
    }
}

static Model modelFor(const Look& look) {
    Tint t = tintOf(look);
    return {meshOf(look), paintsOf(look, t), t.r, t.g, t.b};
}

bool modelOf(const std::string& id, Model& out) {
    Look look = lookOf(id);
    if (look.family == Family::Plain) return false;
    out = modelFor(look);
    out.mesh += ".mesh";
    return true;
}

std::vector<Object*> materialsFor(const Model& model) {
    Object* lit = litMaterial();
    std::vector<Object*> out;
    for (auto& p : model.paints)
        if (Object* o = lit ? models::material(lit, p.texture, p.r, p.g, p.b, p.metallic, p.smooth) : nullptr) out.push_back(o);
    return out.size() == model.paints.size() ? out : std::vector<Object*>{};
}

static float length(Vec3 v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

static void put(Object* made, Object* setter, const Spot& spot) {
    Object* t = il::call(made, "get_transform");
    Vec3 from = il::value(il::call(setter, "get_localPosition"), Vec3{}), scale = il::value(il::call(setter, "get_localScale"), Vec3{1, 1, 1});
    Quat rest = back(il::value(il::call(setter, "get_localRotation"), Quat{})), turn = times(rest, spot.turn);
    if (scale.x < 0.01f || scale.y < 0.01f || scale.z < 0.01f) scale = {1, 1, 1};
    Vec3 at = turned(rest, spot.at - from);
    at = {at.x / scale.x, at.y / scale.y, at.z / scale.z};
    auto size = [&](Vec3 axis) {
        Vec3 a = turned(turn, axis);
        return spot.size / length({a.x * scale.x, a.y * scale.y, a.z * scale.z});
    };
    Vec3 grown{size({1, 0, 0}), size({0, 1, 0}), size({0, 0, 1})};
    il::call(t, "set_localPosition", {&at});
    il::call(t, "set_localRotation", {&turn});
    il::call(t, "set_localScale", {&grown});
}

static std::vector<Object*> renderersOf(Object* setter, const char* field) {
    std::vector<Object*> out;
    Object* own = transformOf(setter);
    for (Object* each : il::array(il::get<Object*>(setter, field, nullptr))) {
        Object* r = each && std::string(field) != "CrystalMaterials" && std::string(field) != "RockMeshes" ? il::get<Object*>(each, "Mesh", nullptr) : each;
        if (!il::alive(r) || nameOf(r) == "Wrapping") continue;
        if (il::value(il::call(transformOf(r), "IsChildOf", {own}), false)) out.push_back(r);
    }
    return out;
}

static bool show(Object* own, const Look& look, Object* like) {
    std::string name = "leet look " + prefixOf(look);
    if (prepared(own, name)) return true;
    Object* parent = il::call(own, "get_parent");
    Object* above = il::alive(parent) ? il::call(parent, "get_parent") : nullptr;
    Spot spot = spotOf(nameOf(parent), nameOf(above), look);
    Model model = modelFor(look);
    Object* mesh = models::mesh(model.mesh + spot.mesh + ".mesh");
    auto materials = materialsFor(model);
    int layer = il::value(il::call(objectOf(like), "get_layer"), 0);
    Object* made = mesh && !materials.empty() ? models::attach(own, name, mesh, materials, layer) : nullptr;
    if (made) put(made, own, spot);
    static bool told[16];
    if (bool& t = told[(int)look.family & 15]; !t) t = true, logf("drugs: model of %s %s", kindOf(look.family)->root.c_str(), made ? "ok" : "failed, it keeps the game's look");
    return made;
}

static void dress(Object* setter, Object* definition, const char* field) {
    const Look* next = pending();
    dressKind(setter, next ? *next : lookOf(idOf(definition)), field);
}

void dressKind(Object* setter, const Look& look, const char* field) {
    auto renderers = renderersOf(setter, field);
    Object* own = transformOf(setter);
    if (!own || renderers.empty()) return;
    bool ours = kindOf(look.family) && show(own, look, renderers[0]);
    bool dressed = ours, visible = !ours;
    if (!ours) prepared(own, "", &dressed);
    if (!dressed) return;
    for (Object* r : renderers) il::call(r, "set_enabled", {&visible});
}

using VisualFn = void (*)(Object*, Object*, Method*);
static VisualFn originalMeth, originalCocaine, originalWeed;
static void onMeth(Object* self, Object* definition, Method* m) { originalMeth(self, definition, m), dress(self, definition, "CrystalMaterials"); }
static void onCocaine(Object* self, Object* definition, Method* m) { originalCocaine(self, definition, m), dress(self, definition, "RockMeshes"); }
static void onWeed(Object* self, Object* definition, Method* m) { originalWeed(self, definition, m), dress(self, definition, "Meshes"); }

static bool hook(const char* name, VisualFn replacement, VisualFn& original) {
    Method* m = il::method(il::cls("ScheduleOne.Product", name), "ApplyVisuals", 1, "ProductDefinition");
    return m && il::detour(il::code(m), (void*)replacement, (void**)&original);
}

void hookModels() {
    static bool tried;
    if (tried) return;
    tried = true;
    int done = hook("MethVisualsSetter", onMeth, originalMeth) + hook("CocaineVisualsSetter", onCocaine, originalCocaine) + hook("WeedVisualsSetter", onWeed, originalWeed);
    logf("drugs: %d of 3 model hooks", done);
}
}
