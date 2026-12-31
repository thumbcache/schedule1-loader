#include "attach_items.hpp"
#include "attach_ammo.hpp"
#include "character_library.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "models.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <cstdint>
#include <map>
#include <set>

namespace attach {
struct Made { il::Held definition; };
static std::map<std::string, Made> guns, singles;
static std::set<std::string> failed;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }
static Object* objectOf(Object* o) { return il::alive(o) ? il::call(o, "get_gameObject") : nullptr; }
static std::string file(const std::string& name) { return "attach/" + name; }

static bool sightPart(const std::string& mesh) {
    for (const char* n : {"reflex", "reddot", "holo", "scope2", "scope4", "rail", "underrail", "plate", "riser"})
        if (mesh == n) return true;
    return false;
}

static std::string folderOf(const std::string& mesh) { return file(mesh == "ammo" ? "ammo/" : sightPart(mesh) ? "sights/" : "hardware/"); }

static Object* donorLook() {
    Object* pistol = weapons::findDefinition("m1911");
    return pistol ? weapons::donorMaterial(il::get<Object*>(pistol, "Equippable", nullptr)) : nullptr;
}

static Object* lookFor(const std::string& mesh) {
    Object* donor = donorLook();
    std::string folder = folderOf(mesh);
    return donor ? models::detailed(donor, folder + "base.ltex", folder + "normal.ltex", folder + "mask.ltex") : nullptr;
}

Object* glow(float power) {
    Object* donor = donorLook();
    Object* made = donor ? models::material(donor, "", 1, 0.02f, 0.012f, 0, 0.1f + power * 0.001f) : nullptr;
    if (!made) return nullptr;
    float color[4] = {power, power * 0.02f, power * 0.012f, 1};
    il::call(made, "SetColor", {il::str("_EmissionColor"), color}, "String,Color");
    il::call(made, "EnableKeyword", {il::str("_EMISSION")}, "String");
    return made;
}

static bool hang(Object* parent, const char* node, const std::string& name, Object* mesh, Object* look, const Placed& spot) {
    if (!mesh || !look) return false;
    int layer = il::value(il::call(objectOf(parent), "get_layer"), 0);
    Object* made = models::attach(parent, name, mesh, {look}, layer);
    Object* t = transformOf(made);
    if (!t) return logf("attach: %s could not go on %s", name.c_str(), node), false;
    Vec3 at{spot.at[0], spot.at[1], spot.at[2]};
    float turn[4] = {spot.turn[0], spot.turn[1], spot.turn[2], spot.turn[3]};
    il::call(t, "set_localPosition", {&at});
    il::call(t, "set_localRotation", {turn});
    return true;
}

static void hide(Object* component, const char* node) {
    Object* t = weapons::nodeOf(component, node);
    Object* filter = il::alive(t) ? il::call(t, "GetComponent", {il::typeOf(unity("MeshFilter"))}, "Type") : nullptr;
    if (il::alive(filter)) il::call(filter, "set_sharedMesh", {nullptr});
}

static bool mount(const Seat& seat, const Look& look, Object* component) {
    Object* node = weapons::nodeOf(component, seat.node);
    if (!il::alive(node)) return logf("attach: %s has no %s", seat.gun, seat.node), false;
    Placed spot = placedOn(seat.node, seat.at, seat.roll);
    std::string mesh = look.mesh;
    bool ok = hang(node, seat.node, "leet part " + mesh, models::mesh(folderOf(mesh) + mesh + ".mesh"), lookFor(mesh), spot);
    std::string rest = seat.rest;
    if (!rest.empty()) ok &= hang(node, seat.node, "leet part " + rest, models::mesh(folderOf(rest) + rest + ".mesh"), lookFor(rest), spot);
    if (mesh == "reflex" || mesh == "reddot" || mesh == "holo") ok &= hang(node, seat.node, "leet part glow", models::mesh(file("glow_" + mesh + ".mesh")), glow(6), spot);
    if (ok)
        for (const char* gone : seat.hides) hide(component, gone);
    return ok;
}

