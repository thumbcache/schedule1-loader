#include "breakin.hpp"
#include "doorburst.hpp"
#include "frame.hpp"
#include "il2cpp.hpp"
#include "inventory_slot.hpp"
#include "item_drop.hpp"
#include "robbery.hpp"
#include <algorithm>
#include <cmath>
#include <memory>
#include <set>

namespace robbery {
struct Clerk {
    il::Held npc;
    Object* calmed = nullptr;
    bool before = false;
    int response = 0;
};
struct Front {
    il::Held zone;
    std::vector<il::Held> doors;
};
struct Town {
    std::vector<Clerk> clerks;
    std::vector<Front> fronts;
    il::Held door;
    float retry = 0;
    DWORD searched = 0, opened = 0;
    bool told = false, quiet = false, usable = true, looseMoney = true;
};
static Town& town = *new Town;

static Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }
static Vec3 vec(Object* t, const char* getter) { return t ? il::value(il::call(t, getter), Vec3{}) : Vec3{}; }
static Vec3 placeOf(Object* o) { return vec(transformOf(o), "get_position"); }
Spot spot(Vec3 v) { return {v.x, v.y, v.z}; }
uint64_t codeOf(Object* player) { return strtoull(il::text(il::call(player, "get_PlayerCode")).c_str(), nullptr, 10); }

static void findClerks() {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.NPCs", "NPCManager"), "NPCRegistry", &all);
    int found = 0;
    for (Object* npc : il::list(all)) {
        std::string name = il::alive(npc) ? il::text(il::call(npc, "get_FirstName")) : "";
        for (size_t i = 0; !name.empty() && i < shops.size(); i++)
            for (int k = 0; k < 2; k++)
                if (name == shops[i].clerks[k]) town.clerks[i * 2 + k].npc.set(npc), found++;
    }
    if (!town.told) logf("robbery: %d of 12 clerks found", found);
}

static void findFronts() {
    int found = 0;
    for (Object* zone : frame::findAll(il::cls("ScheduleOne.Map", "NPCPresenceAccessZone"))) {
        auto doors = il::alive(zone) ? il::array(il::get<Object*>(zone, "Doors", nullptr)) : std::vector<Object*>{};
        for (size_t i = 0; i < shops.size(); i++) {
            bool ours = std::any_of(doors.begin(), doors.end(), [&](Object* d) { return shops[i].closes && il::alive(d) && within(spot(placeOf(d)), shops[i].door, 2); });
            if (!ours || town.fronts[i].zone.object) continue;
            town.fronts[i].zone.set(zone), found++;
            town.fronts[i].doors.reserve(doors.size());
            for (Object* d : doors)
                if (il::alive(d)) town.fronts[i].doors.emplace_back().set(d);
        }
    }
    for (Object* d : frame::findAll(il::cls("ScheduleOne.Doors", "StaticDoor")))
        if (il::alive(d) && within(spot(placeOf(d)), pharmacy, 2.5f)) town.door.set(d);
    if (!town.told) logf("robbery: %d of 8 shop doors found, pharmacy door %s", found, town.door.object ? "ok" : "missing");
    town.told = true;
}

static void prepare() {
    town.clerks.resize(shops.size() * 2);
    town.fronts.resize(shops.size());
    bool lost = !town.searched || std::any_of(town.fronts.begin(), town.fronts.end(), [](auto& f) { return f.zone.object && !il::alive(f.zone.object); });
    if (!lost && GetTickCount() - town.searched < 30000) return;
    bool first = !town.searched || lost;
    town.searched = GetTickCount();
    findClerks();
    if (!first) return;
    for (auto& f : town.fronts) {
        f.zone.set(nullptr);
        for (auto& d : f.doors) d.set(nullptr);
        f.doors.clear();
    }
    findFronts();
}

static Clerk* onDuty(int shop) {
    for (int k = 0; k < 2; k++) {
        Clerk& c = town.clerks[shop * 2 + k];
        if (il::alive(c.npc.object) && il::value(il::call(c.npc.object, "get_IsConscious"), false) && within(spot(placeOf(c.npc.object)), shops[shop].till, 4.5f)) return &c;
    }
    return nullptr;
}

