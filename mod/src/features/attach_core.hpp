#pragma once
#include "attach.hpp"
#include "gun_profile.hpp"
#include <array>
#include <string>
#include <vector>

namespace attach {
enum Slot { Sight, Muzzle, Magazine, Grip, Laser, Stock, Finish, SlotCount };
extern const char* const slotNames[SlotCount];

struct Part {
    const char *id, *name, *about, *icon;
    Slot slot;
    char letter;
    float price;
    bool rare;
    Effect effect;
};
const std::vector<Part>& parts();
const Part* partOf(const std::string& id);
const Part* partOf(Slot slot, char letter);

struct Look { char letter; const char* mesh; float up = 0, rear = 0; };
struct Seat {
    const char* gun;
    Slot slot;
    const char* node;
    float at[3];
    float roll;
    const char* rest;
    std::vector<Look> looks;
    std::vector<const char*> hides;
    int rounds = 0;
    float reach = 0;
};
const std::vector<Seat>& seats();
const Seat* seatOf(const std::string& gun, Slot slot);
const Look* lookOf(const Seat& seat, char letter);
bool fits(const std::string& gun, const Part& part);

struct Build {
    std::string gun;
    std::array<char, SlotCount> has;
    Build() { has.fill('0'); }
    bool bare() const;
};
Build read(const std::string& id);
std::string write(const Build& build);
bool valid(const Build& build);
std::vector<const Part*> partsIn(const Build& build);
Effect sum(const Build& build);

struct Numbers {
    int magazine = 0;
    float damage = 0, minSpread = 0, maxSpread = 0, range = 0, aimTime = 0, reload = 0;
    GunProfile feel;
};
Numbers with(Numbers bare, const Effect& effect);

struct Skin {
    const char *gun, *folder;
    float metal[3], furniture[3];
    bool wood;
};
const std::vector<Skin>& skins();
const Skin* skinOf(const std::string& gun);

struct Layer {
    bool on = false, paint = false;
    float r = 1, g = 1, b = 1, smooth = 1;
};
struct Coat { char letter; bool wood; Layer metal, furniture; };
const Coat* coatOf(char letter);
Layer over(const Layer& wanted, const float (&bare)[3]);

struct Joint { const char* node; float at[3], turn[4]; };
const Joint* jointOf(const char* node);
struct Placed { float at[3], turn[4]; };
Placed placedOn(const char* node, const float (&at)[3], float roll);
}
