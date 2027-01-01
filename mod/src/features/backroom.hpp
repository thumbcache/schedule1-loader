#pragma once
#include "backroom_core.hpp"
#include "club_door.hpp"
#include "module.hpp"

namespace backroom {
struct Options { std::atomic<bool> on{true}; };
extern Options options;

inline constexpr Vec3 roomAt{10.75f, 0.9f, 88}, hallAt{13.5f, 0.95f, 91.95f}, insideAt{11.6f, 0.96f, 90.0f};
inline bool within(Vec3 p) { return p.x > 8.6f && p.x < 14.4f && p.z > 85.1f && p.z < 90.8f && p.y > 0.3f && p.y < 3.8f; }

struct View {
    Table table;
    Hand last;
    int paid = 0;
    float cash = 0, since = 0;
    bool settled = false;
};
inline constexpr float turnTime = 0.55f;
inline float revealTime(const Hand& h) { return 0.5f + turnTime * (float)h.house.size(); }

void panel(const View& v, float shown);
void act(const std::string& line);
void close();

bool setTick(bool wanted);
void clearSet();
bool roomUp();
void hookTables();

void worldOpened(const std::string& key, unsigned long long worldTime);
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime);
void afterSave(const std::string& key, unsigned long long worldTime);
void tableWon(float profit);
}
