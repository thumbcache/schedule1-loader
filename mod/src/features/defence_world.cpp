#include "defence_gear.hpp"
#include "il2cpp.hpp"
#include "inventory_slot.hpp"
#include "npcs.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <cmath>
#include <map>

namespace defence {
struct Entrance { std::string code; il::Held door; Door place; };
struct Guard { npcs::Id id = 0; std::string code; int post = 0; bool fighting = false; Object* target = nullptr; };

static std::vector<Entrance> entrances;
static std::map<std::string, std::vector<Door>> doors;
static std::vector<Guard> guards;
static std::vector<std::string> fallen;
static std::string barred;
static bool looked;

static Class* cPlayer() { return il::cls("ScheduleOne.PlayerScripts", "Player"); }
static Vec3 spot(Object* o) { return il::value(il::call(transformOf(o), "get_position"), Vec3{}); }
static float flat(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
static bool yes(Object* o, const char* getter) { return il::value(il::call(o, getter), false); }

static std::vector<Object*> everything(Class* type) {
    std::vector<Object*> out;
    if (!type) return out;
    for (Object* o : il::array(il::callStatic(il::cls("UnityEngine", "Resources"), "FindObjectsOfTypeAll", {il::typeOf(type)}, "Type")))
        if (il::alive(o)) out.push_back(o);
    return out;
}

static std::vector<Object*> players() {
    Object* all = nullptr;
    il::getStatic(cPlayer(), "PlayerList", &all);
    std::vector<Object*> out;
    for (Object* p : il::list(all))
        if (il::alive(p)) out.push_back(p);
    return out;
}

static std::vector<Object*> owned() {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.Property", "Property"), "OwnedProperties", &all);
    std::vector<Object*> out;
    for (Object* p : il::list(all))
        if (il::alive(p) && !il::isA(p, il::cls("ScheduleOne.Property", "RV"))) out.push_back(p);
    return out;
}
static std::string codeOf(Object* property) { return il::text(il::call(property, "get_PropertyCode")); }
static std::string nameOf(Object* property) { return il::text(il::call(property, "get_PropertyName")); }
static Object* propertyOf(const std::string& code) {
    for (Object* p : owned())
        if (codeOf(p) == code) return p;
    return nullptr;
}

std::string codeOf(const std::string& wanted) {
    for (Object* p : owned())
        if (codeOf(p) == wanted || nameOf(p) == wanted) return codeOf(p);
    return "";
}
std::string nameOf(const std::string& code) {
    Object* p = propertyOf(code);
    std::string name = p ? nameOf(p) : "";
    return name.empty() ? code : name;
}

static Vec3 firstOf(Object* door, const char* field) {
    for (Object* o : il::array(il::get<Object*>(door, field, nullptr)))
        if (il::alive(o)) return spot(o);
    return spot(door);
}

static Door doorPlace(Object* door, Object* property) {
    Vec3 inner = firstOf(door, "InteriorIntObjs"), outer = firstOf(door, "ExteriorIntObjs"), way = outer - inner;
    float length = std::hypot(way.x, way.z);
    if (length < 0.03f) {
        Object* box = il::get<Object*>(property, "BoundingBox", nullptr);
        way = spot(door) - (il::alive(box) ? spot(box) : spot(property));
        length = std::hypot(way.x, way.z);
    }
    if (length < 0.03f) way = {0, 0, 1}, length = 1;
    return {spot(door), {way.x / length, 0, way.z / length}};
}

static void findDoors() {
    if (looked) return;
    looked = true;
    for (Object* d : everything(il::cls("ScheduleOne.Building.Doors", "PropertyDoorController"))) {
        Object* property = il::get<Object*>(d, "Property", nullptr);
        if (!il::alive(property) || !yes(il::call(d, "get_gameObject"), "get_activeInHierarchy")) continue;
        auto& e = entrances.emplace_back();
        e.code = codeOf(property), e.place = doorPlace(d, property);
        e.door.set(d);
        doors[e.code].push_back(e.place);
    }
    logf("defence: %d doors at %d properties", (int)entrances.size(), (int)doors.size());
}

const std::vector<Door>& doorsOf(const std::string& code) {
    static const std::vector<Door> none;
    findDoors();
    auto it = doors.find(code);
    return it == doors.end() ? none : it->second;
}

Object* doorObject(const std::string& code, int index) {
    for (auto& e : entrances)
        if (e.code == code && index-- == 0) return il::alive(e.door.object) ? e.door.object : nullptr;
    return nullptr;
}

std::vector<Object*> shelvesIn(const std::string& code) {
    std::vector<Object*> out;
    for (Object* b : il::list(il::get<Object*>(propertyOf(code), "BuildableItems", nullptr)))
        if (il::alive(b) && il::isA(b, il::cls("ScheduleOne.ObjectScripts", "SurfaceStorageEntity"))) out.push_back(b);
    return out;
}

static Vec3 middleOf(const std::string& code) {
    auto& all = doorsOf(code);
    Object* p = all.empty() ? propertyOf(code) : nullptr;
    return all.empty() ? spot(p) : all[0].at;
}

static bool awake(Object* player) {
    for (const char* state : {"get_IsSleeping", "get_IsUnconscious", "get_IsArrested"})
        if (yes(player, state)) return false;
    return true;
}

bool someoneNear(const std::string& code, float metres) {
    Object* property = propertyOf(code);
    if (!property) return false;
    Vec3 middle = middleOf(code);
    for (Object* p : players()) {
        Vec3 at = spot(p);
        if (awake(p) && (flat(at, middle) < metres || il::value(il::call(property, "DoBoundsContainPoint", {&at}), false))) return true;
    }
    return false;
}

bool anyoneAsleep() {
    auto all = players();
    return std::any_of(all.begin(), all.end(), [](Object* p) { return yes(p, "get_IsSleeping"); });
}

struct Shelf { Object *slot, *item, *storage, *place; int count; float worth; };
static std::vector<Shelf> stockOf(const std::string& code) {
    std::vector<Shelf> out;
    Class* product = il::cls("ScheduleOne.Product", "ProductItemInstance");
    for (Object* b : il::list(il::get<Object*>(propertyOf(code), "BuildableItems", nullptr))) {
        bool rack = il::isA(b, il::cls("ScheduleOne.ObjectScripts", "PlaceableStorageEntity")) || il::isA(b, il::cls("ScheduleOne.ObjectScripts", "SurfaceStorageEntity"));
        if (!rack || !il::alive(b) || weapons::idOf(il::call(b, "get_ItemInstance")) == "safe") continue;
        Object* storage = il::get<Object*>(b, "StorageEntity", nullptr);
        if (!il::alive(storage) || yes(storage, "get_IsOpened")) continue;
        for (Object* slot : il::list(il::call(storage, "get_ItemSlots"))) {
            Object* item = slot ? il::call(slot, "get_ItemInstance") : nullptr;
            if (!il::isA(item, product) || il::value(il::call(slot, "get_IsLocked"), true) || il::value(il::call(slot, "get_IsRemovalLocked"), true)) continue;
            int count = il::value(il::call(item, "get_Quantity"), 0);
            float worth = il::value(il::call(item, "GetMonetaryValue"), 0.f);
            if (count > 0) out.push_back({slot, item, storage, b, count, worth / count});
        }
    }
    return out;
}

float worthIn(const std::string& code) {
    float sum = 0;
    for (auto& s : stockOf(code)) sum += s.worth * s.count;
    return std::isfinite(sum) ? sum : 0;
}

std::string takeFrom(const std::string& code, int lots, unsigned seed) {
    auto stock = stockOf(code);
    std::vector<Stack> stacks;
    for (int i = 0; i < (int)stock.size(); i++) stacks.push_back({i, stock[i].count, stock[i].worth});
    std::string lost;
    for (auto& l : losses(stacks, lots, seed)) {
        const Shelf& s = stock[l.index];
        std::string name = il::text(il::call(s.item, "get_Name"));
        int gone = -l.count;
        bool internal = false, ok = false;
        il::call(s.slot, "ChangeQuantity", {&gone, &internal}, nullptr, &ok);
        logf("defence: took %d of %d from a rack, %s", l.count, s.count, ok ? "ok" : "failed");
        if (ok) lost += (lost.empty() ? "" : ", ") + std::to_string(l.count) + " " + (name.empty() ? "product" : name);
    }
    return lost;
}

std::vector<Home> homes(Vec3 me, bool count) {
    std::vector<Home> out;
    for (Object* p : owned()) {
        Home h;
        h.code = codeOf(p), h.name = nameOf(p), h.doors = (int)doorsOf(h.code).size(), h.away = flat(me, middleOf(h.code));
        if (count) h.stock = worthIn(h.code);
        if (!h.code.empty()) out.push_back(h);
    }
    return out;
}

static bool walkable(Vec3 wanted, Vec3& found) {
    struct Hit { Vec3 at, normal; float distance; int mask, hit; } hit{};
    float reach = 6;
    int all = -1;
    if (!il::value(il::callStatic(il::cls("UnityEngine.AI", "NavMesh"), "SamplePosition", {&wanted, &hit, &reach, &all}), false)) return false;
    return found = hit.at, true;
}

static Vec3 standAt(Object* place) {
    Vec3 middle = spot(place), best = middle, found;
    float least = 1e9f;
    for (Object* t : il::array(il::get<Object*>(place, "accessPoints", nullptr)))
        if (il::alive(t) && walkable(il::value(il::call(t, "get_position"), Vec3{}), found) && flat(found, middle) < least) least = flat(found, middle), best = found;
    return least < 1e8f || !walkable(middle, found) ? best : found;
}

std::vector<Rack> racksFor(const std::string& code, int lots, unsigned seed) {
    auto stock = stockOf(code);
    std::vector<Stack> stacks;
    for (int i = 0; i < (int)stock.size(); i++) stacks.push_back({i, stock[i].count, stock[i].worth});
    std::vector<Rack> out;
    for (auto& l : losses(stacks, lots, seed)) {
        const Shelf& s = stock[l.index];
        Rack& r = out.emplace_back();
        r.storage.set(s.storage), r.slot.set(s.slot);
        r.id = weapons::idOf(s.item), r.count = l.count, r.stand = standAt(s.place), r.face = spot(s.place);
    }
    return out;
}

Goods grab(Rack& r) {
    Object* item = il::alive(r.storage.object) && r.slot.object ? il::call(r.slot.object, "get_ItemInstance") : nullptr;
    if (!item || yes(r.storage.object, "get_IsOpened") || !il::isA(item, il::cls("ScheduleOne.Product", "ProductItemInstance")) || weapons::idOf(item) != r.id) return {};
    if (il::value(il::call(r.slot.object, "get_IsLocked"), true) || il::value(il::call(r.slot.object, "get_IsRemovalLocked"), true)) return {};
    int before = il::value(il::call(r.slot.object, "get_Quantity"), 0), less = -std::min(r.count, before / 2);
    if (less >= 0) return {};
    Goods g;
    g.id = r.id, g.packaging = il::text(il::get<Object*>(item, "PackagingID", nullptr)), g.name = il::text(il::call(item, "get_Name")), g.quality = il::get<int>(item, "Quality", 2);
    bool internal = false;
    il::call(r.slot.object, "ChangeQuantity", {&less, &internal});
    g.count = std::clamp(before - il::value(il::call(r.slot.object, "get_Quantity"), before), 0, before);
    logf("defence: %d of %d taken off a rack", g.count, before);
    return g;
}

int putBack(const Goods& g) {
    Object* def = weapons::findDefinition(g.id);
    if (!def) return 0;
    std::vector<Object*> places;
    if (Object* home = propertyOf(g.site)) places.push_back(home);
    for (Object* p : owned())
        if (places.empty() || p != places[0]) places.push_back(p);
    for (Object* property : places)
        for (Object* b : il::list(il::get<Object*>(property, "BuildableItems", nullptr))) {
            if (!il::alive(b) || !il::isA(b, il::cls("ScheduleOne.ObjectScripts", "PlaceableStorageEntity")) || weapons::idOf(il::call(b, "get_ItemInstance")) == "safe") continue;
            Object* storage = il::get<Object*>(b, "StorageEntity", nullptr);
            if (!il::alive(storage) || yes(storage, "get_IsOpened")) continue;
            auto made = [&](il::Held& item, int count) {
                int quality = g.quality;
                item.set(il::call(def, "GetDefaultInstance", {&count}));
                if (!item.object) return false;
                il::call(item.object, "SetQuality", {&quality});
                Object* wrap = g.packaging.empty() ? nullptr : weapons::findDefinition(g.packaging);
                if (wrap) il::call(item.object, "SetPackaging", {wrap});
                return g.packaging.empty() || wrap;
            };
            il::Held item;
            int count = made(item, g.count) ? std::min(g.count, il::value(il::call(storage, "HowManyCanFit", {item.object}), 0)) : 0;
            bool network = true, ok = false;
            if (count > 0 && (count == g.count || made(item, count))) il::call(storage, "InsertItem", {item.object, &network}, nullptr, &ok);
            item.set(nullptr);
            if (ok) return logf("defence: %d of %d put back on a rack", count, g.count), count;
        }
    return 0;
}

void bar(const std::string& code, bool shut) {
    if (!shut && barred != code) return;
    for (auto& e : entrances)
        if (e.code == code && il::alive(e.door.object)) {
            bool open = !shut, close = false, byPlayer = false;
            int side = 1;
            il::write(e.door.object, "OpenableByNPCs", open);
            if (shut && yes(e.door.object, "get_IsOpen")) il::call(e.door.object, "SetIsOpen_Server", {&close, &side, &byPlayer});
        }
    barred = shut ? code : "";
}

void breakOpen(const std::string& code, int door) {
    bar(code, false);
    bool open = true, byPlayer = false;
    int side = 1;
    if (Object* o = doorObject(code, door)) il::write(o, "OpenableByNPCs", true), il::call(o, "SetIsOpen_Server", {&open, &side, &byPlayer});
}

static Vec3 postOf(const Guard& g) {
    auto& all = doorsOf(g.code);
    if (all.empty()) return {};
    const Door& door = all[(size_t)(g.post / 2) % all.size()];
    Vec3 side{door.out.z, 0, -door.out.x}, wanted = door.at + door.out * 1.4f + side * (g.post % 2 ? 1.5f : -1.5f), found;
    return walkable(wanted, found) && flat(found, wanted) < 2 ? found : door.at + door.out * 1.4f;
}

static Object* weapon() {
    for (Object* a : everything(il::cls("ScheduleOne.Cartel", "Ambush")))
        for (const char* field : {"RangedWeapons", "MeleeWeapons"})
            for (Object* w : il::array(il::get<Object*>(a, field, nullptr)))
                if (il::alive(w)) return w;
    return nullptr;
}

static Object* fightOf(Object* npc) {
    Object* behaviour = il::call(npc, "get_Behaviour");
    Object* fight = il::alive(behaviour) ? il::get<Object*>(behaviour, "CombatBehaviour", nullptr) : nullptr;
    return il::alive(fight) ? fight : nullptr;
}

static void arm(Guard& g) {
    static il::Held gun;
    if (!il::alive(gun.object)) gun.set(weapon());
    Object* fight = fightOf(npcs::object(g.id));
    if (fight && gun.object) il::call(fight, "SetDefaultWeapon", {gun.object});
}

static void hire(const std::string& code, int post) {
    Guard g;
    g.code = code, g.post = post;
    auto& all = doorsOf(code);
    if (all.empty()) return;
    const Door& door = all[(size_t)(post / 2) % all.size()];
    npcs::Spec spec;
    spec.name = "Guard", spec.look = npcs::Look::Tough, spec.place = postOf(g), spec.yaw = std::atan2(door.out.x, door.out.z) * 57.29578f, spec.health = 150;
    for (unsigned char c : code) spec.seed = spec.seed * 31 + c;
    spec.seed = spec.seed * 8 + (unsigned)post + 1;
    g.id = npcs::spawn(spec);
    if (!g.id) return;
    npcs::talk(g.id, "Nobody gets past me.");
    npcs::whenOver(g.id, [code](npcs::End how) {
        if (how != npcs::End::Removed) fallen.push_back(code);
    });
    guards.push_back(g);
}

std::vector<std::string> guardsDown() { return std::exchange(fallen, {}); }

static bool mine(Object* npc) {
    return std::any_of(guards.begin(), guards.end(), [&](const Guard& g) { return npcs::object(g.id) == npc; });
}

static std::vector<Object*> raiders(const std::string& code) {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.NPCs", "NPCManager"), "NPCRegistry", &all);
    std::vector<Object*> out;
    if (code.empty()) return out;
    Vec3 middle = middleOf(code);
    for (Object* n : il::list(all)) {
        if (!il::alive(n) || il::isA(n, il::cls("ScheduleOne.Police", "PoliceOfficer")) || flat(spot(n), middle) > 45 || mine(n) || !yes(n, "get_IsConscious")) continue;
        Object* fight = fightOf(n);
        if (raider(n) || (fight && il::get<bool>(fight, "<Enabled>k__BackingField", false))) out.push_back(n);
    }
    return out;
}

static void command(Guard& g, const std::vector<Object*>& foes) {
    if (!npcs::object(g.id)) return;
    if (foes.empty()) {
        if (g.fighting) g.fighting = false, g.target = nullptr, npcs::walk(g.id, postOf(g));
        return;
    }
    if (g.fighting && std::find(foes.begin(), foes.end(), g.target) != foes.end()) return;
    if (!g.fighting) arm(g);
    Vec3 at = npcs::placeOf(g.id);
    g.target = *std::min_element(foes.begin(), foes.end(), [&](Object* a, Object* b) { return flat(spot(a), at) < flat(spot(b), at); });
    g.fighting = npcs::fight(g.id, g.target);
}

void guardsTick(const State& s, float dt) {
    static float wait;
    if ((wait += dt) < 1) return;
    wait = 0;
    std::erase_if(guards, [&](const Guard& g) {
        const Site* site = siteOf(s, g.code);
        bool stays = npcs::exists(g.id) && site && g.post < site->guards && someoneNear(g.code, 100);
        if (!stays) npcs::remove(g.id);
        return !stays;
    });
    if (!npcs::ready()) return;
    for (auto& site : s.sites) {
        if (!site.standing() || !someoneNear(site.code, 75)) continue;
        int here = (int)std::count_if(guards.begin(), guards.end(), [&](const Guard& g) { return g.code == site.code; });
        for (int post = 0; post < guardsMost && here < site.standing(); post++) {
            bool taken = std::any_of(guards.begin(), guards.end(), [&](const Guard& g) { return g.code == site.code && g.post == post; });
            if (!taken) hire(site.code, post), here++;
        }
    }
    bool fight = s.raid.stage == Stage::Fight && s.raid.live;
    auto foes = fight ? raiders(s.raid.site) : std::vector<Object*>{};
    for (auto& g : guards) command(g, g.code == s.raid.site ? foes : std::vector<Object*>{});
}

std::vector<Object*> guardBodies() {
    std::vector<Object*> out;
    for (auto& g : guards)
        if (Object* body = npcs::object(g.id); body && yes(body, "get_IsConscious")) out.push_back(body);
    return out;
}

void worldEnter() { worldLeave(); }

void worldLeave() {
    for (auto& e : entrances) e.door.set(nullptr);
    entrances.clear(), doors.clear(), guards.clear(), fallen.clear();
    barred.clear(), looked = false;
    crewForget();
}
}
