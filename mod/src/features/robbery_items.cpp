#include "character_library.hpp"
#include "il2cpp.hpp"
#include "models.hpp"
#include "robbery.hpp"
#include "weapons.hpp"

namespace robbery {
static constexpr const char *toolsName = "Break-in Tools", *toolsAbout = "A pry bar and a thin blade in a case. Levers plain doors and cars open. Strong locks need a locksmith set.";
static struct {
    il::Held definition;
    Object *held = nullptr, *stored = nullptr;
    bool shaped = false;
} made;

void declareItems() { weapons::addCustom(toolsId, "cuke", toolsName, toolsAbout, nullptr); }

static bool make() {
    Object *number = weapons::findDefinition("m1911mag"), *bottle = weapons::findDefinition("chateaulapeepee"), *can = weapons::findDefinition("cuke");
    Object* def = number && bottle && can ? il::callStatic(il::cls("UnityEngine", "Object"), "Instantiate", {number}, "Object") : nullptr;
    if (!il::alive(def)) return false;
    made.definition.set(def), made.shaped = false;
    models::keep(def);
    il::call(def, "set_name", {il::str(toolsId)});
    il::setRef(def, "_id", il::str(toolsId));
    il::setRef(def, "CustomItemUI", nullptr);
    il::setRef(def, "ShopCategories", il::get<Object*>(can, "ShopCategories", nullptr));
    il::write(def, "BasePurchasePrice", 650.f), il::write(def, "ResellMultiplier", 0.1f), il::write(def, "CombatUtility", 0.f);
    il::write(def, "DefaultValue", 1), il::write(def, "StackLimit", 1), il::write(def, "Category", 3);
    il::write(def, "RequiresLevelToPurchase", false);
    made.held = character::clonePrefab(il::get<Object*>(bottle, "Equippable", nullptr), "leet tools held");
    made.stored = character::clonePrefab(il::get<Object*>(bottle, "StoredItem", nullptr), "leet tools stored");
    if (made.held) {
        Vec3 at{0.14f, -0.15f, 0.22f}, turn{0, 30, 0}, size{0.5f, 0.5f, 0.5f};
        il::setRef(def, "Equippable", made.held);
        il::write(made.held, "localPosition", at), il::write(made.held, "localEulerAngles", turn), il::write(made.held, "localScale", size);
        Object* small = il::get<Object*>(can, "Equippable", nullptr);
        if (Object* others = il::alive(small) ? il::get<Object*>(small, "AvatarEquippable", nullptr) : nullptr) il::setRef(made.held, "AvatarEquippable", others);
    }
    if (made.stored) il::setRef(def, "StoredItem", made.stored);
    if (Object* icon = models::sprite("robbery/leet_break_tools.png")) il::setRef(def, "_icon", icon);
    weapons::addCustom(toolsId, "cuke", toolsName, toolsAbout, def);
    return made.held && made.stored;
}

static std::vector<Object*> partsOf(Object* component, const char* type) {
    bool yes = true, no = false;
    Object* object = il::alive(component) ? il::call(component, "get_gameObject") : nullptr;
    return object ? il::array(il::call(object, "GetComponentsInternal", {il::typeOf(il::cls("UnityEngine", type)), &yes, &yes, &yes, &no, nullptr})) : std::vector<Object*>{};
}

static Object* donorOf(Object* component) {
    for (Object* r : partsOf(component, "MeshRenderer"))
        for (Object* m : il::array(il::call(r, "get_sharedMaterials")))
            if (il::alive(m) && il::value(il::call(m, "HasProperty", {il::str("_Surface")}, "String"), false) && il::value(il::call(m, "GetFloat", {il::str("_Surface")}, "String"), 1.f) < 0.5f) return m;
    return nullptr;
}

static bool dress(Object* component) {
    auto filters = partsOf(component, "MeshFilter");
    Object *donor = donorOf(component), *mesh = models::mesh("use/kitbox.mesh");
    if (filters.empty() || !donor || !mesh) return false;
    static constexpr float looks[4][5] = {{0.07f, 0.08f, 0.1f, 0.2f, 0.4f}, {0.1f, 0.11f, 0.13f, 0.2f, 0.4f}, {0.04f, 0.04f, 0.045f, 0, 0.35f}, {0.6f, 0.61f, 0.63f, 0.9f, 0.6f}};
    std::vector<Object*> materials;
    for (auto& l : looks) materials.push_back(models::material(donor, "", l[0], l[1], l[2], l[3], l[4]));
    int layer = il::value(il::call(il::call(filters[0], "get_gameObject"), "get_layer"), 0);
    if (!models::attach(il::call(component, "get_transform"), "leet tools", mesh, materials, layer)) return false;
    for (Object* f : filters) il::call(f, "set_sharedMesh", {nullptr});
    return true;
}

void registerItems() {
    if (!weapons::findDefinition("m1911mag") || !weapons::findDefinition("chateaulapeepee") || !weapons::findDefinition("cuke")) return;
    if (!weapons::findDefinition(toolsId)) {
        if (!il::alive(made.definition.object)) make();
        if (made.definition.object && weapons::registerItem(toolsId, made.definition.object)) logf("robbery: break-in tools registered");
    }
    if (made.shaped || !il::alive(made.definition.object)) return;
    made.shaped = true;
    bool held = dress(made.held), stored = dress(made.stored);
    logf("robbery: model of the tools, held %s, stored %s", held ? "ok" : "failed", stored ? "ok" : "failed");
}
}
