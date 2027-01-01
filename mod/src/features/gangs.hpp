#pragma once
#include "crime.hpp"
#include "gangs_fight.hpp"
#include "module.hpp"
#include "npcs.hpp"
#include <atomic>
#include <memory>

namespace gangs {
struct Options {
    std::atomic<bool> on{true}, map{true}, holdups{true}, chases{true};
    std::atomic<int> rate{1}, key{'O'};
};
extern Options options;

struct Battle {
    bool on = false;
    int gang = 0, street = 0, standing = 0, total = 0;
};
struct Scare { int kind = 0, gang = 0, value = 0; float left = 0, held = 0; };
struct View {
    Board board;
    Battle battle;
    Scare scare;
    bool host = false, ready = false, waiting = false, open[regionCount] = {};
    int here = -1;
    float cash = 0;
};

struct Soul {
    Object* player = nullptr;
    Vec3 at;
    uint64_t who = 0;
    bool down = false, asleep = false, local = false;
};

const std::vector<Soul>& souls();
void meetSouls(const Frame& f);
float distanceTo(Vec3 at, const Soul** who = nullptr);
bool unseen(Vec3 at);
bool unseenNear(Vec3 goal, float least, float most, Vec3& found);
bool saving();
World lookAround(const Frame& f);
void readDeals(Board& b);
Loss takeFrom(int region);
void giveBack(const Loss& loss);
bool payCash(int amount);
float cashNow();
void notify(const News& n);
void forgetWorld();
void arm(Object* npc, int strength);
bool fighting(Object* npc);
void raiseGun(Object* npc);
void lowerGun(Object* npc);

void peopleTick(const Frame& f, Board& b, const World& w);
void clearPeople();
int peopleOut();
void ambushTick(const Frame& f, Board& b, const World& w);
void ambushClear();
void ambushForget();
Scare scareNow();
void hush(int gang);
Battle battleNow();
std::vector<std::pair<int, int>> peaceAsked();

void showMap(const Board& b, const World& w, bool wanted);
void clearMap();

void publish(const Board& b, const Battle& battle);
bool receive(Board& b, Battle& battle);
void clearShare();

void worldOpened(const std::string& key, unsigned long long worldTime);
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime);
void afterSave(const std::string& key, unsigned long long worldTime);

void list(const View& v, float shown);
void battleBar(const Battle& b);
void scareBar(const Scare& s);
void optionRows();
void act(const std::string& line);
void close();
}
