#include "character_library.hpp"
#include "drinks.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "models.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace drinks {
struct Look { std::string kind, texture; float r = 1, g = 1, b = 1, a = 1, metal = 0, smooth = 0.5f; };
struct Body { std::string glass, liquid; std::vector<std::string> looks; };
struct Made {
    il::Held definition;
    Object *equippable = nullptr, *stored = nullptr;
    bool shaped = false;
};

static std::map<std::string, Look> looks;
static std::map<std::string, Body> bodies;
static std::map<std::string, std::string> shapes;
static std::map<std::string, Made> made;

static std::string shapeOf(const std::string& model) {
    auto it = shapes.find(model);
    return it == shapes.end() ? model : it->second;
}

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }

static void readManifest() {
    if (!looks.empty()) return;
    std::ifstream f(std::filesystem::path(gameDir()) / L"leet-assets" / L"drinks" / L"models.txt");
    for (std::string line, word, name; std::getline(f, line);) {
        std::istringstream in(line);
        if (!(in >> word >> name)) continue;
        if (word == "look") {
            Look l;
            if (in >> l.kind >> l.r >> l.g >> l.b >> l.a >> l.metal >> l.smooth >> l.texture) looks[name] = l;
            continue;
        }
        if (word == "shape") {
            in >> shapes[name];
            continue;
        }
        Body b;
        if (word == "drink") in >> b.glass;
        in >> b.liquid;
        for (std::string extra; in >> extra;) b.looks.push_back(extra);
        bodies[name] = b;
    }
    logf("drinks: %d models listed", (int)bodies.size());
}

struct Item { const char *id, *name, *about, *model; float price; int value, levels; bool cocktail; };

static const char* aboutOf(const Bottle& b) {
    static std::map<std::string, std::string> texts;
    std::string& text = texts[b.id];
    char strength[24];
    snprintf(strength, sizeof strength, " %g%% ABV.", b.abv);
    text = b.abv > 0 ? std::string(b.about) + strength : b.about;
    return text.c_str();
}

static std::vector<Item> items() {
    std::vector<Item> all;
    for (auto& b : bottles()) all.push_back({b.id, b.name, aboutOf(b), b.model, b.price, b.servings, 4, false});
    for (auto* list : {&recipes(), &houseMixes()})
        for (auto& r : *list) {
            Result plain{&r, true, 60, 14, glassInfo[r.glass].sips, ""};
            all.push_back({r.id, r.name, r.about, r.model, r.price, packValue(plain), plain.sips, true});
        }
    return all;
}

void declareItems() {
    for (auto& i : items()) {
        weapons::addCustom(i.id, "cuke", i.name, i.about, nullptr);
        substances::Dose dose = doseOf(i.id, i.value);
        const Bottle* b = bottleOf(i.id);
        if (!b || b->drinkable()) substances::describe(i.id, dose);
    }
}

static void place(const Item& i, Object* equippable) {
    const Bottle* b = bottleOf(i.id);
    float height = b ? b->height : 0.15f, scale = height > 0.19f || (b && b->part == Ice) ? 0.42f : 0.6f;
    Vec3 at{0.122f, height > 0.19f ? -0.127f : -0.133f, 0.138f}, turn{0, 27, 0}, size{scale, scale, scale};
    il::write(equippable, "localPosition", at);
    il::write(equippable, "localEulerAngles", turn);
    il::write(equippable, "localScale", size);
}

