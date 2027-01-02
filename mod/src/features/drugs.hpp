#pragma once
#include <string>
#include <vector>

struct Object;

namespace drugs {
enum class Family { Plain, Vial, Blotter, Pill, Ketamine, Hash, Dmt, Edible, Vape, Coke, Heroin, Crack };
struct Look {
    Family family = Family::Plain;
    int art = -1;
    bool operator==(const Look&) const = default;
};
struct Art { const char *id, *name, *first, *second; };
struct Kind { Family family; std::string root, icon, about, feel; std::vector<Art> arts; };

const Art& art(int index);
int artCount();
Look lookOf(const std::string& productId);
Look mixed(const std::string& productId, const std::string& mixerId);
std::string prefixOf(const Look& look);
bool strain(const std::string& productId);
std::string idOf(Object* definition);

const Kind* kindOf(Family family);
const Art& variant(const Look& look);
int variantOf(Family family, int pair);
inline bool keepsLook(Family f) { return f == Family::Coke || f == Family::Heroin || f == Family::Crack; }
Look otherLook(const std::string& productId);
Look entered(const std::string& productId, const std::string& mixerId, bool always = false);

bool allowed();
bool strainsOn();
bool newDrugsOn();

void hookMixing();
void resetMixing();
const Look* pending();

void hookLooks();
void hookModels();
void dressKind(Object* setter, const Look& look, const char* field);
Object* transformOf(Object* component);
Object* objectOf(Object* component);
std::string nameOf(Object* object);
Object* litMaterial();
Object* prepared(Object* anchor, const std::string& wanted, bool* any = nullptr);
std::string iconOf(const Look& look);

void hookHarvest();
Object* grow(const std::string& strainId);
}
