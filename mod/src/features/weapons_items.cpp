#include "game.hpp"
#include "gunpose_math.hpp"
#include "il2cpp.hpp"
#include "models.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <cmath>
#include <map>

namespace weapons {
const std::vector<Spec>& specs() {
    static const std::vector<Spec> all = {
        {"leet_smg", "Compact SMG", "Small, quick and wild. Empties 20 rounds in under two seconds. Uses M1911 magazines.", "m1911", "guns/smg", Pistol, 4500,
         {{"body", "1911"}, {"stock", "1911"}, {"slide", "Slide"}, {"mag", "Magazine"}},
         {20, 0.085f, 19, 90, 1.4f, 5, 15, 25, 1.9f, 1, true, 0.0575f, 0.187f, {true, 0.55f, 0.4f, 0.5f, 0.02f, 1.2f, 0.16f, 0.9f, 1}}, {}, "pistol",
         {{true, {0, 0.079f, 0.02f}}, {true, {0, 0.0575f, 0.187f}}, {}, {true, {0, 0.028f, 0.055f}}, {true, {0, 0.06f, -0.095f}}}},
        {"leet_heavy_pistol", "Heavy Pistol", "Hits harder than the M1911 but kicks more and fires slower. Uses M1911 magazines.", "m1911", "guns/heavy", Pistol, 4000,
         {{"body", "1911"}, {"slide", "Slide"}},
         {8, 0.55f, 85, 230, 1.75f, 4.5f, 14, 35, 1.8f, 1, true, 0.048f, 0.101f, {false, 2.4f, 0.6f, 0.55f, 0.06f, 5, 0.4f, 1, 1.1f}}, {}, "pistol",
         {{true, {0, 0.06f, -0.04f}}, {true, {0, 0.048f, 0.101f}}, {}, {true, {0, -0.066f, -0.085f}}, {}}},
        {"leet_rifle", "Assault Rifle", "Automatic rifle with 30 rounds. Steady when aimed, poor from the hip. Uses M1911 magazines.", "pumpshotgun", "guns/rifle", LongGun, 11000,
         {{"body", "shotty"}, {"bolt", "shotty"}, {"mag", "shotty"}, {"stock", "shotty"}, {"sight", "shotty"}},
         {30, 0.12f, 30, 140, 1.5f, 3, 17, 60, 2.6f, 1, true, 0.0076f, 0.363f, {true, 0.8f, 0.35f, 0.5f, 0.03f, 1.8f, 0.24f, 1.2f, 1.3f}}, {}, "rifle",
         {{true, {0, 0.033f, -0.12f}}, {true, {0, 0.0076f, 0.363f}}, {true, {0, -0.02f, 0.09f}}, {true, {0, -0.025f, -0.102f}}, {true, {0, -0.005f, -0.227f}}}},
        {"leet_marksman", "Marksman Rifle", "Bolt action with a short scope. One careful shot at a time. Uses M1911 magazines.", "pumpshotgun", "guns/marksman", LongGun, 9000,
         {{"body", "shotty"}, {"bolt", "shotty"}, {"sight", "shotty"}},
         {5, 1.35f, 125, 300, 2, 0.4f, 20, 150, 2.9f, 1, true, 0.027f, 0.5915f, {false, 3.4f, 0.5f, 0.5f, 0.09f, 6, 0.55f, 1.5f, 2.4f, 0.0299f}}, {}, "sniper",
         {{true, {0, 0.0412f, -0.13f}}, {true, {0, 0.027f, 0.5915f}}, {true, {0, -0.012f, 0.12f}}, {}, {}}},
        {"leet_double", "Sawn-off Shotgun", "Two barrels, two shells, very short range. Uses shotgun shells.", "pumpshotgun", "guns/double", LongGun, 3500,
         {{"body", "shotty"}, {"stock", "shotty"}, {"sight", "shotty"}},
         {2, 0.28f, 24, 170, 1.3f, 19, 25, 18, 0, 9, false, 0.041f, 0.217f, {false, 4.2f, 0.9f, 0.6f, 0.1f, 8, 0.7f, 1.1f, 1}}, {}, "shell",
         {{true, {0, 0.053f, -0.09f}}, {}, {}, {}, {true, {0, 0.027f, -0.2065f}}}},
        {"leet_compact", "Compact Pistol", "Light and quick to fire, with 12 rounds and little recoil. Weak past close range. Uses M1911 magazines.", "m1911", "guns/compact", Pistol, 3200,
         {{"body", "1911"}, {"slide", "Slide"}, {"sight", "Slide"}, {"mag", "Magazine"}, {"muzzle", "1911"}},
         {12, 0.17f, 38, 110, 1.6f, 3.5f, 12, 30, 1.5f, 1, true, 0.05f, 0.0828f, {false, 1.1f, 0.45f, 0.75f, 0.035f, 2.6f, 0.2f, 0.8f, 1.1f, 0.0165f}}, {}, "pistol",
         {{true, {0, 0.0614f, -0.0445f}}, {true, {0, 0.05f, 0.0828f}}, {true, {0, 0.0214f, 0.04f}}, {true, {0, 0.021f, -0.066f}}, {}}},
        {"leet_carbine", "Tactical Carbine", "Fast and very steady, with a red dot sight. Each hit is lighter than the assault rifle. Uses M1911 magazines.", "pumpshotgun", "guns/carbine", LongGun, 14500,
         {{"body", "shotty"}, {"bolt", "shotty"}, {"mag", "shotty"}, {"stock", "shotty"}, {"sight", "shotty"}, {"muzzle", "shotty"}},
         {30, 0.085f, 23, 110, 1.6f, 1.8f, 13, 75, 2.2f, 1, true, 0.02f, 0.373f, {true, 0.5f, 0.22f, 0.65f, 0.018f, 1.1f, 0.16f, 1, 1.5f, 0.053f}}, {}, "rifle",
         {{true, {0, 0.0464f, -0.113f}}, {true, {0, 0.02f, 0.327f}}, {true, {0, -0.0004f, 0.155f}}, {true, {0, -0.032f, -0.0795f}}, {true, {0, 0.02f, -0.2536f}}}},
        {"leet_tactical", "Tactical Shotgun", "Pump action with 7 shells and a tighter spread than the sawn-off. Uses shotgun shells.", "pumpshotgun", "guns/tactical", LongGun, 9500,
         {{"body", "shotty"}, {"bolt", "shotty"}, {"stock", "shotty"}, {"sight", "shotty"}, {"muzzle", "shotty"}, {"shells", "shotty"}},
         {7, 0.95f, 27, 220, 1.4f, 7, 13, 32, 0, 8, false, 0.028f, 0.4644f, {false, 3.8f, 0.7f, 0.55f, 0.095f, 7, 0.6f, 1.3f, 1.2f, 0.0364f}}, {}, "shell",
         {{true, {0, 0.0514f, -0.109f}}, {true, {0, 0.028f, 0.411f}}, {true, {-0.0224f, 0, 0.396f}, {0, 0, 90}}, {}, {true, {0, 0.006f, -0.219f}}}},
        {"leet_sniper", "Sniper Rifle", "Heavy bolt action with a strong scope. Very accurate, very slow, and useless from the hip. Uses M1911 magazines.", "pumpshotgun", "guns/sniper", LongGun, 19500,
         {{"body", "shotty"}, {"bolt", "shotty"}, {"mag", "shotty"}, {"stock", "shotty"}, {"sight", "shotty"}, {"muzzle", "shotty"}, {"bipod", "shotty"}},
         {5, 1.75f, 210, 420, 2.2f, 0.1f, 26, 250, 3.3f, 1, true, 0.018f, 0.667f, {false, 5, 0.6f, 0.4f, 0.12f, 8, 0.75f, 2, 4, 0.062f}}, {}, "sniper",
         {{true, {0, 0.0416f, -0.073f}}, {true, {0, 0.018f, 0.603f}}, {true, {0, -0.0214f, 0.279f}}, {true, {0, -0.029f, -0.088f}}, {true, {0, 0.016f, -0.257f}}}},
        {"leet_bullpup", "Bullpup SMG", "Short outside, long inside. 32 rounds, easy to hold on target, slower than the compact SMG. Uses M1911 magazines.", "m1911", "guns/bullpup", Pistol, 7000,
         {{"body", "1911"}, {"stock", "1911"}, {"sight", "1911"}, {"slide", "Slide"}, {"mag", "Magazine"}},
         {32, 0.105f, 24, 100, 1.5f, 2.8f, 12, 40, 2.3f, 1, true, 0.045f, 0.1023f, {true, 0.42f, 0.25f, 0.6f, 0.018f, 1, 0.13f, 1.1f, 1.7f, 0.05316f}}, {}, "pistol",
         {{true, {0, 0.063f, -0.014f}}, {true, {0, 0.045f, 0.1023f}}, {}, {true, {0, -0.025f, -0.1476f}}, {true, {0, 0.049f, -0.331f}}}},
        {"leet_snub", "Snub Revolver", "Small six-shot revolver. Hits hard for its size, but only close up. Uses revolver cylinders.", "revolver", "guns/snub", Revolver, 1600,
         {{"body", "Revolver"}, {"sight", "Revolver"}, {"flip", "Flip"}, {"cylinder", "RevolverCylinder"}, {"hammer", "Hammer"}, {"trigger", "Trigger"},
          {"round0", "45 Bullet 5"}, {"round1", "45 Bullet 4"}, {"round2", "45 Bullet 3"}, {"round3", "45 Bullet 2"}, {"round4", "45 Bullet 1"}, {"round5", "45 Bullet"}},
         {6, 0.32f, 62, 180, 1.7f, 5.5f, 15, 18, 0, 1, false, 0.0562f, 0.0804f, {false, 2.8f, 0.8f, 0.5f, 0.05f, 6, 0.35f, 0.7f, 1, 0.0195f}}, {}, "revolver"},
        {"leet_lmg", "Light Machine Gun", "Belt fed, 100 rounds. Best in short bursts from behind cover. Heavy and slow to reload. Uses M1911 magazines.", "pumpshotgun", "guns/lmg", LongGun, 24000,
         {{"body", "shotty"}, {"bolt", "shotty"}, {"mag", "shotty"}, {"stock", "shotty"}, {"sight", "shotty"}, {"muzzle", "shotty"}, {"bipod", "shotty"}},
         {100, 0.092f, 29, 150, 1.4f, 5, 20, 70, 4.8f, 1, true, 0.02f, 0.549f, {true, 0.72f, 0.5f, 0.4f, 0.028f, 1.6f, 0.3f, 1.9f, 1.3f, 0.06f}}, {}, "rifle",
         {{true, {0, 0.0664f, -0.033f}}, {true, {0, 0.02f, 0.491f}}, {true, {0, -0.0384f, 0.182f}}, {true, {0, -0.032f, -0.043f}}, {true, {0, 0.01f, -0.231f}}}},
        {"leet_lever", "Lever Action Rifle", "Old hunting rifle with 8 rounds. Quicker between shots than a bolt action. Uses M1911 magazines.", "pumpshotgun", "guns/lever", LongGun, 5500,
         {{"body", "shotty"}, {"bolt", "shotty"}, {"lever", "shotty"}, {"hammer", "shotty"}, {"stock", "shotty"}, {"sight", "shotty"}},
         {8, 1, 78, 240, 1.8f, 1.6f, 15, 80, 2.8f, 1, true, 0.022f, 0.475f, {false, 2.4f, 0.4f, 0.5f, 0.07f, 5, 0.4f, 1.2f, 1.4f, 0.0246f}, -0.014f, -0.127f}, {}, "rifle",
         {{true, {0, 0.038f, -0.111f}}, {true, {0, 0.022f, 0.475f}}, {}, {}, {true, {0, 0.004f, -0.231f}}}},
        {"leet_crowbar", "Crowbar", "Steel bar. Quicker than a bat, a little weaker.", "baseballbat", "tools/crowbar", Bat, 80,
         {{"body", "baseball bat"}}, {}, {1.4f, 0.22f, 30, 48, 65, 130, 0.38f, 0.62f, 7, 15}},
        {"leet_sledgehammer", "Sledgehammer", "Slow and tiring, but nothing hits harder.", "baseballbat", "tools/sledgehammer", Bat, 400,
         {{"body", "baseball bat"}}, {}, {1.6f, 0.28f, 50, 105, 150, 320, 0.9f, 1.35f, 18, 38}},
        {"leet_wrench", "Pipe Wrench", "Heavy plumbing tool with a short reach.", "baseballbat", "tools/wrench", Bat, 60,
         {{"body", "baseball bat"}}, {}, {1.2f, 0.2f, 32, 52, 70, 140, 0.45f, 0.7f, 8, 17}},
        {"leet_hatchet", "Hatchet", "Short axe. Hits hard for its size.", "machete", "tools/hatchet", Blade, 180,
         {{"body", "Machete_LOD0"}}, {}, {1.25f, 0.2f, 45, 72, 55, 110, 0.5f, 0.75f, 9, 18}},
        {"leet_knife", "Pocket Knife", "Fast and light. You have to get close.", "machete", "tools/knife", Blade, 90,
         {{"body", "Machete_LOD0"}}, {}, {1, 0.15f, 26, 40, 15, 35, 0.22f, 0.36f, 4, 8}},
        {"leet_katana", "Katana", "Long, sharp and quick. Keep some distance and strike first.", "machete", "tools/katana", Blade, 1800,
         {{"body", "Machete_LOD0"}}, {}, {1.6f, 0.22f, 60, 95, 40, 90, 0.42f, 0.65f, 8, 17}},
        {"leet_baton", "Steel Baton", "Folding baton. Very quick, and light on stamina.", "machete", "tools/baton", Blade, 120,
         {{"body", "Machete_LOD0"}}, {}, {1.3f, 0.2f, 28, 42, 60, 120, 0.3f, 0.5f, 5, 11}},
        {"leet_hammer", "Claw Hammer", "Cheap and small, with a hard hit up close.", "machete", "tools/hammer", Blade, 40,
         {{"body", "Machete_LOD0"}}, {}, {1.1f, 0.18f, 34, 56, 60, 125, 0.42f, 0.66f, 8, 16}},
        {"leet_fireaxe", "Fire Axe", "Two-handed axe. Slow, with a long reach and a deep cut.", "baseballbat", "tools/fireaxe", Bat, 350,
         {{"body", "baseball bat"}}, {}, {1.6f, 0.26f, 55, 100, 110, 230, 0.75f, 1.15f, 15, 32}},
        {"leet_shovel", "Shovel", "The longest reach of all the tools. Knocks people back.", "baseballbat", "tools/shovel", Bat, 70,
         {{"body", "baseball bat"}}, {}, {1.75f, 0.3f, 38, 66, 110, 220, 0.7f, 1.05f, 13, 27}},
    };
    return all;
}

const Spec* specOf(const std::string& id) {
    for (auto& s : specs())
        if (id == s.id) return &s;
    return nullptr;
}

struct Custom { std::string donor, name, about; void* native = nullptr; };
static std::map<std::string, Custom> customs;

void addCustom(const std::string& id, const std::string& donor, const std::string& name, const std::string& about, Object* def) { customs[id] = {donor, name, about, il::nativePtr(def)}; }

static std::map<void*, std::string> abouts;
void setAbout(Object* def, const std::string& about) { def ? void(abouts[il::nativePtr(def)] = about) : abouts.clear(); }

const char* donorOf(const std::string& id) {
    if (const Spec* s = specOf(id)) return s->donor;
    auto it = customs.find(id);
    return it == customs.end() ? nullptr : it->second.donor.c_str();
}

static const Custom* customOf(Object* def) {
    void* native = il::nativePtr(def);
    for (auto& [id, c] : customs)
        if (native && c.native == native) return &c;
    return nullptr;
}

struct Made {
    il::Held definition;
    Object *equippable = nullptr, *stored = nullptr;
    void* native = nullptr;
    bool shaped = false;
};
static std::map<std::string, Made> made;
static il::Held shelf;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }
static Object* objectOf(Object* o) { return il::alive(o) ? il::call(o, "get_gameObject") : nullptr; }
static std::string nameOf(Object* o) { return il::alive(o) ? il::text(il::call(o, "get_name")) : ""; }
static Object* registry() { return il::singleton(il::cls("ScheduleOne", "Registry")); }