static void moveMuzzle(Object* component, float ahead, float flash) {
    Object* root = transformOf(component);
    Vec3 delta{0, 0, ahead};
    delta = il::value(il::call(root, "TransformVector", {&delta}), delta);
    for (const char* name : {"MuzzlePoint", "Muzzle Flash", "Smoke Particles"}) {
        Object* t = weapons::nodeOf(component, name);
        if (!il::alive(t)) continue;
        Vec3 at = il::value(il::call(t, "get_position"), Vec3{}) + delta;
        il::call(t, "set_position", {&at});
        if (std::string(name) != "Muzzle Flash" || flash == 1) continue;
        Vec3 size = il::value(il::call(t, "get_localScale"), Vec3{1, 1, 1}) * flash;
        il::call(t, "set_localScale", {&size});
    }
}

static void quiet(Object* gun, float noise) {
    Object* sound = il::get<Object*>(gun, "FireSound", nullptr);
    if (noise == 1 || !il::alive(sound)) return;
    float loud = il::get<float>(sound, "_volumeMultiplier", 1.f), pitch = il::get<float>(sound, "_pitchMultiplier", 1.f);
    il::write(sound, "_volumeMultiplier", std::min(loud * (noise < 1 ? 0.35f : 1.12f), 1.5f));
    if (noise < 1) il::write(sound, "_pitchMultiplier", pitch * 1.18f);
}

static Numbers numbersOf(Object* gun, const std::string& id) {
    Numbers n;
    n.magazine = il::get<int>(gun, "MagazineSize", 0);
    n.damage = il::get<float>(gun, "Damage", 0), n.range = il::get<float>(gun, "Range", 0);
    n.minSpread = il::get<float>(gun, "MinSpread", 0), n.maxSpread = il::get<float>(gun, "MaxSpread", 0);
    n.aimTime = il::get<float>(gun, "AimDuration", 0.1f), n.reload = il::get<float>(gun, "ReloadStartTime", 0);
    n.feel = gunplay::profileOf(id);
    return n;
}

static int setNumbers(Object* gun, const Build& b) {
    Effect e = sum(b);
    Numbers n = with(numbersOf(gun, b.gun), e);
    il::write(gun, "MagazineSize", n.magazine);
    il::write(gun, "Damage", n.damage), il::write(gun, "Range", n.range);
    il::write(gun, "MinSpread", n.minSpread), il::write(gun, "MaxSpread", n.maxSpread);
    il::write(gun, "AimDuration", n.aimTime), il::write(gun, "ReloadStartTime", n.reload);
    gunplay::setProfile(write(b), n.feel);
    quiet(gun, e.noise);
    return n.magazine;
}

static float muzzleOf(const std::string& gun) {
    const weapons::Spec* s = weapons::specOf(gun);
    return s ? s->gun.muzzleForward : gun == "revolver" ? 0.1205f : gun == "pumpshotgun" ? 0.346f : 0.1095f;
}

static Object* coated(Object* bare, const Layer& layer) {
    static std::map<std::string, il::Held> made;
    char key[128];
    snprintf(key, sizeof key, "%p %.3f %.3f %.3f %.3f %d", il::nativePtr(bare), layer.r, layer.g, layer.b, layer.smooth, layer.paint);
    il::Held& known = made[key];
    if (il::alive(known.object)) return known.object;
    Object* copy = il::create(unity("Material"));
    bool ok = false;
    il::call(copy, ".ctor", {bare}, "Material", &ok);
    if (!ok) return bare;
    float color[4] = {layer.r, layer.g, layer.b, 1}, metal = 0, smooth = layer.smooth;
    il::call(copy, "SetColor", {il::str("_BaseColor"), color}, "String,Color");
    il::call(copy, "SetFloat", {il::str("_Smoothness"), &smooth}, "String,Single");
    if (layer.paint) {
        il::call(copy, "SetFloat", {il::str("_Metallic"), &metal}, "String,Single");
        il::call(copy, "DisableKeyword", {il::str("_METALLICSPECGLOSSMAP")});
    }
    models::keep(copy);
    known.set(copy);
    return copy;
}

