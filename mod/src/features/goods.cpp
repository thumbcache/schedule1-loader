#include "goods.hpp"
#include "character_library.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "models.hpp"
#include "module.hpp"
#include "substances.hpp"
#include "weapons.hpp"
#include "worlds.hpp"
#include <filesystem>
#include <fstream>
#include <map>
#include <set>

namespace goods {
struct Made {
    il::Held definition;
    Object *equippable = nullptr, *stored = nullptr;
    bool shaped = false;
};
struct Shop {
    const char* code;
    int kind;
    void* native = nullptr;
    std::vector<il::Held> listings;
    bool off = false;
};
struct Donors { Object *solid = nullptr, *clear = nullptr; };

static std::map<std::string, Made> made;
static Shop shops[] = {{"gas_mart_west", GasMarts, nullptr, {}}, {"gas_mart_central", GasMarts, nullptr, {}}, {"boutique", Boutique, nullptr, {}}, {"handy_hanks", Hardware, nullptr, {}}, {"dans_hardware", Hardware, nullptr, {}}};
static std::string chosen;
static std::set<std::string> searched;
static float sinceItems;
static bool pressed;

std::string chosenTray() { return chosen; }

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-trays.ini"; }

static void load() {
    for (auto& g : all()) weapons::addCustom(g.id, "cuke", g.name, g.about, nullptr);
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);)
        if (line.rfind("tray=", 0) == 0 && goodOf(line.substr(5))) chosen = line.substr(5);
        else if (line.rfind("searched=", 0) == 0) searched.insert(line.substr(9));
}

static void save() {
    std::ofstream f(file());
    f << "tray=" << chosen << '\n';
    for (auto& s : searched) f << "searched=" << s << '\n';
}

static void place(const Good& g, Object* equippable) {
    Vec3 at = g.tray() ? Vec3{0.105f, -0.105f, 0.17f} : Vec3{0.122f, -0.133f, 0.138f}, size{g.scale, g.scale, g.scale};
    il::write(equippable, "localPosition", at);
    il::write(equippable, "localEulerAngles", Vec3{g.turn[0], g.turn[1], g.turn[2]});
    il::write(equippable, "localScale", size);
    il::setRef(equippable, "AvatarEquippable", nullptr);
}

static bool make(const Good& g) {
    Object *plain = weapons::findDefinition("m1911mag"), *bottle = weapons::findDefinition("chateaulapeepee"), *can = weapons::findDefinition("cuke");
    Object* def = plain && bottle && can ? il::callStatic(unity("Object"), "Instantiate", {plain}, "Object") : nullptr;
    if (!il::alive(def)) return false;
    Made& m = made[g.id];
    m = {};
    m.definition.set(def);
    models::keep(def);
    il::call(def, "set_name", {il::str(g.id)});
    il::setRef(def, "_id", il::str(g.id));
    il::write(def, "BasePurchasePrice", g.price);
    il::write(def, "ResellMultiplier", 0.4f);
    il::write(def, "DefaultValue", 1);
    il::write(def, "StackLimit", 1);
    il::write(def, "Category", 7);
    il::write(def, "RequiresLevelToPurchase", false);
    il::write(def, "CombatUtility", 0.f);
    il::setRef(def, "ShopCategories", il::get<Object*>(can, "ShopCategories", nullptr));
    il::setRef(def, "CustomItemUI", nullptr);
    m.equippable = character::clonePrefab(il::get<Object*>(bottle, "Equippable", nullptr), std::string(g.id) + " held");
    m.stored = character::clonePrefab(il::get<Object*>(bottle, "StoredItem", nullptr), std::string(g.id) + " stored");
    if (m.equippable) il::setRef(def, "Equippable", m.equippable), place(g, m.equippable);
    if (m.stored) il::setRef(def, "StoredItem", m.stored);
    if (Object* icon = models::sprite(g.icon)) il::setRef(def, "_icon", icon);
    weapons::addCustom(g.id, "cuke", g.name, g.about, def);
    return m.equippable && m.stored;
}

static std::vector<Object*> partsOf(Object* component, const char* type) {
    bool yes = true, no = false;
    Object* object = il::alive(component) ? il::call(component, "get_gameObject") : nullptr;
    return object ? il::array(il::call(object, "GetComponentsInternal", {il::typeOf(unity(type)), &yes, &yes, &yes, &no, nullptr})) : std::vector<Object*>{};
}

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

static Object* materialOf(const Coat& c, const Donors& donors) {
    Object* donor = c.clear ? donors.clear : donors.solid;
    if (size_t end = c.image.rfind(".ltex"); donor && c.image.rfind("locks/tex/", 0) == 0) return models::detailed(donor, c.image, c.image.substr(0, end) + "_n.ltex", c.image.substr(0, end) + "_m.ltex");
    Object* m = donor ? models::material(donor, c.image, c.r, c.g, c.b, c.metal, c.gloss) : nullptr;
    if (!m || !c.clear) return m;
    float color[4] = {c.r, c.g, c.b, 0.2f};
    int queue = 3002;
    il::call(m, "SetColor", {il::str("_BaseColor"), color}, "String,Color");
    il::call(m, "set_renderQueue", {&queue});
    return m;
}

static bool dress(const Good& g, Object* component) {
    Donors donors = donorsOf(component);
    auto filters = partsOf(component, "MeshFilter");
    Object* mesh = filters.empty() ? nullptr : models::mesh(g.mesh);
    std::vector<Object*> materials;
    for (auto& c : g.coats)
        if (Object* m = materialOf(c, donors)) materials.push_back(m);
    if (!mesh || materials.size() != g.coats.size()) return false;
    int layer = il::value(il::call(il::call(filters[0], "get_gameObject"), "get_layer"), 0);
    if (!models::attach(il::call(component, "get_transform"), "leet good", mesh, materials, layer)) return false;
    for (Object* f : filters) il::call(f, "set_sharedMesh", {nullptr});
    return true;
}