static bool make(const Item& i) {
    Object *number = weapons::findDefinition("m1911mag"), *bottle = weapons::findDefinition("chateaulapeepee"), *can = weapons::findDefinition("cuke");
    Object* def = number && bottle && can ? il::callStatic(unity("Object"), "Instantiate", {number}, "Object") : nullptr;
    if (!il::alive(def)) return false;
    Made& m = made[i.id];
    m = {};
    m.definition.set(def);
    models::keep(def);
    il::call(def, "set_name", {il::str(i.id)});
    il::setRef(def, "_id", il::str(i.id));
    il::write(def, "BasePurchasePrice", i.price);
    il::write(def, "ResellMultiplier", 0.1f);
    il::write(def, "DefaultValue", i.value);
    il::write(def, "StackLimit", 1);
    il::write(def, "Category", 7);
    il::write(def, "RequiresLevelToPurchase", false);
    il::write(def, "CombatUtility", 0.f);
    il::setRef(def, "ShopCategories", il::get<Object*>(can, "ShopCategories", nullptr));
    if (i.cocktail) il::setRef(def, "CustomItemUI", nullptr);
    m.equippable = character::clonePrefab(il::get<Object*>(bottle, "Equippable", nullptr), std::string(i.id) + " held");
    m.stored = character::clonePrefab(il::get<Object*>(bottle, "StoredItem", nullptr), std::string(i.id) + " stored");
    if (m.equippable) il::setRef(def, "Equippable", m.equippable), place(i, m.equippable);
    if (m.stored) il::setRef(def, "StoredItem", m.stored);
    Object* small = i.cocktail || std::string(i.model) == "beer_can" ? il::get<Object*>(can, "Equippable", nullptr) : nullptr;
    if (Object* others = small && m.equippable ? il::get<Object*>(small, "AvatarEquippable", nullptr) : nullptr) il::setRef(m.equippable, "AvatarEquippable", others);
    if (Object* icon = models::sprite(std::string("drinks/icon_") + i.model + ".ltex")) il::setRef(def, "_icon", icon);
    weapons::addCustom(i.id, "cuke", i.name, i.about, def);
    return m.equippable && m.stored;
}

static std::vector<Object*> partsOf(Object* component, const char* type) {
    bool yes = true, no = false;
    Object* object = il::alive(component) ? il::call(component, "get_gameObject") : nullptr;
    return object ? il::array(il::call(object, "GetComponentsInternal", {il::typeOf(unity(type)), &yes, &yes, &yes, &no, nullptr})) : std::vector<Object*>{};
}

struct Donors { Object *solid = nullptr, *clear = nullptr; };

static Donors donorsOf(Object* component) {
    Donors d;
    for (Object* r : partsOf(component, "MeshRenderer"))
        for (Object* m : il::array(il::call(r, "get_sharedMaterials"))) {
            if (!il::alive(m) || !il::value(il::call(m, "HasProperty", {il::str("_Surface")}, "String"), false)) continue;
            bool clear = il::value(il::call(m, "GetFloat", {il::str("_Surface")}, "String"), 0.f) > 0.5f;
            (clear ? d.clear : d.solid) = m;
        }
    return d;
}

static Object* materialOf(const std::string& name, const Donors& donors) {
    auto it = looks.find(name);
    if (it == looks.end()) return nullptr;
    const Look& l = it->second;
    bool clear = l.kind == "glass" || l.kind == "clear";
    if (!(clear ? donors.clear : donors.solid)) return nullptr;
    std::string texture = l.kind == "image" ? "drinks/" + l.texture + ".ltex" : "";
    Object* m = models::material(clear ? donors.clear : donors.solid, texture, l.r, l.g, l.b, l.metal, l.smooth);
    if (!m || !clear) return m;
    float color[4] = {l.r, l.g, l.b, l.a};
    int queue = l.kind == "clear" ? 3000 : name == "ice" ? 3001 : 3002;
    il::call(m, "SetColor", {il::str("_BaseColor"), color}, "String,Color");
    il::call(m, "set_renderQueue", {&queue});
    return m;
}

static bool attach(Object* parent, const char* node, const std::string& mesh, const std::vector<std::string>& names, const Donors& donors, int layer) {
    std::vector<Object*> materials;
    for (auto& n : names)
        if (Object* m = materialOf(n, donors)) materials.push_back(m);
    Object* shape = models::mesh("drinks/" + mesh + ".mesh");
    return shape && materials.size() == names.size() && models::attach(parent, node, shape, materials, layer);
}

static std::string liquidMesh(const Item& i, const Body& b, int level) { return (i.cocktail ? "glass_" + b.glass : shapeOf(i.model)) + "_liquid_" + std::to_string(level); }

static bool dressCocktail(const Body& b, Object* root, const Donors& donors, int layer) {
    std::string base = "glass_" + b.glass;
    bool ok = attach(root, "leet glass", base, {"drinking_glass"}, donors, layer);
    for (auto& extra : b.looks) {
        if (extra == "ice") ok &= attach(root, "leet ice", base + "_ice", {"ice"}, donors, layer);
        if (extra == "lime") ok &= attach(root, "leet lime", base + "_lime", {"lime_skin", "lime_cut"}, donors, layer);
        if (extra == "straw") ok &= attach(root, "leet straw", base + "_straw", {"straw"}, donors, layer);
    }
    return ok;
}