Object* findDefinition(const std::string& id) {
    bool warn = false;
    Object* found = registry() ? il::call(registry(), "_GetItem", {il::str(id), &warn}) : nullptr;
    return il::alive(found) ? found : nullptr;
}

Object* definition(const std::string& id) {
    auto it = made.find(id);
    return it != made.end() && il::alive(it->second.definition.object) ? it->second.definition.object : nullptr;
}

static Object* shelfTransform() {
    if (il::alive(shelf.object)) return transformOf(shelf.object);
    Object* holder = il::create(unity("GameObject"));
    bool ok = false, no = false;
    il::call(holder, ".ctor", {il::str("leet weapons")}, "String", &ok);
    if (!ok) return nullptr;
    il::call(holder, "SetActive", {&no});
    il::callStatic(unity("Object"), "DontDestroyOnLoad", {holder});
    shelf.set(holder);
    return transformOf(holder);
}

static Object* copyPrefab(Object* component, const std::string& name) {
    Object *source = objectOf(component), *parent = shelfTransform();
    if (!source || !parent) return nullptr;
    Object* copy = il::callStatic(unity("Object"), "Instantiate", {source, parent}, "Object,Transform");
    if (!il::alive(copy)) return nullptr;
    il::call(copy, "set_name", {il::str(name)});
    models::keep(copy);
    Object* same = il::call(copy, "GetComponent", {il::typeOf(il::classOf(component))}, "Type");
    return il::alive(same) ? same : nullptr;
}

