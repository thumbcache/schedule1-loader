#pragma once
#include "boards_core.hpp"
#include "glass_break.hpp"
#include <atomic>

namespace panes {
struct BoardOptions { std::atomic<bool> on{true}; std::atomic<int> days{2}; };
extern BoardOptions boardOptions;

struct Eye { Vec3 at, look, body; bool aims = false; };
std::vector<Eye> watchers(const Pose& own, Object* me);
bool watched(Body& b, int site, const std::vector<Eye>& eyes);
bool keeperIn(const Site& site);

void describe(Site& site, const std::string& path);
void board(Body& b, int site);
bool wooden(const Site& site);
void dressBoards(Body& b, int owner);
void dropBoards(Body& b, int site, Vec3 push);
void tendBoards(Vec3 eye, float dt);
void clearBoards();

void restoreBoards(const std::vector<int>& base);
void closeBoardBook();
}
