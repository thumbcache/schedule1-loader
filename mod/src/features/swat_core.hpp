#pragma once

namespace swat {
enum class Phase { Load, Coming, Out, Back, Leaving, Over };
enum class Act { None, Drive, GetOut, GoBack, DriveOff, End };
constexpr int menMost = 6, vansMost = 2, fullLevel = 4;
constexpr float patience = 15, rest = 240;

struct Alarm {
    float heat = 0, wait = 0;
    bool step(int level, float dt);
};
struct Eye {
    bool van = true, wanted = true, driving = false, hidden = false;
    int standing = 0, aboard = 0;
    float away = 1e9f, speed = 0, target = 0, watcher = 0;
};
struct Squad {
    Phase phase = Phase::Load;
    float clock = 0, still = 0, asked = 0, lost = 0;
};
Act step(Squad& s, const Eye& e, float dt);
int vans(int bounty, int room, int seats);
}