static void setGun(const Spec& s, Object* e) {
    const GunStats& g = s.gun;
    il::write(e, "MagazineSize", g.magazine);
    il::write(e, "FireCooldown", g.cooldown);
    il::write(e, "Damage", g.damage), il::write(e, "ImpactForce", g.impact), il::write(e, "HeadshotMultiplier", g.headshot);
    il::write(e, "MinSpread", g.minSpread), il::write(e, "MaxSpread", g.maxSpread), il::write(e, "Range", g.range);
    if (g.reload > 0) il::write(e, "ReloadStartTime", g.reload);
    if (s.shape == LongGun) {
        il::write(e, "PelletCount", g.pellets);
        il::write(e, "MustBeCocked", false), il::write(e, "AutoCockAfterReload", false);
        if (g.boxMagazine) {
            il::write(e, "ReloadType", 0);
            il::write(e, "ReloadEndTime", 0.45f);
            if (Object* magazine = findDefinition("m1911mag")) il::setRef(e, "Magazine", magazine);
        }
    }
    gunplay::setProfile(s.id, g.feel);
}

static void setMelee(const Spec& s, Object* e) {
    const MeleeStats& m = s.melee;
    il::write(e, "Range", m.range), il::write(e, "HitRadius", m.radius);
    il::write(e, "MinDamage", m.minDamage), il::write(e, "MaxDamage", m.maxDamage);
    il::write(e, "MinForce", m.minForce), il::write(e, "MaxForce", m.maxForce);
    il::write(e, "MinCooldown", m.minCooldown), il::write(e, "MaxCooldown", m.maxCooldown);
    il::write(e, "MinStaminaCost", m.minStamina), il::write(e, "MaxStaminaCost", m.maxStamina);
}