static bool setMaterials(Object* renderer, const std::vector<Object*>& materials) {
    Object* list = il::newArray(unity("Material"), materials.size());
    if (!list) return false;
    for (size_t i = 0; i < materials.size(); i++) ((Object**)((char*)list + 0x20))[i] = materials[i];
    il::call(renderer, "set_sharedMaterials", {list});
    return true;
}

static Object* partOn(Object* t, const char* type) {
    Object* found = il::alive(t) ? il::call(t, "GetComponent", {il::typeOf(unity(type))}, "Type") : nullptr;
    return il::alive(found) ? found : nullptr;
}

static bool coatOurs(const weapons::Spec& spec, const Skin& skin, const Coat& coat, Object* component) {
    bool any = false;
    for (auto& p : spec.parts) {
        Object* t = weapons::nodeOf(component, std::string("leet ") + p.mesh);
        Object *filter = partOn(t, "MeshFilter"), *renderer = partOn(t, "MeshRenderer");
        Object* bare = renderer ? il::call(renderer, "get_sharedMaterial") : nullptr;
        Object* mesh = filter && il::alive(il::call(filter, "get_sharedMesh")) ? models::mesh(file(std::string("finish/") + skin.folder + "/" + p.mesh + ".mesh")) : nullptr;
        if (!mesh || !il::alive(bare)) continue;
        Object* metal = coat.metal.on ? coated(bare, over(coat.metal, skin.metal)) : bare;
        Object* furniture = coat.furniture.on ? coated(bare, over(coat.furniture, skin.furniture)) : bare;
        if (setMaterials(renderer, {metal, furniture, bare})) il::call(filter, "set_sharedMesh", {mesh}), any = true;
    }
    return any;
}

static bool coatVanilla(const Coat& coat, Object* component) {
    bool any = false;
    std::set<std::string> skip{"45 Bulet"};
    if (!coat.furniture.on) skip.insert("Grip");
    for (Object* r : weapons::partsOf(component, "MeshRenderer")) {
        std::string name = il::text(il::call(r, "get_name"));
        if (skip.count(name) || !name.rfind("leet ", 0) || name.find("Flash") != std::string::npos) continue;
        Object* bare = il::call(r, "get_sharedMaterial");
        const Layer& l = coat.metal;
        Object* look = il::alive(bare) ? models::material(bare, "", l.r, l.g, l.b, l.paint ? 0 : 0.9f, l.paint ? l.smooth : l.smooth * 0.55f) : nullptr;
        any |= look && setMaterials(r, {look});
    }
    return any;
}

static bool finish(const Build& b, Object* component) {
    const Coat* coat = coatOf(b.has[Finish]);
    const Skin* skin = skinOf(b.gun);
    if (!coat || !skin) return true;
    const weapons::Spec* spec = weapons::specOf(b.gun);
    bool ok = spec ? coatOurs(*spec, *skin, *coat, component) : coatVanilla(*coat, component);
    if (!ok) logf("attach: finish on %s failed", b.gun.c_str());
    return ok;
}

static bool dress(const Build& b, Object* component, bool held) {
    bool ok = finish(b, component);
    for (const Part* p : partsIn(b)) {
        if (p->slot == Finish) continue;
        const Seat* seat = seatOf(b.gun, p->slot);
        const Look* look = seat ? lookOf(*seat, p->letter) : nullptr;
        ok &= look && mount(*seat, *look, component);
    }
    const Seat* front = held && b.has[Muzzle] != '0' ? seatOf(b.gun, Muzzle) : nullptr;
    const Look* tip = front ? lookOf(*front, b.has[Muzzle]) : nullptr;
    if (tip) moveMuzzle(component, front->at[2] + tip->up - muzzleOf(b.gun), tip->letter == 's' ? 0.15f : 1);
    return ok;
}

static std::string aboutOf(Object* bare, const Build& b) {
    std::string text = il::text(il::call(bare, "get_Description")), list;
    for (const Part* p : partsIn(b)) list += (list.empty() ? "" : ", ") + std::string(p->name);
    return text + (text.empty() ? "" : " ") + "Fitted: " + list + ".";
}

