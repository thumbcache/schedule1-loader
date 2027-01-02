#pragma once
#include "crime.hpp"
#include "module.hpp"
#include "police_core.hpp"
#include <memory>

namespace crime {
struct Options { std::atomic<bool> enabled{true}, roadblocks{true}, bounties{true}, plain{true}, swat{true}, heli{true}; std::atomic<int> key{'L'}; };
extern Options options;

struct Suspect {
    Object* player = nullptr;
    std::string code;
    Vec3 at;
    int level = 0;
    bool arrested = false, away = false, inCar = false, home = false;
};
struct Look { bool open = false, ready = false, host = false, paying = false; int bounty = 0, level = 0; float balance = 0; std::string note; };

inline Spot spot(Vec3 v) { return {v.x, v.y, v.z}; }
inline Vec3 vec(Spot s) { return {s.x, s.y, s.z}; }
Vec3 placeOf(Object* component);
std::string codeOf(Object* player);
std::vector<Suspect> suspects();
const Suspect* suspectOf(const std::vector<Suspect>& all, const std::string& code);
bool sees(Object* person, Vec3 point);
bool notices(Object* officer, const Suspect& s);

void wanted(Object* player, int level, Deed deed, Vec3 at);
void hold(Object* player, float dt);
bool dispatch(Object* player, int officers, Vec3 at);
void guide(float dt);
bool startSearch(const Search& search, int officers);
void searchTick(const std::vector<Suspect>& all, bool busy, float dt);
int roadblock(Vec3 at, int count, const std::vector<Suspect>& all);
void blocksTick(const std::vector<Suspect>& all, float dt);
void sendHome();

void open(const Case& c);
void plainTick(const Frame& f, const std::vector<Suspect>& all, float dt);
void plainLeave();
void take(const Call& call);
int bountyOf(const std::string& code);
void raise(const std::string& code, int amount, const std::string& why);
void tell(const std::string& code, const std::string& text);

uint64_t lobby();
void publish(const Shared& shared);
bool receive(Shared& shared);
void request(const Request& r);
std::vector<std::pair<std::string, Request>> requests();
void clearShare();

void panel(const Look& look, float shown);
void optionRows();
void pay(int amount);
void close();
}

namespace police {
void worldOpened(const std::string& key, unsigned long long worldTime);
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime);
void afterSave(const std::string& key, unsigned long long worldTime);
}