static bool shut(int shop) {
    Object* zone = town.fronts[shop].zone.object;
    return shops[shop].closes && il::alive(zone) && !il::value(il::call(zone, "get_IsOpen"), true);
}

static void calm(Clerk& c, bool on) {
    Object* own = il::alive(c.npc.object) ? il::call(c.npc.object, "get_Responses") : nullptr;
    if (!il::alive(own) || !il::isA(own, il::cls("ScheduleOne.NPCs.Responses", "NPCResponses_Civilian"))) return;
    if (on && !c.calmed) {
        c.before = il::get<bool>(own, "OverrideThreatResponses", false), c.response = il::get<int>(own, "ThreatResponseOverride", 0);
        il::write(own, "OverrideThreatResponses", true), il::write(own, "ThreatResponseOverride", 0);
        c.calmed = c.npc.object;
    } else if (!on && c.calmed) {
        il::write(own, "OverrideThreatResponses", c.before), il::write(own, "ThreatResponseOverride", c.response);
        c.calmed = nullptr;
    }
}

bool aimedAt(const Frame& f, Vec3 body, float wide, bool walls) {
    if (!il::alive(f.gun) || il::get<float>(f.gun, "<Aim>k__BackingField", 0.f) < 0.5f) return false;
    Object* camera = transformOf(f.camera);
    Vec3 eye = vec(camera, "get_position"), way = vec(camera, "get_forward"), to = body - eye;
    float along = to.x * way.x + to.y * way.y + to.z * way.z;
    if (along < 0.3f || along > 9) return false;
    Vec3 miss = to - way * along;
    if (miss.x * miss.x + miss.z * miss.z > wide * wide || std::fabs(miss.y) > 0.95f) return false;
    if (!walls) return true;
    Vec3 head = body + Vec3{0, 0.5f, 0};
    int mask = 1, ignoreTriggers = 1;
    return !il::value(il::callStatic(il::cls("UnityEngine", "Physics"), "Linecast", {&eye, &head, &mask, &ignoreTriggers}, "Vector3"), false);
}

static bool down(Object* player) {
    if (il::value(il::call(player, "get_IsArrested"), false) || il::value(il::call(player, "get_IsUnconscious"), false)) return true;
    Object* health = il::get<Object*>(player, "Health", nullptr);
    return il::alive(health) && !il::value(il::call(health, "get_IsAlive"), true);
}

static Person personOf(Object* player) {
    Vec3 at = il::value(il::call(player, "get_PlayerBasePosition"), Vec3{});
    Object* crimes = il::get<Object*>(player, "CrimeData", nullptr);
    int stars = il::alive(crimes) ? il::value(il::call(crimes, "get_CurrentPursuitLevel"), 0) : 0;
    return {codeOf(player), spot(at), -1, down(player), stars};
}

std::vector<Person> everyone() {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &all);
    std::vector<Person> out;
    for (Object* p : il::list(all))
        if (il::alive(p)) out.push_back(personOf(p));
    return out;
}

static bool toolHeld(const Frame& f) {
    Object* item = il::alive(f.inventory) ? il::call(f.inventory, "get_EquippedItem") : nullptr;
    std::string id = item ? inv::idOf(item) : "";
    return !id.empty() && std::any_of(locks::tools.begin(), locks::tools.end(), [&](auto& t) { return id == t.id; });
}

static int kitOf(const Frame& f) {
    int kit = 0;
    std::vector<Object*> slots;
    std::vector<std::string> packed;
    if (inv::backpack(slots))
        for (Object* s : slots)
            if (s) packed.push_back(inv::idOf(il::call(s, "get_ItemInstance")));
    for (auto& t : locks::tools) {
        bool held = il::alive(f.inventory) && il::value(il::call(f.inventory, "GetAmountOfItem", {il::str(t.id)}), 0u) > 0;
        if (held || std::find(packed.begin(), packed.end(), t.id) != packed.end()) kit |= t.bit;
    }
    return kit;
}