static bool make(const std::string& id) {
    Build b = read(id);
    Object* bare = weapons::findDefinition(b.gun);
    if (!bare) return false;
    weapons::shape(b.gun);
    Object* def = il::callStatic(unity("Object"), "Instantiate", {bare}, "Object");
    if (!il::alive(def)) return false;
    guns[id].definition.set(def);
    models::keep(def);
    il::call(def, "set_name", {il::str(id)});
    il::setRef(def, "_id", il::str(id));
    float price = il::get<float>(bare, "BasePurchasePrice", 0);
    auto fittedParts = partsIn(b);
    for (const Part* p : fittedParts) price += p->price * (p->slot == Finish ? 0.5f : 1);
    il::write(def, "BasePurchasePrice", price);
    Object* held = character::clonePrefab(il::get<Object*>(bare, "Equippable", nullptr), id + " held");
    Object* stored = character::clonePrefab(il::get<Object*>(bare, "StoredItem", nullptr), id + " stored");
    bool heldOk = held && dress(b, held, true), storedOk = stored && dress(b, stored, false);
    if (held) il::setRef(def, "Equippable", held), il::write(def, "DefaultValue", setNumbers(held, b));
    if (stored) il::setRef(def, "StoredItem", stored);
    std::string name = il::text(il::call(bare, "get_Name")) + " (" + std::to_string(fittedParts.size()) + (fittedParts.size() == 1 ? " change)" : " changes)");
    weapons::addCustom(id, donorFor(id), name, aboutOf(bare, b), def);
    logf("attach: made %s, held %s, stored %s", id.c_str(), heldOk ? "ok" : "failed", storedOk ? "ok" : "failed");
    return held != nullptr;
}

bool ready(const std::string& id) {
    static bool busy;
    if (busy || !fitted(id) || failed.count(id)) return false;
    busy = true;
    auto it = guns.find(id);
    bool ok = (it != guns.end() && il::alive(it->second.definition.object)) || make(id);
    ok = ok && weapons::registerItem(id, guns[id].definition.object);
    if (!ok && weapons::findDefinition(read(id).gun)) failed.insert(id), logf("attach: %s could not be made", id.c_str());
    busy = false;
    return ok;
}

const char* donorFor(const std::string& id) {
    if (!fitted(id)) return nullptr;
    std::string gun = gunOf(id);
    if (const weapons::Spec* s = weapons::specOf(gun)) return s->donor;
    for (const char* plain : {"m1911", "goldenm1911", "revolver", "pumpshotgun"})
        if (gun == plain) return plain;
    return nullptr;
}

using GetFn = Object* (*)(Object*, Object*, bool, Method*);
static GetFn originalGet;

static bool marked(Object* text) {
    if (!text) return false;
    int size = *(int*)((char*)text + 0x10);
    auto* letters = (const char16_t*)((char*)text + 0x14);
    return size > SlotCount + 1 && letters[size - SlotCount - 1] == u'~';
}

static Object* onGet(Object* self, Object* id, bool warn, Method* method) {
    if (!marked(id)) return originalGet(self, id, warn, method);
    Object* found = originalGet(self, id, false, method);
    if (il::alive(found) || !ready(il::text(id))) return found;
    return originalGet(self, id, warn, method);
}

void hookItems() {
    static bool tried;
    if (tried) return;
    tried = true;
    bool ok = il::detour(il::code(il::method(il::cls("ScheduleOne", "Registry"), "_GetItem", 2)), (void*)onGet, (void**)&originalGet);
    logf("attach: item hook %s", ok ? "ok" : "failed, guns with parts do not come back after loading");
}

static void lay(Object* held) {
    Vec3 at{0.115f, -0.115f, 0.24f}, turn{0, 62, 0}, size{0.75f, 0.75f, 0.75f};
    il::write(held, "localPosition", at), il::write(held, "localEulerAngles", turn), il::write(held, "localScale", size);
}

