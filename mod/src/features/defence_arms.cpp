#include "defence_arms.hpp"
#include "defence_gear.hpp"
#include "models.hpp"
#include "npcs.hpp"
#include "weapons.hpp"
#include <algorithm>

namespace defence {
namespace arms {
static constexpr const char* paths[gradeMost] = {"Avatar/Equippables/Knife", "Avatar/Equippables/M1911", "Avatar/Equippables/PumpShotgun"};
static constexpr float nudge[] = {0.054f, 0.023f, 0}, barrel[] = {0, 0.006f, 0.035f};
struct Rifle { il::Held gun; bool ok = false; };
static auto& rifles = *new std::vector<Rifle>;

static const char* pathOf(int grade) { return paths[std::clamp(grade, 1, gradeMost) - 1]; }
static Class* equipping(const char* name) { return il::cls("ScheduleOne.AvatarFramework.Equipping", name); }

static Object* weapon(int grade) {
    static il::Held known[gradeMost];
    il::Held& held = known[std::clamp(grade, 1, gradeMost) - 1];
    if (il::alive(held.object)) return held.object;
    Object* prefab = il::callStatic(unity("Resources"), "Load", {il::str(pathOf(grade))}, "String");
    Object* found = il::alive(prefab) ? il::call(prefab, "GetComponent", {il::typeOf(equipping("AvatarWeapon"))}, "Type") : nullptr;
    logf("defence: weapon for guards of level %d %s", grade, il::alive(found) ? "ok" : "not found");
    if (il::alive(found)) held.set(found);
    return held.object;
}

static Object* inHand(Object* npc) {
    Object* avatar = il::call(npc, "get_Avatar");
    Object* item = il::alive(avatar) ? il::call(avatar, "get_CurrentEquippable") : nullptr;
    return il::alive(item) ? item : nullptr;
}

void ready(Object* npc, int grade) {
    Object* behaviour = il::call(npc, "get_Behaviour");
    Object* fight = il::alive(behaviour) ? il::get<Object*>(behaviour, "CombatBehaviour", nullptr) : nullptr;
    if (!il::alive(fight)) return;
    il::write(fight, "GiveUpRange", 50.f), il::write(fight, "GiveUpAfterSuccessfulHits", 0);
    if (Object* arm = weapon(grade)) il::call(fight, "SetDefaultWeapon", {arm});
}

void hold(Object* npc, int grade) {
    if (!inHand(npc) && weapon(grade)) il::call(npc, "SetEquippable_Networked_Return", {nullptr, il::str(pathOf(grade))});
}

static void shift(Object* gun, const char* name) {
    Object* t = il::call(transformOf(gun), "Find", {il::str(name)}, "String");
    if (!il::alive(t)) return;
    Vec3 at = il::value(il::call(t, "get_localPosition"), Vec3{}) + Vec3{barrel[0], barrel[1], barrel[2]};
    il::call(t, "set_localPosition", {&at});
}

static void tune(Object* gun) {
    il::write(gun, "MagazineSize", 30), il::write(gun, "currentAmmo", 30);
    il::write(gun, "ReloadTime", 2.4f), il::write(gun, "MaxFireRate", 0.16f), il::write(gun, "CooldownDuration", 0.16f), il::write(gun, "Damage", 16.f);
    il::write(gun, "RaiseTime", 0.5f), il::write(gun, "EquipTime", 0.6f), il::write(gun, "AimTime_Min", 0.05f), il::write(gun, "AimTime_Max", 0.2f);
    il::write(gun, "CanShootWhileMoving", true), il::write(gun, "MaxStationaryShotsBeforeReposition", 18), il::write(gun, "MaxMovingShotsBeforeReposition", 9);
    il::write(gun, "MaxUseRange", 30.f), il::write(gun, "HitChance_MinRange", 0.55f), il::write(gun, "HitChance_MaxRange", 0.18f);
}

static bool dress(Object* gun) {
    static const char* const parts[] = {"body", "bolt", "mag", "stock", "sight"};
    Object *node = il::call(transformOf(gun), "Find", {il::str("Shotgun/shotty")}, "String"), *donor = weapons::donorMaterial(gun);
    Object* look = il::alive(node) && donor ? models::detailed(donor, "guns/rifle/base.ltex", "guns/rifle/normal.ltex", "guns/rifle/mask.ltex") : nullptr;
    if (!look) return false;
    for (const char* part : parts)
        if (!models::mesh(std::string("guns/rifle/") + part + ".mesh")) return false;
    bool off = false;
    for (Object* r : il::under(il::call(node, "get_gameObject"), unity("MeshRenderer")))
        if (il::alive(r)) il::call(r, "set_enabled", {&off});
    int layer = il::value(il::call(il::call(node, "get_gameObject"), "get_layer"), 0);
    Vec3 at{nudge[0], nudge[1], nudge[2]};
    for (const char* part : parts)
        if (Object* made = models::attach(node, std::string("leet ") + part, models::mesh(std::string("guns/rifle/") + part + ".mesh"), {look}, layer)) il::call(transformOf(made), "set_localPosition", {&at});
    for (const char* name : {"MuzzlePoint", "Muzzle Flash", "Smoke Particles"}) shift(gun, name);
    float pitch = 1.3f, loud = 0.75f;
    if (Object* sound = il::get<Object*>(gun, "FireSound", nullptr); il::alive(sound)) il::call(sound, "set_PitchMultiplier", {&pitch}), il::call(sound, "set_VolumeMultiplier", {&loud});
    return true;
}
}

void riflesTick(float dt) {
    using namespace arms;
    static float wait;
    if ((wait += dt) < 0.25f) return;
    wait = 0;
    std::erase_if(rifles, [](Rifle& r) { return !il::alive(r.gun.object) && (r.gun.set(nullptr), true); });
    std::vector<Object*> armed = npcs::wearing(npcs::Look::Guard3), swat = npcs::wearing(npcs::Look::Swat);
    size_t guards = armed.size();
    armed.insert(armed.end(), swat.begin(), swat.end());
    for (size_t i = 0; i < armed.size(); i++) {
        Object* npc = armed[i];
        Object* gun = inHand(npc);
        if (!gun || !il::isA(gun, equipping("AvatarRangedWeapon")) || std::any_of(rifles.begin(), rifles.end(), [&](const Rifle& r) { return r.gun.object == gun; })) continue;
        if (il::text(il::get<Object*>(gun, "AssetPath", nullptr)).find("PumpShotgun") == std::string::npos) continue;
        Rifle& r = rifles.emplace_back();
        r.gun.set(gun), r.ok = dress(gun);
        if (r.ok) tune(gun);
        if (i >= guards) il::write(gun, "Damage", 9.f), il::write(gun, "HitChance_MinRange", 0.4f), il::write(gun, "HitChance_MaxRange", 0.12f);
        static bool told;
        if (!told) told = true, logf("defence: rifle for a guard %s", r.ok ? "ok" : "could not be made, it stays a shotgun");
    }
}

void riflesLeave() {
    for (auto& r : arms::rifles) r.gun.set(nullptr);
    arms::rifles.clear();
}
}