static bool dress(const Item& i, Object* component) {
    auto it = bodies.find(i.model);
    Donors donors = donorsOf(component);
    auto filters = partsOf(component, "MeshFilter");
    if (it == bodies.end() || !donors.solid || !donors.clear || filters.empty()) return false;
    int layer = il::value(il::call(il::call(filters[0], "get_gameObject"), "get_layer"), 0);
    Object* root = transformOf(component);
    const Body& b = it->second;
    bool ok = i.cocktail ? dressCocktail(b, root, donors, layer) : attach(root, "leet bottle", shapeOf(i.model), b.looks, donors, layer);
    if (b.liquid != "-") ok &= attach(root, "leet liquid", liquidMesh(i, b, i.levels), {b.liquid}, donors, layer);
    if (ok)
        for (Object* f : filters) il::call(f, "set_sharedMesh", {nullptr});
    return ok;
}

static void shapeNext(const std::vector<Item>& all) {
    for (auto& i : all) {
        auto it = made.find(i.id);
        if (it == made.end() || it->second.shaped || !il::alive(it->second.definition.object)) continue;
        it->second.shaped = true;
        bool held = dress(i, it->second.equippable), stored = dress(i, it->second.stored);
        logf("drinks: model of %s, held %s, stored %s", i.id, held ? "ok" : "failed", stored ? "ok" : "failed");
        return;
    }
}

void registerDrinks() {
    static const std::vector<Item> all = items();
    if (!weapons::findDefinition("m1911mag") || !weapons::findDefinition("chateaulapeepee") || !weapons::findDefinition("cuke")) return;
    readManifest();
    int added = 0;
    for (auto& i : all) {
        if (weapons::findDefinition(i.id)) continue;
        auto it = made.find(i.id);
        if ((it == made.end() || !il::alive(it->second.definition.object)) && !make(i) && !made.count(i.id)) continue;
        added += weapons::registerItem(i.id, made[i.id].definition.object);
    }
    if (added) logf("drinks: registered %d of %d items", added, (int)all.size());
    shapeNext(all);
}

void updateHeld(Object* equippable, const std::string& id, int value) {
    static void* last;
    static int lastLevel;
    const Bottle* b = bottleOf(id);
    const Recipe* r = cocktailOf(id);
    auto body = bodies.find(b ? b->model : r ? r->model : "");
    if (body == bodies.end() || body->second.liquid == "-" || !il::alive(equippable)) return last = nullptr, void();
    int level = b ? (std::max(value, 0) * 4 + b->servings - 1) / b->servings : unpackValue(value).sips;
    if (last == il::nativePtr(equippable) && level == lastLevel) return;
    last = il::nativePtr(equippable), lastLevel = level;
    std::string base = b ? shapeOf(b->model) : "glass_" + body->second.glass;
    Object* mesh = level > 0 ? models::mesh("drinks/" + base + "_liquid_" + std::to_string(level) + ".mesh") : nullptr;
    for (Object* f : partsOf(equippable, "MeshFilter"))
        if (il::text(il::call(f, "get_name")) == "leet liquid") il::call(f, "set_sharedMesh", {mesh});
}

struct Shop { std::string code; void* native = nullptr; std::vector<il::Held> listings; bool off = false; };
static Shop shops[] = {{"gas_mart_west", nullptr, {}}, {"gas_mart_central", nullptr, {}}, {"boutique", nullptr, {}}};

static void forget(Shop& s) {
    for (auto& l : s.listings) l.set(nullptr);
    s.listings.clear();
    s.native = nullptr;
}

void forgetShops() {
    for (auto& s : shops) forget(s);
}

static Object* find(const std::string& code) {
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
    s.listings.reserve(bottles().size());
    int added = 0;
    for (auto& b : bottles()) {
        if (s.code == "boutique" && !b.boutique) continue;
        Object* def = made.count(b.id) ? made[b.id].definition.object : nullptr;
        Object* listing = il::alive(def) ? weapons::makeListing(shop, listings, hiddenBy, def, b.name) : nullptr;
        if (listing) s.listings.emplace_back().set(listing), added++;
    }
    s.off = !added;
    logf("drinks: %s sells %d", s.code.c_str(), added);
}

void stockDrinks(bool open) {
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