struct Single {
    std::string id, name, about, file, icon;
    const char *look, *donor;
    float price, resell;
    int stack, rounds;
};

static Single singleOf(const Part& p) {
    std::string folder = p.slot == Sight ? "sights/" : "hardware/";
    return {p.id, p.name, p.about, folder + "item_" + p.icon + ".mesh", folder + "icon_" + p.icon + ".png", p.slot == Sight ? "reddot" : "laser", "chateaulapeepee", p.price, 0.5f, partStack, 0};
}

static Single singleOf(const Box& b) {
    std::string icon = b.icon;
    return {b.id, b.name, b.about, "ammo/item_" + icon + ".mesh", "ammo/icon_" + icon + ".png", "ammo", b.ammo, b.price, 0, 1, b.rounds};
}

static bool dressSingle(const Single& s, Object* component) {
    bool yes = true, no = false;
    Object* object = objectOf(component);
    if (!object) return false;
    auto filters = il::array(il::call(object, "GetComponentsInternal", {il::typeOf(unity("MeshFilter")), &yes, &yes, &yes, &no, nullptr}));
    Object *mesh = models::mesh(file(s.file)), *look = lookFor(s.look);
    if (filters.empty() || !mesh || !look) return false;
    int layer = il::value(il::call(objectOf(filters[0]), "get_layer"), 0);
    if (!models::attach(transformOf(component), "leet part", mesh, {look}, layer)) return false;
    for (Object* f : filters) il::call(f, "set_sharedMesh", {nullptr});
    return true;
}

static void lockLike(Object* def, Object* ammo) {
    struct Rank { int rank, tier; };
    il::write(def, "RequiresLevelToPurchase", il::get<bool>(ammo, "RequiresLevelToPurchase", false));
    il::write(def, "RequiredRank", il::get<Rank>(ammo, "RequiredRank", Rank{0, 0}));
}

static bool makeSingle(const Single& s) {
    Object *number = weapons::findDefinition("m1911mag"), *bottle = weapons::findDefinition("chateaulapeepee"), *ammo = s.rounds ? weapons::findDefinition(s.donor) : nullptr;
    Object* def = number && bottle && (ammo || !s.rounds) ? il::callStatic(unity("Object"), "Instantiate", {s.rounds ? number : bottle}, "Object") : nullptr;
    if (!il::alive(def)) return false;
    singles[s.id].definition.set(def);
    models::keep(def);
    il::call(def, "set_name", {il::str(s.id)});
    il::setRef(def, "_id", il::str(s.id));
    il::write(def, "BasePurchasePrice", s.price);
    il::write(def, "ResellMultiplier", s.resell);
    il::write(def, "StackLimit", s.stack);
    il::write(def, "Category", il::get<int>(number, "Category", 3));
    il::write(def, "RequiresLevelToPurchase", false);
    il::write(def, "CombatUtility", 0.f);
    if (s.rounds) il::write(def, "DefaultValue", s.rounds), lockLike(def, ammo);
    il::setRef(def, "ShopCategories", il::get<Object*>(number, "ShopCategories", nullptr));
    Object* held = character::clonePrefab(il::get<Object*>(bottle, "Equippable", nullptr), s.id + " held");
    Object* stored = character::clonePrefab(il::get<Object*>(bottle, "StoredItem", nullptr), s.id + " stored");
    bool heldOk = held && dressSingle(s, held), storedOk = stored && dressSingle(s, stored);
    if (held) lay(held), il::setRef(def, "Equippable", held);
    if (stored) il::setRef(def, "StoredItem", stored);
    Object* small = il::get<Object*>(number, "Equippable", nullptr);
    if (held) il::setRef(held, "AvatarEquippable", small ? il::get<Object*>(small, "AvatarEquippable", nullptr) : nullptr);
    if (Object* icon = models::sprite(file(s.icon))) il::setRef(def, "_icon", icon);
    weapons::addCustom(s.id, s.donor, s.name, s.about, def);
    logf("attach: item %s, held %s, stored %s", s.id.c_str(), heldOk ? "ok" : "failed", storedOk ? "ok" : "failed");
    return held && stored;
}

