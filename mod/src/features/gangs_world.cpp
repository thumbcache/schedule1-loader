#include "gangs.hpp"
#include "il2cpp.hpp"
#include "jobs.hpp"
#include "raid_road.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <cmath>

namespace gangs {
static std::vector<Soul> present;
static int lastReceipt = -1;

const std::vector<Soul>& souls() { return present; }

static Class* game(const char* space, const char* name) { return il::cls(space, name); }
static bool flag(Object* o, const char* field) { return il::get<bool>(o, field, false); }
static Vec3 spot(Object* o) { return il::value(il::call(il::call(o, "get_transform"), "get_position"), Vec3{}); }

static Soul soulOf(Object* player, Object* local) {
    Soul s;
    s.player = player, s.at = spot(player);
    s.local = il::nativePtr(player) == il::nativePtr(local);
    s.who = s.local ? jobs::me() : strtoull(il::text(il::call(player, "get_PlayerCode")).c_str(), nullptr, 10);
    Object* health = il::get<Object*>(player, "Health", nullptr);
    s.asleep = flag(player, "<IsSleeping>k__BackingField");
    s.down = !il::get<bool>(health, "<IsAlive>k__BackingField", true) || flag(player, "<IsArrested>k__BackingField") || flag(player, "<IsUnconscious>k__BackingField");
    return s;
}

void meetSouls(const Frame& f) {
    Object* all = nullptr;
    il::getStatic(game("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &all);
    present.clear();
    for (Object* p : il::list(all))
        if (il::alive(p)) present.push_back(soulOf(p, f.player));
}

float distanceTo(Vec3 at, const Soul** who) {
    float least = 1e9f;
    for (auto& s : present) {
        float d = std::hypot(s.at.x - at.x, s.at.z - at.z);
        if (d >= least || s.down) continue;
        least = d;
        if (who) *who = &s;
    }
    return least;
}

bool unseen(Vec3 at) { return road::hidden(at); }
bool unseenNear(Vec3 goal, float least, float most, Vec3& found) { return road::unseen(goal, least, most, found); }

bool saving() {
    Object* manager = il::singleton(game("ScheduleOne.Persistence", "SaveManager"));
    return !manager || il::value(il::call(manager, "get_IsSaving"), true);
}

static std::vector<Object*> dealers() {
    Object* all = nullptr;
    il::getStatic(game("ScheduleOne.Economy", "Dealer"), "AllPlayerDealers", &all);
    std::vector<Object*> out;
    for (Object* d : il::list(all))
        if (il::alive(d) && flag(d, "<IsRecruited>k__BackingField") && il::value(il::call(d, "get_IsConscious"), false)) out.push_back(d);
    return out;
}
static int regionOf(Object* npc) { return std::clamp(il::get<int>(npc, "Region", 0), 0, regionCount - 1); }

static void openRegions(World& w) {
    Object* map = il::singleton(game("ScheduleOne.Map", "Map"));
    for (Object* r : il::array(map ? il::get<Object*>(map, "Regions", nullptr) : nullptr))
        if (int n = il::get<int>(r, "Region", -1); n >= 0 && n < regionCount) w.open[n] = flag(r, "<IsUnlocked>k__BackingField");
}

World lookAround(const Frame& f) {
    static const float rates[] = {0.5f, 1, 1.7f};
    World w;
    Object* clock = il::singleton(game("ScheduleOne.GameTime", "TimeManager"));
    w.hour = clock ? il::value(il::call(clock, "get_ElapsedDays"), 0) * 24 + il::value(il::call(clock, "get_CurrentTime"), 0) / 100 : 0;
    w.rank = il::value(il::call(il::singleton(game("ScheduleOne.Levelling", "LevelManager")), "get_Rank"), 0);
    Object* cartel = il::singleton(game("ScheduleOne.Cartel", "Cartel"));
    w.cartel = cartel && il::value(il::call(cartel, "get_Status"), 0) == 2;
    w.playable = clock && npcs::ready();
    w.rate = options.on ? rates[std::clamp(options.rate.load(), 0, 2)] : 0;
    w.free = !f.covered && !f.paused && !saving();
    for (auto& s : present) w.awake &= !s.asleep, w.free &= !(s.local && s.down);
    openRegions(w);
    for (Object* d : dealers()) w.dealer[regionOf(d)] = true;
    return w;
}

void readDeals(Board& b) {
    Object* manager = il::singleton(game("ScheduleOne.Product", "ProductManager"));
    auto all = il::list(manager ? il::call(manager, "get_ContractReceipts") : nullptr);
    if (!all.empty() && lastReceipt >= 0 && il::get<int>(all.back(), "ReceiptId", -1) == lastReceipt) return;
    int newest = lastReceipt;
    for (Object* r : all) newest = std::max(newest, il::get<int>(r, "ReceiptId", -1));
    bool first = lastReceipt < 0;
    for (Object* r : all) {
        int party = il::get<int>(r, "CompletedBy", 2);
        if (first || il::get<int>(r, "ReceiptId", -1) <= lastReceipt || party > 1) continue;
        Object* customer = il::callStatic(game("ScheduleOne.NPCs", "NPCManager"), "GetNPC", {il::get<Object*>(r, "CustomerId", nullptr)});
        if (!il::alive(customer)) continue;
        Vec3 at = spot(customer);
        deal(b, streetAt({at.x, at.y, at.z}, 60), party == 0);
    }
    lastReceipt = first ? std::max(newest, 0) : newest;
}

static Goods halfOf(Object* slot, int room) {
    Object* item = slot ? il::call(slot, "get_ItemInstance") : nullptr;
    if (!item || room < 1 || !il::isA(item, game("ScheduleOne.Product", "ProductItemInstance"))) return {};
    if (il::value(il::call(slot, "get_IsLocked"), true) || il::value(il::call(slot, "get_IsRemovalLocked"), true)) return {};
    int before = il::value(il::call(slot, "get_Quantity"), 0), less = -std::min(room, (before + 1) / 2);
    Goods g{weapons::idOf(item), il::text(il::get<Object*>(item, "PackagingID", nullptr)), il::get<int>(item, "Quality", 2), 0};
    if (before < 1 || g.id.empty()) return {};
    bool internal = false;
    il::call(slot, "ChangeQuantity", {&less, &internal});
    g.count = std::max(0, before - il::value(il::call(slot, "get_Quantity"), 0));
    return g;
}

static Loss robOne(Object* dealer) {
    Loss l;
    l.dealer = il::text(il::call(dealer, "get_ID")), l.name = il::text(il::call(dealer, "get_FirstName"));
    if (l.dealer.empty()) return {};
    if (l.name.empty()) l.name = "Your dealer";
    int room = 20;
    for (Object* slot : il::list(il::call(il::call(dealer, "get_Inventory"), "get_ItemSlots"))) {
        Goods g = l.goods.size() < 4 ? halfOf(slot, room) : Goods{};
        if (g.count > 0) room -= g.count, l.goods.push_back(g);
    }
    float take = std::floor(std::min(1500.f, il::value(il::call(dealer, "get_Cash"), 0.f) * 0.4f)), change = -take;
    bool ok = false;
    if (take >= 1) il::call(dealer, "ChangeCash", {&change}, nullptr, &ok);
    l.cash = ok ? take : 0;
    return l;
}

Loss takeFrom(int region) {
    for (Object* d : dealers()) {
        if (regionOf(d) != region || distanceTo(spot(d)) < 15) continue;
        if (Loss l = robOne(d); l.any()) {
            logf("gangs: a dealer lost %.0f and %d kinds of goods", l.cash, (int)l.goods.size());
            return l;
        }
    }
    return {};
}

static bool hand(Object* dealer, const Goods& g) {
    Object* def = weapons::findDefinition(g.id);
    int count = g.count, quality = g.quality;
    il::Held item;
    item.set(def ? il::call(def, "GetDefaultInstance", {&count}) : nullptr);
    if (!item.object) return false;
    il::call(item.object, "SetQuality", {&quality});
    Object* wrap = g.packaging.empty() ? nullptr : weapons::findDefinition(g.packaging);
    if (wrap) il::call(item.object, "SetPackaging", {wrap});
    bool ok = false;
    il::call(dealer, "AddItemToInventory", {item.object}, nullptr, &ok);
    item.set(nullptr);
    return ok;
}

void giveBack(const Loss& l) {
    if (!l.any()) return;
    Object* dealer = il::callStatic(game("ScheduleOne.NPCs", "NPCManager"), "GetNPC", {il::str(l.dealer)});
    if (!il::alive(dealer)) return logf("gangs: the robbed dealer is not there, the cash goes to you"), game::addCash(l.cash);
    float cash = l.cash;
    if (cash >= 1) il::call(dealer, "ChangeCash", {&cash});
    int given = 0;
    for (auto& g : l.goods) given += hand(dealer, g);
    logf("gangs: gave back %.0f and %d of %d kinds of goods", cash, given, (int)l.goods.size());
}

static Object* bank() { return il::singleton(game("ScheduleOne.Money", "MoneyManager")); }
float cashNow() { return bank() ? il::value(il::call(bank(), "get_cashBalance"), 0.f) : 0; }
bool payCash(int amount) {
    if (!bank() || cashNow() < amount) return false;
    game::addCash(-(float)amount);
    return true;
}

void notify(const News& n) {
    Object* manager = il::singleton(game("ScheduleOne.UI", "NotificationsManager"));
    Object* app = il::singleton(game("ScheduleOne.UI.Phone.Messages", "MessagesApp"));
    Object* icon = app ? il::get<Object*>(app, "AppIcon", nullptr) : nullptr;
    float time = 7;
    bool sound = true;
    if (manager) il::call(manager, "SendNotification", {il::str(n.title), il::str(n.line), icon, &time, &sound});
}

static Object* weaponFrom(const char* field) {
    Object* cartel = il::singleton(game("ScheduleOne.Cartel", "Cartel"));
    Object* activities = cartel ? il::get<Object*>(cartel, "Activities", nullptr) : nullptr;
    Class* ambush = game("ScheduleOne.Cartel", "Ambush");
    for (Object* region : il::array(il::alive(activities) ? il::get<Object*>(activities, "RegionalActivities", nullptr) : nullptr))
        for (Object* one : il::list(il::alive(region) ? il::get<Object*>(region, "Activities", nullptr) : nullptr)) {
            if (!il::alive(one) || !il::isA(one, ambush)) continue;
            auto all = il::array(il::get<Object*>(one, field, nullptr));
            if (Object* pick = all.empty() ? nullptr : all[rand() % all.size()]; il::alive(pick)) return pick;
        }
    return nullptr;
}

static Object* combat(Object* npc) {
    Object* behaviours = il::alive(npc) ? il::call(npc, "get_Behaviour") : nullptr;
    Object* one = il::alive(behaviours) ? il::get<Object*>(behaviours, "CombatBehaviour", nullptr) : nullptr;
    return il::alive(one) ? one : nullptr;
}

void arm(Object* npc, int strength) {
    Object* c = combat(npc);
    if (!c) return;
    il::write(c, "GiveUpRange", 70.f);
    il::write(c, "GiveUpAfterSuccessfulHits", 0);
    il::write(c, "DefaultSearchTime", 25.f);
    Object* weapon = strength > 0 ? weaponFrom(strength > 2 ? "RangedWeapons" : "MeleeWeapons") : nullptr;
    if (weapon) il::call(c, "SetDefaultWeapon", {weapon});
    static bool told;
    if (!told) told = true, logf("gangs: weapons for gang members %s", weapon || strength < 1 ? "ok" : "not found, they use their fists");
}

bool fighting(Object* npc) {
    Object* c = combat(npc);
    if (!c || !flag(c, "<Enabled>k__BackingField")) return false;
    Object* target = il::get<Object*>(c, "<Target>k__BackingField", nullptr);
    return target && il::isA(target, game("ScheduleOne.PlayerScripts", "Player"));
}

void raiseGun(Object* npc) {
    Object* weapon = il::alive(npc) ? weaponFrom("RangedWeapons") : nullptr;
    if (!weapon) return;
    il::call(npc, "SetEquippable_Networked_Return", {nullptr, il::get<Object*>(weapon, "AssetPath", nullptr)});
    il::call(npc, "SendEquippableMessage_Networked", {nullptr, il::str("Raise")});
}

void lowerGun(Object* npc) {
    if (il::alive(npc)) il::call(npc, "SetEquippable_Networked_Return", {nullptr, il::str("")});
}

void forgetWorld() { present.clear(), lastReceipt = -1; }
}
