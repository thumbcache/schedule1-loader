#pragma once

namespace pizza {
enum class Phase { Load, Coming, Walk, Ring, Back, Leaving, Over };
enum class Act { None, Drive, GetOut, Knock, Return, Board, DriveOff, End };
struct Eye { bool car = true, standing = true, aboard = false, driving = true, there = false, hidden = false; float away = 1e9f, speed = 0, watcher = 0; };
struct Round { Phase phase = Phase::Load; float clock = 0, still = 0; };
Act step(Round& r, const Eye& e, float dt);
bool open(int clock);
float pause(int clock, unsigned luck);
}
