#include "armour_core.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include "weapons.hpp"
#include <utility>

namespace armour {
static constexpr const char* vestId = "tacticalvest";
static constexpr int outerwear = 4;
static auto& vests = *new Vests;
static il::Held me;
static bool inWorld, hooked;
static int day;
static float wait;

static bool wears(Object* player) {
    int slot = outerwear;
    Object* clothes = il::get<Object*>(player, "Clothing", nullptr);
    Object* worn = il::alive(clothes) ? il::call(clothes, "GetClothingSlot", {&slot}) : nullptr;
    Object* item = worn ? il::call(worn, "get_ItemInstance") : nullptr;
    return item && weapons::idOf(item) == vestId;
}

using TakeFn = void (*)(Object*, float, bool, bool, Method*);
static TakeFn original;
static void onDamage(Object* health, float damage, bool flinch, bool mist, Method* m) {
    Object* player = inWorld && flinch && damage > 0 && il::alive(health) ? il::get<Object*>(health, "Player", nullptr) : nullptr;
    if (il::alive(player) && il::value(il::call(health, "get_CanTakeDamage"), false) && wears(player)) {
        Hit hit = vests.take(il::text(il::call(player, "get_PlayerCode")), damage, true, day);
        if (hit.wornOut && player == me.object) weapons::say("Your vest is worn out. It holds again tomorrow.");
        damage = hit.damage;
    }
    original(health, damage, flinch, mist, m);
}

static void hook() {
    if (std::exchange(hooked, true)) return;
    Method* m = il::method(il::cls("ScheduleOne.PlayerScripts.Health", "PlayerHealth"), "RpcWriter___Observers_TakeDamage_3505310624", 3);
    logf("armour: damage hook %s", m && il::detour(il::code(m), (void*)onDamage, (void**)&original) ? "ok" : "failed, the vest does not protect");
}

static void enter(const Frame& f) {
    hook();
    vests.clear(), me.set(f.player), wait = 0, inWorld = true;
}

static void tick(const Frame& f) {
    if (f.player != me.object) me.set(f.player);
    if ((wait -= f.dt) > 0) return;
    wait = 1;
    Object* clock = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    if (il::alive(clock)) day = il::value(il::call(clock, "get_ElapsedDays"), 0);
}

static void leave() { inWorld = false, me.set(nullptr), vests.clear(); }
}

extern const Module armourModule;
const Module armourModule{.name = "Armour", .enter = armour::enter, .tick = armour::tick, .leave = armour::leave};
