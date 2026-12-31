#include "character_library.hpp"
#include "il2cpp.hpp"
#include "models.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <cmath>

namespace character {
enum Make { Painted, Dressed, Rigid };
struct Garment {
    const char *id, *name, *about, *item, *object;
    Make make;
    const char* file;
    int order = 0;
    float price = 1.25f;
    int colour = 0;
    bool tinted = false, hat = false;
    std::vector<const char*> looks = {};
};

static const std::vector<Garment>& garments() {
    enum { White = 0, LightGrey = 1, Charcoal = 3, SkyBlue = 18 };
    static const std::vector<Garment> all = {
        {"leet_hoodie", "Hoodie", "Heavy cotton with a front pocket.", "buttonup", "buttonupshirt", Painted, "hoodie", 45, 1.4f, Charcoal, true},
        {"leet_sweatshirt", "Sweatshirt", "Plain, warm and ribbed at the cuffs.", "buttonup", "buttonupshirt", Painted, "sweatshirt", 45, 1.2f, LightGrey, true},
        {"leet_striped_tee", "Striped T-Shirt", "Horizontal stripes. They match everything.", "tshirt", "tshirt", Painted, "striped_tee", 45, 1.25f, White, true},
        {"leet_raglan_tee", "Baseball T-Shirt", "Three quarter sleeves in a darker tone.", "tshirt", "tshirt", Painted, "raglan_tee", 45, 1.3f, White, true},
        {"leet_camo_tee", "Camo T-Shirt", "Woodland pattern.", "tshirt", "tshirt", Painted, "camo_tee", 45, 1.35f},
        {"leet_camo_cargo", "Camo Cargo Pants", "Woodland pattern and deep side pockets.", "cargopants", "jeans", Painted, "camo_cargo", 35, 1.3f},
        {"leet_track_trousers", "Track Pants", "Elastic waist and two side stripes.", "jeans", "jeans", Painted, "track_trousers", 35, 1.1f, Charcoal, true},
        {"leet_ripped_jeans", "Ripped Jeans", "Worn through at the knees. On purpose.", "jeans", "jeans", Painted, "ripped_jeans", 35, 1.4f, SkyBlue, true},
        {"leet_sport_shorts", "Sport Shorts", "Light shorts with side stripes.", "jorts", "jorts", Painted, "sport_shorts", 35, 1.1f, Charcoal, true},
        {"leet_denim_jacket", "Denim Jacket", "Stitched denim with copper buttons.", "collarjacket", "collarjacket", Dressed, "denim_jacket", 0, 1.3f},
        {"leet_varsity_jacket", "Varsity Jacket", "Navy body, cream sleeves, striped cuffs.", "collarjacket", "collarjacket", Dressed, "varsity_jacket", 0, 1.5f},
        {"leet_field_jacket", "Field Jacket", "Camo jacket with four pockets.", "collarjacket", "collarjacket", Dressed, "field_jacket", 0, 1.4f},
        {"leet_street_sneakers", "Street Sneakers", "Black sneakers with a white sole.", "sneakers", "sneakers", Dressed, "street_sneakers", 0, 1.4f},
        {"leet_retro_sneakers", "Retro Sneakers", "White, red and blue running shoes.", "sneakers", "sneakers", Dressed, "retro_sneakers", 0, 1.5f},
        {"leet_snapback", "Black Snapback", "Black cap with a short brim.", "cap", "goldaviators", Rigid, "snapback", 0, 1.4f, White, false, true, {"clothing/snapback.jpg"}},
        {"leet_snapback_cream", "Two-tone Snapback", "Green cap with a cream front.", "cap", "goldaviators", Rigid, "snapback", 0, 1.5f, White, false, true, {"clothing/snapback_cream.jpg"}},
        {"leet_square_shades", "Square Sunglasses", "Thick black frame, dark lenses.", "legendsunglasses", "goldaviators", Rigid, "square_shades", 0, 1.1f, White, false, false, {"#080808 0 0.75", "#121416 0 0.92"}},
        {"leet_headphones", "Headphones", "Over-ear headphones. Not plugged in.", "cap", "goldaviators", Rigid, "headphones", 0, 3, White, false, false, {"#18181A 0 0.55", "#0C0C0D 0 0.2", "#A4A5A8 0.9 0.6"}},
    };
    return all;
}

struct MadeItem {
    il::Held definition;
    bool dressed = false;
};
static std::map<std::string, MadeItem> made;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }

void declareClothes() {
    for (auto& g : garments()) weapons::addCustom(g.id, g.item, g.name, g.about, nullptr);
}

static std::string iconOf(const Garment& g) { return std::string("clothing/icons/") + (std::string(g.id) == "leet_snapback_cream" ? "snapback_cream" : g.file) + ".png"; }

static bool define(const Garment& g) {
    Object* donor = weapons::findDefinition(g.item);
    if (!donor || !il::isA(donor, il::cls("ScheduleOne.Clothing", "ClothingDefinition"))) return false;
    Object* def = il::callStatic(unity("Object"), "Instantiate", {donor}, "Object");
    if (!il::alive(def)) return false;
    models::keep(def);
    made[g.id].definition.set(def);
    il::call(def, "set_name", {il::str(g.id)});
    il::setRef(def, "_id", il::str(g.id));
    float base = il::get(donor, "BasePurchasePrice", 50.f);
    il::write(def, "BasePurchasePrice", std::max(5.f, std::round(base * g.price / 5) * 5));
    il::write(def, "Colorable", g.tinted);
    il::write(def, "DefaultColor", g.colour);
    if (Object* icon = models::sprite(iconOf(g))) il::setRef(def, "_icon", icon);
    weapons::addCustom(g.id, g.item, g.name, g.about, def);
    return true;
}

static std::vector<Object*> partsOf(Object* component, const char* type) {
    bool yes = true, no = false;
    Object* object = il::alive(component) ? il::call(component, "get_gameObject") : nullptr;
    return object ? il::array(il::call(object, "GetComponentsInternal", {il::typeOf(unity(type)), &yes, &yes, &yes, &no, nullptr})) : std::vector<Object*>{};
}

static Object* litDonor(const char* object) {
    for (Object* r : partsOf(avatarObject(object), "SkinnedMeshRenderer"))
        if (Object* m = il::call(r, "get_sharedMaterial"); il::alive(m) && il::value(il::call(m, "HasProperty", {il::str("_BaseMap")}, "String"), false)) return m;
    return nullptr;
}

static Object* cloth(const Garment& g) {
    Object* donor = litDonor(g.object);
    Object* look = donor ? models::material(donor, std::string("clothing/") + g.file + ".jpg", 1, 1, 1, 0, 0.22f) : nullptr;
    Object* normal = look ? models::dataTexture(std::string("clothing/") + g.file + "_normal.png") : nullptr;
    if (!normal) return look;
    float full = 1;
    il::call(look, "SetTexture", {il::str("_BumpMap"), normal}, "String,Texture");
    il::call(look, "SetFloat", {il::str("_BumpScale"), &full}, "String,Single");
    il::call(look, "EnableKeyword", {il::str("_NORMALMAP")});
    return look;
}

static bool dress(const Garment& g, Object* object) {
    Object* look = cloth(g);
    int count = 0;
    for (Object* r : look ? partsOf(object, "SkinnedMeshRenderer") : std::vector<Object*>{}) {
        Object* slots = il::call(r, "get_sharedMaterials");
        size_t n = slots ? *(size_t*)((char*)slots + 0x18) : 0;
        for (size_t i = 0; i < n; i++) ((Object**)((char*)slots + 0x20))[i] = look;
        if (n) il::call(r, "set_sharedMaterials", {slots}), count++;
    }
    return count > 0;
}

static Object* rigidMaterial(const std::string& look) {
    Object* donor = litDonor("cap");
    if (!donor || look[0] != '#') return donor ? models::material(donor, look, 1, 1, 1, 0, 0.15f) : nullptr;
    unsigned rgb = 0;
    float metal = 0, smooth = 0;
    if (sscanf(look.c_str(), "#%x %f %f", &rgb, &metal, &smooth) != 3) return nullptr;
    return models::material(donor, "", (rgb >> 16 & 255) / 255.f, (rgb >> 8 & 255) / 255.f, (rgb & 255) / 255.f, metal, smooth);
}

