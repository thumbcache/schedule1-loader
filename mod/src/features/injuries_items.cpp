#include "character_library.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "injuries.hpp"
#include "models.hpp"
#include "use_treat.hpp"
#include "weapons.hpp"

namespace injuries {
struct Item { const char *id, *name, *about; float price; use::Model model; Vec3 at, turn; float scale; };
static constexpr int itemCount = TreatmentCount + 1;
static const Item items[itemCount] = {
    {"leet_bandage", "Bandage", "Stops bleeding. Wrapped around cracked ribs or bruises it helps them heal faster.", 12, use::Roll, {0.13f, -0.115f, 0.17f}, {20, 30, 12}, 0.8f},
    {"leet_splint", "Splint", "Holds a broken arm or leg still. The bone heals three times as fast.", 45, use::Slats, {0.13f, -0.12f, 0.19f}, {62, 24, 8}, 0.5f},
    {"leet_painkillers", "Painkillers", "Dulls the pain for about six hours. The injury stays.", 25, use::PillBottle, {0.125f, -0.125f, 0.16f}, {0, 25, 0}, 0.8f},
    {"leet_first_aid_kit", "First Aid Kit", "Treats every injury at once and gives back some health.", 140, use::KitBox, {0.14f, -0.15f, 0.22f}, {0, 30, 0}, 0.5f},
    {"leet_naloxone", "Naloxone", "Small injector. Ends an overdose of downers at once. Against drink or uppers it only buys a little time. For yourself, or hold E next to somebody who needs it.", 60, use::Injector, {0.125f, -0.13f, 0.17f}, {20, 25, 14}, 0.75f},
};
struct Made {
    il::Held definition;
    Object *equippable = nullptr, *stored = nullptr;
    bool shaped = false;
};
static Made made[itemCount];

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }

const char* itemId(Treatment t) { return items[t].id; }
int treatmentOf(const std::string& id) {
    for (int i = 0; i < TreatmentCount; i++)
        if (id == items[i].id) return i;
    return -1;
}

void declareItems() {
    for (auto& i : items) weapons::addCustom(i.id, "cuke", i.name, i.about, nullptr);
}

static bool make(const Item& i, Made& m) {
    Object *number = weapons::findDefinition("m1911mag"), *bottle = weapons::findDefinition("chateaulapeepee"), *can = weapons::findDefinition("cuke");
    Object* def = number && bottle && can ? il::callStatic(unity("Object"), "Instantiate", {number}, "Object") : nullptr;
    if (!il::alive(def)) return false;
    m.definition.set(def), m.shaped = false;
    models::keep(def);
    il::call(def, "set_name", {il::str(i.id)});
    il::setRef(def, "_id", il::str(i.id));
    il::setRef(def, "CustomItemUI", nullptr);
    il::setRef(def, "ShopCategories", il::get<Object*>(can, "ShopCategories", nullptr));
    il::write(def, "BasePurchasePrice", i.price);
    il::write(def, "ResellMultiplier", 0.1f);
    il::write(def, "DefaultValue", 1);
    il::write(def, "StackLimit", 5);
    il::write(def, "Category", 7);
    il::write(def, "RequiresLevelToPurchase", false);
    il::write(def, "CombatUtility", 0.f);
    m.equippable = character::clonePrefab(il::get<Object*>(bottle, "Equippable", nullptr), std::string(i.id) + " held");
    m.stored = character::clonePrefab(il::get<Object*>(bottle, "StoredItem", nullptr), std::string(i.id) + " stored");
    if (m.equippable) {
        Vec3 size{i.scale, i.scale, i.scale};
        il::setRef(def, "Equippable", m.equippable);
        il::write(m.equippable, "localPosition", i.at), il::write(m.equippable, "localEulerAngles", i.turn), il::write(m.equippable, "localScale", size);
    }
    if (m.stored) il::setRef(def, "StoredItem", m.stored);
    Object* small = il::get<Object*>(can, "Equippable", nullptr);
    if (Object* others = il::alive(small) && m.equippable ? il::get<Object*>(small, "AvatarEquippable", nullptr) : nullptr) il::setRef(m.equippable, "AvatarEquippable", others);
    if (Object* icon = models::sprite(std::string("injuries/") + i.id + ".png")) il::setRef(def, "_icon", icon);
    weapons::addCustom(i.id, "cuke", i.name, i.about, def);
    return m.equippable && m.stored;
}

