#pragma once
#include "game.hpp"
#include "garage_core.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include <atomic>
#include <memory>

namespace garage {
struct Options { std::atomic<bool> dealer{true}, shop{true}, damage{true}, chop{true}; };
extern Options options;
struct Rules { bool shop = false, damage = false, chop = false, dealer = false; };
Rules rulesNow();

void hookDealer();
void dealerEnter(bool host);
void dealerLeave();

Object* transformOf(Object* component);
Vec3 placeOf(Object* component);
float apart(Vec3 a, Vec3 b);
std::string guidOf(Object* vehicle);
int numberOf(Object* vehicle);
bool ownedCar(Object* vehicle);
std::vector<Object*> vehicles();
Car carOf(Object* vehicle);
int paintOf(Object* vehicle);

void fit(Object* vehicle, const Car& car);
void release(Object* vehicle);
void fitLeave();

void hookDamage();
void struck(Object* vehicle, float change);
struct Bent { il::Held filter, was, copy; };
void dentsOn(Object* vehicle, const Car& car, std::vector<Bent>& bent);

void hookSearch();
bool hiddenSlot(Object* vehicle, int slot);
void trunkText(Object* vehicle, const Car& car);

struct Ask { uint64_t who = 0; std::string kind; int vehicle = -1, work = 0, level = 0; float price = 0; };
void ask(const Ask& ask);
std::vector<Ask> asked();
void reply(uint64_t who, const std::string& text);
bool answer(std::string& text);
void share(const std::string& cars);
bool shareable();
bool receive(std::string& cars);
void clearShare();

struct View {
    bool open = false, ready = false, sale = false, good = true;
    std::string name, note;
    int vehicle = -1, slots = 0;
    Car car;
    float balance = 0, worth = 0, price = 0;
    int work = -1, level = -1;
};
View view();
void press(const std::string& kind, int work, int level, float price);
void show(int work, int level);
void closeScreen();
void driveTick(const Frame& f);
void driveLeave();
bool driveBusy();
void orbit(float x, float y, float zoom);
void openScreen(Object* vehicle, bool sale);
void draw();

void chopTick(const Frame& f);
void chopLeave();
Scrap lookAt(Object* vehicle);
float worthOf(Object* vehicle);
std::string titleOf(Object* vehicle);

void worldOpened(const std::string& key, unsigned long long worldTime);
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime);
void afterSave(const std::string& key, unsigned long long worldTime);
}