static bool make(const Spec& s) {
    Object* donor = findDefinition(s.donor);
    if (!donor) return false;
    Object* def = il::callStatic(unity("Object"), "Instantiate", {donor}, "Object");
    if (!il::alive(def)) return false;
    Made& m = made[s.id];
    m = {};
    m.definition.set(def);
    m.native = il::nativePtr(def);
    models::keep(def);
    il::call(def, "set_name", {il::str(s.id)});
    il::setRef(def, "_id", il::str(s.id));
    il::write(def, "BasePurchasePrice", s.price);
    if (s.ranged()) il::write(def, "DefaultValue", s.gun.magazine);
    m.equippable = copyPrefab(il::get<Object*>(donor, "Equippable", nullptr), std::string(s.id) + " held");
    m.stored = copyPrefab(il::get<Object*>(donor, "StoredItem", nullptr), std::string(s.id) + " stored");
    if (m.equippable) {
        il::setRef(def, "Equippable", m.equippable);
        s.ranged() ? setGun(s, m.equippable) : setMelee(s, m.equippable);
    }
    if (m.stored) il::setRef(def, "StoredItem", m.stored);
    if (Object* icon = models::sprite(std::string(s.folder) + "/icon.png")) il::setRef(def, "_icon", icon);
    logf("weapons: made %s from %s, held %s, stored %s", s.id, s.donor, m.equippable ? "ok" : "failed", m.stored ? "ok" : "failed");
    return true;
}

