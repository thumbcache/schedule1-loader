#pragma once
#include "fights_core.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "module.hpp"

namespace fights {
struct Options { std::atomic<bool> on{true}; };
extern Options options;

struct View {
    Board board;
    Ring ring;
    Bout bout;
    float cash = 0, health = 100, left = 0, right = 0;
    bool host = false, ready = false, open = false, people = false;
};

inline constexpr float ringX = -73.7f, ringY = -3.9f, ringZ = 136.2f;

void crowdTick(const Frame& f, bool wanted, const std::string& greeting);
bool crowdHere();
bool underway();
void cheer(bool loud);
bool cardAsked();
bool bringOut(const Bout& bout);
void startFight(const Bout& bout, Object* player);
void keepFighting(const Bout& bout, Object* player, float dt);
void readyStance(const Bout& bout, float dt);
void stopFight(bool lostToThem);
void afterFight(float dt);
void look(const Bout& bout, Eye& eye);
void healthOf(const Bout& bout, float& first, float& second);
void clearFighters(bool leave);
void clearPeople();
bool setTick(bool wanted, int clock);
void clearSet();
bool drawChalk(Object* parent, Vec3 centre);

void panel(const View& v, float shown);
void hud(const View& v);
void banner(const std::string& title, const std::string& line, float strength);
void act(const std::string& line);
void close();

void worldOpened(const std::string& key, unsigned long long worldTime);
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime);
void afterSave(const std::string& key, unsigned long long worldTime);
}