static bool reshape(const Garment& g, Object* object) {
    auto filters = partsOf(object, "MeshFilter");
    Object* mesh = models::mesh(std::string("clothing/") + g.file + ".mesh");
    std::vector<Object*> looks;
    for (const char* look : g.looks)
        if (Object* m = rigidMaterial(look)) looks.push_back(m);
    if (filters.empty() || !mesh || looks.size() != g.looks.size()) return false;
    for (Object* f : filters) il::call(f, "set_sharedMesh", {nullptr});
    int layer = il::value(il::call(il::call(filters[0], "get_gameObject"), "get_layer"), 0);
    if (!models::attach(il::call(filters[0], "get_transform"), "leet clothing", mesh, looks, layer)) return false;
    if (g.hat) il::setRef(object, "_flags", il::newArray(il::cls("ScheduleOne.Core.Avatar", "EAvatarObjectFlags"), 1));
    return true;
}

static bool visuals(const Garment& g) {
    if (avatarObject(g.id)) return true;
    Paint paint;
    if (g.make == Painted) paint = {std::string("clothing/") + g.file + ".png", std::string("clothing/") + g.file + "_normal.png", g.order, true};
    Object* object = cloneObject(g.object, g.id, paint);
    if (!object) return false;
    return g.make == Painted || (g.make == Dressed ? dress(g, object) : reshape(g, object));
}

static void dressNext(int most) {
    if (!avatarObject("tshirt") || !avatarObject("goldaviators")) return;
    for (auto& g : garments()) {
        auto it = made.find(g.id);
        if (it == made.end() || it->second.dressed || !il::alive(it->second.definition.object)) continue;
        if (most-- <= 0) return;
        it->second.dressed = true;
        bool ok = visuals(g);
        if (ok) il::setRef(it->second.definition.object, "ClothingAvatarObject", avatarObject(g.id));
        logf("clothes: %s %s", g.id, ok ? "ok" : "failed, it looks like the item it was made from");
    }
}

void registerClothes(bool all) {
    if (!weapons::findDefinition("tshirt") || !weapons::findDefinition("collarjacket")) return;
    int added = 0;
    for (auto& g : garments()) {
        if (weapons::findDefinition(g.id)) continue;
        auto it = made.find(g.id);
        if ((it == made.end() || !il::alive(it->second.definition.object)) && !define(g)) continue;
        added += weapons::registerItem(g.id, made[g.id].definition.object);
    }
    if (added) logf("clothes: registered %d of %d", added, (int)garments().size());
    dressNext(all ? 1000 : 2);
}

struct Shelf { void* native = nullptr; std::vector<il::Held> listings; };
static Shelf shelf;

void forgetClothingShop() {
    for (auto& l : shelf.listings) l.set(nullptr);
    shelf = {};
}

static Object* clothingShop() {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.UI.Shop", "ShopInterface"), "AllShops", &all);
    for (Object* s : il::list(all))
        if (il::alive(s) && il::isA(s, il::cls("ScheduleOne.UI.Shop", "ClothingShopInterface"))) return s;
    return nullptr;
}

static bool fill(Object* shop) {
    Object* listings = il::get<Object*>(shop, "Listings", nullptr);
    Object* hiddenBy = il::create(il::cls("ScheduleOne.Variables", "BoolVariable"));
    if (!listings || !hiddenBy) return false;
    shelf.listings.reserve(garments().size());
    int added = 0;
    for (auto& g : garments()) {
        Object* def = made.count(g.id) ? made[g.id].definition.object : nullptr;
        Object* listing = il::alive(def) ? weapons::makeListing(shop, listings, hiddenBy, def, g.name) : nullptr;
        if (listing) shelf.listings.emplace_back().set(listing), added++;
    }
    logf("clothes: the clothing shop sells %d of %d", added, (int)garments().size());
    return added > 0;
}

void stockClothes(bool open) {
    static bool off;
    Object* shop = off ? nullptr : clothingShop();
    if (!shop || !il::get<bool>(shop, "_listingUICreated", false)) return;
    if (il::nativePtr(shop) != shelf.native) {
        if (!open) return;
        forgetClothingShop();
        shelf.native = il::nativePtr(shop);
        off = !fill(shop);
    }
    for (auto& l : shelf.listings) il::write(l.object, "ConditionalVisibility", !open);
}
}