static void keepRegistered(Object* reg, const std::string& id) {
    Object* added = il::get<Object*>(reg, "_itemsAddedAtRuntime", nullptr);
    auto entries = il::list(added);
    for (int i = (int)entries.size() - 1; i >= 0; i--)
        if (il::text(il::get<Object*>(entries[i], "ID", nullptr)) == id) il::call(added, "RemoveAt", {&i});
}

bool registerItem(const std::string& id, Object* def) {
    Object* reg = registry();
    if (!reg || !il::alive(def)) return false;
    il::call(reg, "AddToRegistry", {def});
    keepRegistered(reg, id);
    return findDefinition(id) != nullptr;
}

void registerItems() {
    Object* reg = registry();
    if (!reg || !findDefinition("m1911") || !findDefinition("pumpshotgun")) return;
    int added = 0;
    for (auto& s : specs()) {
        if (findDefinition(s.id)) continue;
        if (!definition(s.id) && !make(s)) continue;
        added += registerItem(s.id, definition(s.id));
    }
    if (added) logf("weapons: registered %d of %d items", added, (int)specs().size());
}

static std::vector<Object*> partsOf(Object* component, const char* type) {
    bool yes = true, no = false;
    Object* object = objectOf(component);
    return object ? il::array(il::call(object, "GetComponentsInternal", {il::typeOf(unity(type)), &yes, &yes, &yes, &no, nullptr})) : std::vector<Object*>{};
}

