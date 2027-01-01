#pragma once
#include "gun_profile.hpp"
#include <atomic>
#include <string>
#include <vector>

struct Object;

namespace weapons {
enum Shape { Pistol, Revolver, LongGun, Bat, Blade };
struct Part { const char* mesh; const char* node; };
struct GunStats {
    int magazine;
    float cooldown, damage, impact, headshot, minSpread, maxSpread, range, reload;
    int pellets;
    bool boxMagazine;
    float muzzleUp, muzzleForward;
    GunProfile feel;
    float hingeUp = 0, hingeForward = 0;
};
struct MeleeStats { float range, radius, minDamage, maxDamage, minForce, maxForce, minCooldown, maxCooldown, minStamina, maxStamina; };
struct Mount {
    bool fits = false;
    float at[3] = {}, turn[3] = {}, scale = 1;
};
struct Mounts { Mount sight, muzzle, underbarrel, magazine, stock; };
struct Spec {
    const char *id, *name, *about, *donor, *folder;
    Shape shape;
    float price;
    std::vector<Part> parts;
    GunStats gun;
    MeleeStats melee;
    const char* ammo = "";
    Mounts mounts = {};
    bool ranged() const { return shape <= LongGun; }
};
const std::vector<Spec>& specs();
const Spec* specOf(const std::string& id);

void registerItems();
void buildNext();
bool shape(const std::string& id);
Object* nodeOf(Object* component, const std::string& name);
Object* donorMaterial(Object* component);
std::vector<Object*> partsOf(Object* component, const char* type);
Object* definition(const std::string& id);
Object* findDefinition(const std::string& id);
void hookNames();
void animateGun(Object* gun, float dt);
void forgetGun();
void stockShop(bool open);
Object* armsDealer();
void forgetShop();

void addCustom(const std::string& id, const std::string& donor, const std::string& name, const std::string& about, Object* definition);
void setAbout(Object* definition, const std::string& about);
const char* donorOf(const std::string& id);
bool registerItem(const std::string& id, Object* definition);
Object* makeListing(Object* shop, Object* listings, Object* hiddenBy, Object* item, const char* name);
bool contentOpen();
bool readyForFriends();

std::string idOf(Object* instance);
void savesEnter(bool host);
void savesTick(bool matched, bool settled);
void savesLeave();
void savesBefore();
bool savesReady();
int replaceForGood();

bool allow(const std::string& id);
void say(const std::string& text);
}