Sight look(const Frame& f, const Board& b, const Flags& flags, int day) {
    prepare();
    Sight s;
    s.me = personOf(f.player);
    s.toolInHand = toolHeld(f);
    s.kit = kitOf(f), s.tools = s.kit & (locks::Bar | locks::Smith);
    for (int i = 0; i < (int)shops.size(); i++) {
        Clerk* c = onDuty(i);
        bool closed = shut(i), around = within(s.me.at, shops[i].till, 12);
        s.clerk.push_back(c != nullptr), s.closed.push_back(closed);
        const Scene* now = sceneAt(b, i);
        bool ours = flags.tills && !closed && around && il::alive(f.gun) && (now ? now->kind == Kind::Till : rested(b, i, day));
        for (int k = 0; k < 2; k++) calm(town.clerks[i * 2 + k], ours && c == &town.clerks[i * 2 + k]);
        if (c && !closed && around && aimedAt(f, placeOf(c->npc.object) + Vec3{0, 1.1f, 0}, 0.45f, shops[i].closes)) s.aim = i;
    }
    s.me.aim = s.aim;
    return s;
}

static void open(Object* door, bool host) {
    if (!il::alive(door)) return;
    il::write(door, "PlayerAccess", 0);
    if (!host || il::value(il::call(door, "get_IsOpen"), true) || GetTickCount() - town.opened < 1500) return;
    town.opened = GetTickCount();
    bool yes = true, no = false;
    int outside = 1;
    il::call(door, "SetIsOpen_Server", {&yes, &outside, &no});
}

static auto& burst = *new std::set<int>;
void burstDoors(const Board& b) {
    if (b.scenes.empty()) return burst.clear();
    for (auto& s : b.scenes)
        if (s.kind == Kind::Break && s.forced && s.loud && burst.insert(s.id).second)
            if (const breakin::Front* front = breakin::frontOf(s.shop, -1)) doorburst::force(doorOf(s.shop), front->lock, -front->out);
}

void holdDoors(const Board& b, bool host) {
    for (auto& s : b.scenes)
        if (s.kind == Kind::Break && s.forced && s.shop < (int)town.fronts.size())
            for (auto& d : town.fronts[s.shop].doors) open(d.object, host);
}

Object* doorOf(int shop) {
    if (shop < 0) return town.door.object;
    if (shop >= (int)town.fronts.size()) return nullptr;
    for (auto& d : town.fronts[shop].doors)
        if (il::alive(d.object) && within(spot(placeOf(d.object)), shops[shop].door, 2)) return d.object;
    return nullptr;
}

void quietDoor(bool busy) {
    if (busy == town.quiet || !il::alive(town.door.object)) return;
    if (busy) town.usable = il::get<bool>(town.door.object, "CanKnock", true);
    il::write(town.door.object, "CanKnock", busy ? false : town.usable);
    town.quiet = busy;
}

void quietShop(int shop) {
    static int now = -1;
    static auto& hushed = *new std::vector<std::unique_ptr<il::Held>>;
    if (shop == now) return;
    bool on = true, off = false;
    for (auto& h : hushed) {
        if (il::alive(h->object)) il::call(h->object, "SetActive", {&on});
        h->set(nullptr);
    }
    hushed.clear(), now = -1;
    if (shop < 0 || shop >= (int)town.fronts.size()) return;
    for (auto& d : town.fronts[shop].doors) {
        if (!il::alive(d.object) || !within(spot(placeOf(d.object)), shops[shop].door, 2.5f)) continue;
        now = shop;
        Object* own = il::call(d.object, "get_gameObject");
        for (Object* use : il::array(il::get<Object*>(d.object, "ExteriorIntObjs", nullptr))) {
            Object* body = il::alive(use) ? il::call(use, "get_gameObject") : nullptr;
            if (!il::alive(body) || il::nativePtr(body) == il::nativePtr(own) || !il::value(il::call(body, "get_activeSelf"), false)) continue;
            il::call(body, "SetActive", {&off});
            hushed.emplace_back(std::make_unique<il::Held>())->set(body);
        }
    }
}