static bool under(Object* transform, const std::string& name) {
    for (int i = 0; i < 12 && il::alive(transform); i++, transform = il::call(transform, "get_parent"))
        if (nameOf(transform) == name) return true;
    return false;
}

static Object* nodeOf(Object* component, const std::string& name) {
    Object* best = nullptr;
    for (Object* t : partsOf(component, "Transform")) {
        if (nameOf(t) != name) continue;
        if (!best) best = t;
        if (name != "Magazine" || nameOf(il::call(t, "get_parent")) != "1911") return t;
    }
    return best;
}

static Object* donorMaterial(Object* component) {
    for (Object* r : partsOf(component, "MeshRenderer")) {
        if (under(transformOf(r), "Muzzle Flash")) continue;
        Object* m = il::call(r, "get_sharedMaterial");
        if (il::alive(m) && il::value(il::call(m, "HasProperty", {il::str("_MetallicGlossMap")}, "String"), false)) return m;
    }
    return nullptr;
}

static void hideDonor(Object* component) {
    for (Object* f : partsOf(component, "MeshFilter")) {
        Object* t = transformOf(f);
        if (!under(t, "Muzzle Flash") && !under(t, "StorageFootprintTiles")) il::call(f, "set_sharedMesh", {nullptr});
    }
}

static void moveMuzzle(const Spec& s, Object* component) {
    Object* root = transformOf(component);
    Vec3 from = s.shape == Pistol ? Vec3{0, 0.0575f, 0.1095f} : s.shape == Revolver ? Vec3{0, 0.0562f, 0.1207f} : Vec3{0, 0.028f, 0.346f};
    Vec3 delta{0, s.gun.muzzleUp - from.y, s.gun.muzzleForward - from.z};
    delta = il::value(il::call(root, "TransformVector", {&delta}), delta);
    for (Object* t : partsOf(component, "Transform")) {
        std::string name = nameOf(t);
        if (name != "MuzzlePoint" && name != "Muzzle Flash" && name != "Smoke Particles") continue;
        Vec3 at = il::value(il::call(t, "get_position"), Vec3{}) + delta;
        il::call(t, "set_position", {&at});
    }
}

static bool dress(const Spec& s, Object* component, bool held) {
    Object* donor = donorMaterial(component);
    std::string folder = std::string(s.folder) + "/";
    Object* look = donor ? models::detailed(donor, folder + "base.ltex", folder + "normal.ltex", folder + "mask.ltex") : nullptr;
    if (!look) return false;
    float hideBacks = 2;
    il::call(look, "SetFloat", {il::str("_Cull"), &hideBacks}, "String,Single");
    std::vector<std::pair<Object*, Object*>> ready;
    for (auto& p : s.parts) {
        Object *node = nodeOf(component, p.node), *mesh = models::mesh(folder + p.mesh + ".mesh");
        if (!node || !mesh) return false;
        ready.push_back({node, mesh});
    }
    hideDonor(component);
    for (size_t i = 0; i < ready.size(); i++) {
        int layer = il::value(il::call(objectOf(ready[i].first), "get_layer"), 0);
        models::attach(ready[i].first, std::string("leet ") + s.parts[i].mesh, ready[i].second, {look}, layer);
    }
    if (held && s.ranged()) moveMuzzle(s, component);
    return true;
}

