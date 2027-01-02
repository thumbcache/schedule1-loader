#pragma once

namespace ambulance {
enum class Phase { Load, Coming, Walk, Treat, Back, Leaving, Over };
enum class Act { None, Drive, GetOut, Kneel, Heal, Return, Board, DriveOff, End };
struct Eye {
    bool van = true, standing = true, aboard = false, driving = true, there = false, hidden = false, danger = false, patient = true;
    float away = 1e9f, speed = 0, watcher = 0;
};
struct Run { Phase phase = Phase::Load; float clock = 0, still = 0; bool healed = false; };
Act step(Run& r, const Eye& e, float dt);

constexpr float treatTime = 11;
struct Call { float away = 1e9f, age = 0, delay = 20; bool dead = false, inside = false; };
bool due(const Call& c);
float delayOf(unsigned luck);
}