void hands(int shop, bool up) {
    if (shop < 0 || shop * 2 + 1 >= (int)town.clerks.size()) return;
    for (int k = 0; k < 2; k++) {
        Object* npc = town.clerks[shop * 2 + k].npc.object;
        if (il::alive(npc) && within(spot(placeOf(npc)), shops[shop].till, 12)) il::call(npc, "SetAnimationBool_Networked", {nullptr, il::str("HandsUp"), &up});
    }
}

void speak(int shop, const std::string& line) {
    Clerk* c = shop >= 0 && shop * 2 + 1 < (int)town.clerks.size() ? onDuty(shop) : nullptr;
    Object* handler = c ? il::call(c->npc.object, "get_DialogueHandler") : nullptr;
    float seconds = 4;
    if (il::alive(handler)) il::call(handler, "ShowRawWorldspaceText", {il::str(line), &seconds});
}

bool pocket(int amount) {
    if (amount <= 0 || inv::saving()) return false;
    float balance = (float)amount;
    bool yes = true, ok = false;
    il::call(il::singleton(il::cls("ScheduleOne.Money", "MoneyManager")), "ChangeCashBalance", {&balance, &yes, &yes}, nullptr, &ok);
    return ok;
}

bool putCash(const Frame& f, int amount, Spot at) {
    if (amount <= 0 || inv::saving()) return false;
    float balance = (float)amount;
    if (town.looseMoney) {
        int one = 1;
        bool keepEmpty = false;
        Object* def = inv::definitionById("cash");
        inv::Item cash = inv::keep(def ? il::call(def, "GetDefaultInstance", {&one}) : nullptr);
        Object* object = (Object*)cash.get();
        if (inv::isCash(object)) il::call(object, "SetBalance", {&balance, &keepEmpty});
        std::string why = inv::isCash(object) && inv::cashOf(object) == balance ? inv::drops::lay(object, at.x, at.y + 0.35f, at.z) : "That item cannot be dropped.";
        if (why.empty()) return true;
        if (why != "That item cannot be dropped.") return false;
        town.looseMoney = false;
        logf("robbery: cash cannot lie on the ground, the host gets it straight away");
    }
    if (!il::alive(f.player) || !within(personOf(f.player).at, at, 12)) return false;
    return pocket(amount);
}

static Object* storeOf(const std::string& code) {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.UI.Shop", "ShopInterface"), "AllShops", &all);
    for (Object* s : il::list(all))
        if (il::alive(s) && il::text(il::call(s, "get_ShopCode")) == code) return s;
    return nullptr;
}

bool putGoods(int shop, Spot at, int dice) {
    if (shop < 0 || shop >= (int)shops.size()) shop = 2;
    Object* store = storeOf(shops[shop].code);
    std::vector<Object*> fit;
    for (Object* l : il::list(store ? il::get<Object*>(store, "Listings", nullptr) : nullptr)) {
        Object* def = l ? il::get<Object*>(l, "Item", nullptr) : nullptr;
        float price = il::alive(def) ? il::get<float>(def, "BasePurchasePrice", 0.f) : 0;
        if (price >= 5 && price <= 150) fit.push_back(def);
    }
    if (fit.empty() || inv::saving()) return false;
    int one = 1;
    inv::Item item = inv::keep(il::call(fit[dice % fit.size()], "GetDefaultInstance", {&one}));
    return item && inv::drops::lay((Object*)item.get(), at.x, at.y + 0.5f, at.z).empty();
}

void clearWorld() {
    burst.clear();
    for (auto& c : town.clerks) calm(c, false), c.npc.set(nullptr);
    quietDoor(false), quietShop(-1);
    for (auto& f : town.fronts) {
        f.zone.set(nullptr);
        for (auto& d : f.doors) d.set(nullptr);
    }
    town.door.set(nullptr);
    town = {};
}
}