void buildNext() {
    for (auto& s : specs()) {
        auto it = made.find(s.id);
        if (it == made.end() || it->second.shaped) continue;
        it->second.shaped = true;
        bool held = it->second.equippable && dress(s, it->second.equippable, true);
        bool stored = it->second.stored && dress(s, it->second.stored, false);
        logf("weapons: model of %s, held %s, stored %s", s.id, held ? "ok" : "failed", stored ? "ok" : "failed");
        return;
    }
}

using TextFn = Object* (*)(Object*, Method*);
static TextFn originalName, originalAbout;

static const Spec* ours(Object* def) {
    void* native = il::nativePtr(def);
    if (!native) return nullptr;
    for (auto& [id, m] : made)
        if (m.native == native) return specOf(id);
    return nullptr;
}
static Object* onName(Object* self, Method* m) {
    const Spec* s = ours(self);
    if (const Custom* c = s ? nullptr : customOf(self)) return il::str(c->name);
    return s ? il::str(s->name) : originalName(self, m);
}
static Object* onAbout(Object* self, Method* m) {
    const Spec* s = ours(self);
    if (const Custom* c = s ? nullptr : customOf(self)) return il::str(c->about);
    if (auto it = abouts.find(il::nativePtr(self)); it != abouts.end()) return il::str(it->second);
    return s ? il::str(s->about) : originalAbout(self, m);
}

void hookNames() {
    static bool tried;
    if (tried) return;
    tried = true;
    Class* base = il::cls("ScheduleOne.Core.Items.Framework", "BaseItemDefinition");
    bool name = il::detour(il::code(il::method(base, "get_Name", 0)), (void*)onName, (void**)&originalName);
    bool about = il::detour(il::code(il::method(base, "get_Description", 0)), (void*)onAbout, (void**)&originalAbout);
    logf("weapons: name hook %s, description hook %s", name ? "ok" : "failed", about ? "ok" : "failed");
}

struct Holding {
    void* native = nullptr;
    const Spec* spec = nullptr;
    il::Held bolt, magazine, lever;
    const gunpose::Hold* hold = nullptr;
    float reload = -1, since = 9, last = 9;
    bool inserted = false;
};
static Holding now;

void forgetGun() {
    now.bolt.set(nullptr), now.magazine.set(nullptr), now.lever.set(nullptr);
    now = {};
}

static void trigger(const char* name) {
    Object* avatar = il::singleton(il::cls("ScheduleOne.PlayerScripts", "ViewmodelAvatar"));
    Object* animator = avatar ? il::get<Object*>(avatar, "Animator", nullptr) : nullptr;
    if (il::alive(animator)) il::call(animator, "SetTrigger", {il::str(name)}, "String");
}

static void place(const il::Held& part, Vec3 at) {
    if (il::alive(part.object)) il::call(part.object, "set_localPosition", {&at});
}

static void swing(const il::Held& part, float angle) {
    if (!il::alive(part.object)) return;
    float x = -now.spec->gun.hingeForward, y = now.spec->gun.hingeUp, c = std::cos(angle), s = std::sin(angle);
    Vec3 at{x - (c * x - s * y), y - (s * x + c * y), 0};
    float turn[4] = {0, 0, std::sin(angle / 2), std::cos(angle / 2)};
    il::call(part.object, "set_localPosition", {&at});
    il::call(part.object, "set_localRotation", {turn});
}

static void take(Object* gun) {
    forgetGun();
    now.native = il::nativePtr(gun);
    now.spec = specOf(idOf(il::get<Object*>(gun, "itemInstance", nullptr)));
    if (!now.spec || !now.spec->ranged()) return;
    now.hold = gunpose::holdOf(now.spec->id, now.spec->shape == LongGun);
    if (now.spec->shape == Pistol && now.hold->magazine) now.magazine.set(nodeOf(gun, "Magazine"));
    if (now.spec->shape != LongGun) return;
    now.bolt.set(nodeOf(gun, "leet bolt"));
    now.magazine.set(nodeOf(gun, "leet mag"));
    now.lever.set(nodeOf(gun, "leet lever"));
}

static void reloadStep(Object* gun, float dt) {
    bool reloading = il::get<bool>(gun, "<IsReloading>k__BackingField", false);
    if (reloading && now.reload < 0) now.reload = 0, now.inserted = false;
    if (now.reload < 0) return;
    now.reload += dt;
    if (!now.inserted && now.reload > now.spec->gun.reload * 0.4f) now.inserted = true, trigger("IncrementalReloadInsert");
    if (reloading) return;
    trigger("IncrementalReloadEnd");
    now.reload = -1;
}

