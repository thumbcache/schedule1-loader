#pragma once
#include "bar_core.hpp"
#include "module.hpp"
#include <atomic>
#include <memory>

struct Vec3;

namespace bar {
struct Options { std::atomic<bool> on{true}; std::atomic<int> key{'G'}; };
extern Options options;

struct Seen { std::string drink, state; float left = 0; bool have = false, waiting = false; };
struct View {
    bool open = false, host = true, hours = true, people = true;
    int today = 0, served = 0, walked = 0;
    float taken = 0, takenToday = 0;
    std::string place, note;
    std::vector<Seen> guests;
};
enum class Act { Toggle, Mix, Move, GiveBack };
struct Hint { bool shown = false, good = true; std::string line, keys; };

std::shared_ptr<const View> view();
void act(Act a);
Hint hint();
bool pageOpen();
void openPage();
void closePage();
void drawPage();
void drawHint(const Hint& h);

struct Check { bool ok = false; std::string why, site; Counter spot; };
std::string siteAt(Vec3 at);
std::string siteName(const std::string& code);
bool owns(const std::string& code);
Check aim(const Frame& f, int turned);
void ghost(const Check* c);
void show(const State& s, Vec3 me, int hidden);
int usedCounter();
void hideAll();
bool pathTo(const Counter& c, Vec3& start);

void worldOpened(const std::string& key, unsigned long long worldTime);
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime);
void afterSave(const std::string& key, unsigned long long worldTime);

void guestsTick(State& s, const Now& now, float dt);
void guestsLeave();
const Room& room();
bool holdsDrink(const std::string& id);
bool canServe();
}