static std::vector<Object*> partsOf(Object* component, const char* type) {
    bool yes = true, no = false;
    Object* object = il::alive(component) ? il::call(component, "get_gameObject") : nullptr;
    return object ? il::array(il::call(object, "GetComponentsInternal", {il::typeOf(unity(type)), &yes, &yes, &yes, &no, nullptr})) : std::vector<Object*>{};
}

static Object* donorOf(Object* component) {
    for (Object* r : partsOf(component, "MeshRenderer"))
        for (Object* m : il::array(il::call(r, "get_sharedMaterials")))
            if (il::alive(m) && il::value(il::call(m, "HasProperty", {il::str("_Surface")}, "String"), false) && il::value(il::call(m, "GetFloat", {il::str("_Surface")}, "String"), 1.f) < 0.5f) return m;
    return nullptr;
}

static bool dress(const Item& i, Object* component) {
    auto filters = partsOf(component, "MeshFilter");
    Object *donor = donorOf(component), *mesh = models::mesh(std::string("use/") + use::treat::file(i.model) + ".mesh");
    if (filters.empty() || !donor || !mesh) return false;
    std::vector<Object*> materials;
    for (auto& f : use::treat::finish(i.model)) materials.push_back(models::material(donor, "", f.color.x, f.color.y, f.color.z, f.metal, f.gloss));
    int layer = il::value(il::call(il::call(filters[0], "get_gameObject"), "get_layer"), 0);
    if (!models::attach(il::call(component, "get_transform"), "leet treatment", mesh, materials, layer)) return false;
    for (Object* f : filters) il::call(f, "set_sharedMesh", {nullptr});
    return true;
}

static void shapeNext() {
    for (int i = 0; i < itemCount; i++) {
        Made& m = made[i];
        if (m.shaped || !il::alive(m.definition.object)) continue;
        m.shaped = true;
        bool held = dress(items[i], m.equippable), stored = dress(items[i], m.stored);
        logf("injuries: model of %s, held %s, stored %s", items[i].id, held ? "ok" : "failed", stored ? "ok" : "failed");
        return;
    }
}

void registerItems() {
    if (!weapons::findDefinition("m1911mag") || !weapons::findDefinition("chateaulapeepee") || !weapons::findDefinition("cuke")) return;
    int added = 0;
    for (int i = 0; i < itemCount; i++) {
        if (weapons::findDefinition(items[i].id)) continue;
        if (!il::alive(made[i].definition.object) && !make(items[i], made[i]) && !made[i].definition.object) continue;
        added += weapons::registerItem(items[i].id, made[i].definition.object);
    }
    if (added) logf("injuries: registered %d of %d items", added, itemCount);
    shapeNext();
}

struct Shop { const char* code; void* native = nullptr; std::vector<il::Held> listings; bool off = false; };
static Shop shops[] = {{"gas_mart_west", nullptr, {}}, {"gas_mart_central", nullptr, {}}};

static void forget(Shop& s) {
    for (auto& l : s.listings) l.set(nullptr);
    s.listings.clear();
    s.native = nullptr;
}

void forgetShops() {
    for (auto& s : shops) forget(s);
}

static Object* find(const char* code) {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.UI.Shop", "ShopInterface"), "AllShops", &all);
    for (Object* s : il::list(all))
        if (il::alive(s) && il::text(il::call(s, "get_ShopCode")) == code) return s;
    return nullptr;
}

static void fill(Shop& s, Object* shop) {
    Object* listings = il::get<Object*>(shop, "Listings", nullptr);
    Object* hiddenBy = il::create(il::cls("ScheduleOne.Variables", "BoolVariable"));
    if (!listings || !hiddenBy) return;
    s.listings.reserve(itemCount);
    for (int i = 0; i < itemCount; i++) {
        Object* def = made[i].definition.object;
        Object* listing = il::alive(def) ? weapons::makeListing(shop, listings, hiddenBy, def, items[i].name) : nullptr;
        if (listing) s.listings.emplace_back().set(listing);
    }
    s.off = s.listings.empty();
    logf("injuries: %s sells %d", s.code, (int)s.listings.size());
}

void stockShops(bool open) {
    for (auto& s : shops) {
        Object* shop = s.off ? nullptr : find(s.code);
        if (!shop || !il::get<bool>(shop, "_listingUICreated", false)) continue;
        if (il::nativePtr(shop) != s.native) {
            if (!open) continue;
            forget(s);
            s.native = il::nativePtr(shop);
            fill(s, shop);
        }
        for (auto& l : s.listings) il::write(l.object, "ConditionalVisibility", !open);
    }
}
}
