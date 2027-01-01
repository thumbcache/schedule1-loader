#pragma once
#include "garage_core.hpp"

namespace garage {
enum class Stage { Out, Entering, Inside, Leaving };
enum class Event { None, Refuse, Fade, Park, Release, Abort };
constexpr float spotReach = 3.6f, armReach = 7, fadeFor = 0.45f;

struct Visit { Stage stage = Stage::Out; bool armed = false; float clock = 0; };
struct Seen { bool driving = false, allowed = true, close = false; float away = 1e9f; };
Event step(Visit& visit, const Seen& seen, float dt);

struct Point { float x = 0, y = 0, z = 0; };
struct Shot { float yaw = 0, pitch = 0, distance = 0, height = 0; };
Shot shotOf(Work work);
void turnShot(Shot& shot, float yaw, float pitch, float zoom);
void ease(Shot& now, const Shot& want, float dt);
Point eyeOf(Point middle, float carYaw, const Shot& shot);
struct Room { Point middle; float yaw = 0, wide = 0, deep = 0, high = 0; };
Room shopRoom();
bool insideRoom(const Room& room, Point p, float margin);
Point holdIn(const Room& room, Point p, float margin);

Car trialOf(const Car& own, int work, int level);
}