static Object* singleFor(const std::string& id) {
    auto it = singles.find(id);
    return it != singles.end() && il::alive(it->second.definition.object) ? it->second.definition.object : nullptr;
}

static bool registerSingle(const Single& s) {
    static std::set<std::string> broken;
    if (broken.count(s.id) || weapons::findDefinition(s.id)) return false;
    if (!singleFor(s.id) && !makeSingle(s)) broken.insert(s.id);
    if (Object* def = singleFor(s.id)) weapons::registerItem(s.id, def);
    return true;
}

void registerParts() {
    for (const char* base : {"m1911", "m1911mag", "chateaulapeepee", "revolvercylinder", "shotgunshell"})
        if (!weapons::findDefinition(base)) return;
    for (auto& p : parts())
        if (p.slot != Finish && registerSingle(singleOf(p))) return;
    for (auto& b : boxes())
        if (registerSingle(singleOf(b))) return;
}

static Object* itemIn(Object* slot) { return slot ? il::call(slot, "get_ItemInstance") : nullptr; }

std::vector<Stack> stacksIn(const std::vector<Object*>& slots) {
    std::vector<Stack> found;
    for (Object* slot : slots) {
        Stack s;
        if (Object* item = itemIn(slot)) s = {weapons::idOf(item), il::value(il::call(item, "get_Quantity"), 1), il::get<int>(item, "Value", 0), false};
        for (const char* lock : {"get_IsLocked", "get_IsAddLocked", "get_IsRemovalLocked"}) s.locked |= il::value(il::call(slot, lock), true);
        found.push_back(s);
    }
    return found;
}

static bool put(Object* slot, const Stack& s) {
    bool internal = false, ok = false;
    if (s.id.empty()) return il::call(slot, "ClearStoredInstance", {&internal}, nullptr, &ok), ok && !itemIn(slot);
    Object* def = weapons::findDefinition(s.id);
    int count = s.count;
    Object* item = def ? il::call(def, "GetDefaultInstance", {&count}) : nullptr;
    if (!item) return false;
    if (s.value >= 0 && il::offset(il::classOf(item), "Value") > 0) il::write(item, "Value", s.value);
    il::call(slot, "SetStoredItem", {item, &internal}, nullptr, &ok);
    return ok && weapons::idOf(itemIn(slot)) == s.id;
}

static void undo(Object* slot, Object* old) {
    bool internal = false;
    if (old) il::call(slot, "SetStoredItem", {old, &internal});
    else il::call(slot, "ClearStoredInstance", {&internal});
}

bool apply(const std::vector<Object*>& slots, const Plan& plan) {
    std::vector<il::Held> old(plan.changes.size());
    for (size_t i = 0; i < old.size(); i++) old[i].set(itemIn(slots[plan.changes[i].slot]));
    size_t done = 0;
    while (done < old.size() && put(slots[plan.changes[done].slot], plan.changes[done].to)) done++;
    bool ok = done == old.size();
    for (size_t i = 0; !ok && i <= done; i++) undo(slots[plan.changes[i].slot], old[i].object);
    for (auto& h : old) h.set(nullptr);
    logf("attach: changed %d slots, %s", (int)plan.changes.size(), ok ? "ok" : "failed and put back");
    return ok;
}

GunRules rulesOf(const std::string& id) {
    GunRules r;
    Object* gun = il::get<Object*>(weapons::findDefinition(id), "Equippable", nullptr);
    if (!il::alive(gun)) return r;
    r.rounds = il::get<int>(gun, "MagazineSize", 0);
    Object* spare = il::get<Object*>(gun, "Magazine", nullptr);
    if (il::alive(spare)) r.spareId = il::text(il::call(spare, "get_ID")), r.spareRounds = il::get<int>(spare, "DefaultValue", 0);
    return r;
}

Numbers bareNumbers(const std::string& gun) { return numbersOf(il::get<Object*>(weapons::findDefinition(gun), "Equippable", nullptr), gun); }
}