static void shapeNext() {
    for (auto& g : all()) {
        auto it = made.find(g.id);
        if (it == made.end() || it->second.shaped || !il::alive(it->second.definition.object)) continue;
        it->second.shaped = true;
        bool held = dress(g, it->second.equippable), stored = dress(g, it->second.stored);
        logf("goods: model of %s, held %s, stored %s", g.id, held ? "ok" : "failed", stored ? "ok" : "failed");
        return;
    }
}

static void registerGoods() {
    for (const char* donor : {"m1911mag", "chateaulapeepee", "cuke"})
        if (!weapons::findDefinition(donor)) return;
    int added = 0;
    for (auto& g : all()) {
        if (weapons::findDefinition(g.id)) continue;
        auto it = made.find(g.id);
        if ((it == made.end() || !il::alive(it->second.definition.object)) && !make(g) && !made.count(g.id)) continue;
        added += weapons::registerItem(g.id, made[g.id].definition.object);
    }
    if (added) logf("goods: registered %d of %d items", added, (int)all().size());
    shapeNext();
}

static void forget(Shop& s) {
    for (auto& l : s.listings) l.set(nullptr);
    s.listings.clear();
    s.native = nullptr;
}

static Object* find(const std::string& code) {
    Object* list = nullptr;
    il::getStatic(il::cls("ScheduleOne.UI.Shop", "ShopInterface"), "AllShops", &list);
    for (Object* s : il::list(list))
        if (il::alive(s) && il::text(il::call(s, "get_ShopCode")) == code) return s;
    return nullptr;
}

static void fill(Shop& s, Object* shop) {
    Object* listings = il::get<Object*>(shop, "Listings", nullptr);
    Object* hiddenBy = il::create(il::cls("ScheduleOne.Variables", "BoolVariable"));
    if (!listings || !hiddenBy) return;
    s.listings.reserve(all().size());
    int added = 0;
    for (auto& g : all()) {
        Object* def = (g.shops & s.kind) && made.count(g.id) ? made[g.id].definition.object : nullptr;
        Object* listing = il::alive(def) ? weapons::makeListing(shop, listings, hiddenBy, def, g.name) : nullptr;
        if (listing) s.listings.emplace_back().set(listing), added++;
    }
    s.off = !added;
    logf("goods: %s sells %d", s.code, added);
}

static void stock(bool open) {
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

static bool clicked(const Frame& f) {
    int primary = 0;
    bool free = !f.covered && !f.paused && f.focused && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 0) == 0;
    bool now = free && il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "GetButton", {&primary}), false);
    bool edge = now && !pressed;
    pressed = now;
    return edge;
}

static void choose(const Frame& f) {
    if (!clicked(f) || !il::alive(f.inventory)) return;
    Object* item = il::call(f.inventory, "get_EquippedItem");
    const Good* g = item ? goodOf(weapons::idOf(item)) : nullptr;
    if (!g) return;
    if (g->glass == gearKind) return weapons::say("Keep it on you. Use it at the door, the shutter or the safe.");
    if (!g->tray()) return weapons::say("Keep it on you. Pouring needs it.");
    chosen = g->id;
    save();
    weapons::say(std::string(g->name) + " is the one you will use.");
}

static void discover(const Frame& f) {
    Object* home = il::call(f.player, "get_CurrentProperty");
    std::string world = worlds::active();
    if (world.empty() || !il::alive(home) || !il::value(il::call(home, "get_IsOwned"), false)) return;
    std::string code = il::text(il::call(home, "get_PropertyCode")), place = world + "/" + code;
    if (code.empty() || searched.count(place)) return;
    static const int cupboard[] = {0, 1, 4, 0, 2, 5};
    unsigned sum = 0;
    for (char c : code) sum = sum * 31 + (unsigned char)c;
    const char* id = glassId(cupboard[sum % 6]);
    if (!*id) return;
    Object* def = weapons::findDefinition(id);
    int one = 1;
    Object* item = il::alive(def) ? il::call(def, "GetDefaultInstance", {&one}) : nullptr;
    if (!item || !il::value(il::call(f.inventory, "CanItemFitInInventory", {item, &one}), false)) return;
    searched.insert(place);
    save();
    il::call(f.inventory, "AddItemToInventory", {item});
    weapons::say(std::string("You found a glass in a cupboard: ") + goodOf(id)->name + ".");
    logf("goods: found %s in %s", id, code.c_str());
}

static void menu() {
    static DWORD last;
    if (GetTickCount() - last < 150) return;
    last = GetTickCount();
    registerGoods();
}

static void enter(const Frame&) { sinceItems = 9, pressed = false; }

static void tick(const Frame& f) {
    choose(f);
    if ((sinceItems += f.dt) < 0.5f) return;
    sinceItems = 0;
    registerGoods();
    stock(weapons::contentOpen());
    if (weapons::contentOpen() && il::alive(f.player) && il::alive(f.inventory)) discover(f);
}

static void leave() {
    for (auto& s : shops) forget(s);
}
}

extern const Module goodsModule;
const Module goodsModule{.name = "goods", .load = goods::load, .save = goods::save, .menu = goods::menu, .enter = goods::enter, .tick = goods::tick, .leave = goods::leave};
