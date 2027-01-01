#pragma once
#include "club_core.hpp"
#include "club_door.hpp"
#include "module.hpp"

namespace club {
struct Options { std::atomic<bool> on{true}, music{true}, moving{true}; };
extern Options options;

inline constexpr Vec3 floorAt{-52, -3.97f, 157}, streetAt{-42.3f, -3.85f, 157}, entryAt{-45.6f, -3.95f, 157};
inline bool within(Vec3 p) { return p.x > -60 && p.x < -44.1f && p.z > 152.1f && p.z < 161.9f && p.y > -4.8f && p.y < 0.2f; }

struct Drink { const char *name, *item; int price, sips, proof; };
struct Asked { int buyer = -1, drink = -1; int price = 0; std::string goods; };

void peopleTick(const Frame& f, const Night& n, bool wanted);
bool peopleHere();
bool troubled();
Asked asked();
const Drink& drinkOf(int i);
float bouncerAway(Vec3 from, bool& looks);
void buyerSays(int buyer, const std::string& line);
void bouncerSays(const std::string& line);
void barSays(const std::string& line);
void clearPeople();

bool setTick(bool wanted, float seconds);
void clearSet();

void worldOpened(const std::string& key, unsigned long long worldTime);
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime);
void afterSave(const std::string& key, unsigned long long worldTime);
}