static void pistolMagazine(Object* gun, float dt) {
    bool reloading = il::get<bool>(gun, "<IsReloading>k__BackingField", false);
    now.reload = reloading ? std::max(now.reload, 0.f) + dt : -1;
    if (!reloading) return;
    auto shift = gunpose::magazineShift(*now.hold, gunpose::magazineOut(now.reload, now.spec->gun.reload));
    place(now.magazine, {0, -0.0688f + shift.y, 0.0848f - shift.z});
}

void animateGun(Object* gun, float dt) {
    if (!il::alive(gun)) return now.native ? forgetGun() : void();
    if (il::nativePtr(gun) != now.native) take(gun);
    if (now.spec && now.spec->shape == Pistol && now.magazine.object) return pistolMagazine(gun, dt);
    if (!now.spec || now.spec->shape != LongGun || !(now.spec->gun.boxMagazine || now.bolt.object)) return;
    if (now.spec->gun.boxMagazine) reloadStep(gun, dt);
    float fired = il::get<float>(gun, "<TimeSinceFire>k__BackingField", 9.f), length = now.spec->gun.reload;
    float back = gunpose::boltBack(!now.spec->gun.feel.automatic, fired, now.reload, length);
    place(now.bolt, {back, 0, 0});
    swing(now.lever, back / 0.075f * -0.85f);
    auto shift = gunpose::magazineShift(*now.hold, gunpose::magazineOut(now.reload, length));
    place(now.magazine, {-shift.z, shift.y, 0});
}

struct Shop { void* native = nullptr; std::vector<il::Held> listings; };
static Shop shop;

void forgetShop() {
    for (auto& l : shop.listings) l.set(nullptr);
    shop = {};
}

static Object* armsDealer() {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.UI.Shop", "ShopInterface"), "AllShops", &all);
    for (Object* s : il::list(all))
        if (il::alive(s) && il::text(il::call(s, "get_ShopCode")) == "arms_dealer") return s;
    return nullptr;
}

Object* makeListing(Object* owner, Object* listings, Object* hiddenBy, Object* item, const char* name) {
    Object* listing = il::create(il::cls("ScheduleOne.UI.Shop", "ShopListing"));
    bool ok = false;
    il::call(listing, ".ctor", {}, nullptr, &ok);
    if (!ok || !il::alive(item)) return nullptr;
    for (const char* field : {"StockVariableName", "PurchasedQuantityVariableName", "ConditionalVisibilityVariableName"}) il::setRef(listing, field, il::str(""));
    float white[4] = {1, 1, 1, 1};
    il::setRef(listing, "name", il::str(name));
    il::setRef(listing, "Item", item);
    if (int at = il::offset(il::classOf(listing), "IconTint"); at > 0) memcpy((char*)listing + at, white, sizeof white);
    void* pinned = il::pin(listing);
    il::call(listings, "Add", {listing});
    il::call(listing, "Initialize", {owner});
    il::setRef(listing, "conditionalVisibilityVariable", hiddenBy);
    il::call(owner, "CreateListingUI", {listing}, nullptr, &ok);
    il::unpin(pinned);
    return ok ? listing : nullptr;
}

void stockShop(bool open) {
    static bool off;
    if (off) return;
    Object* dealer = armsDealer();
    if (!dealer || !il::get<bool>(dealer, "_listingUICreated", false)) return;
    if (il::nativePtr(dealer) != shop.native) {
        if (!open) return;
        forgetShop();
        shop.native = il::nativePtr(dealer);
        shop.listings.reserve(specs().size());
        Object* listings = il::get<Object*>(dealer, "Listings", nullptr);
        Object* hiddenBy = il::create(il::cls("ScheduleOne.Variables", "BoolVariable"));
        if (!listings || !hiddenBy) return;
        int added = 0;
        for (auto& s : specs())
            if (Object* listing = makeListing(dealer, listings, hiddenBy, definition(s.id), s.name)) shop.listings.emplace_back().set(listing), added++;
        off = !added;
        logf("weapons: arms dealer sells %d of %d", added, (int)specs().size());
    }
    for (auto& l : shop.listings) il::write(l.object, "ConditionalVisibility", !open);
}
}
