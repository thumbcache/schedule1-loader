#pragma once
#include <cstdint>
#include <string>

namespace cashtruck {
enum class Phase { Away, Load, Drive, Wait, Fight, Down, Open, Leaving };
enum class Act { None, Go, Stop, GetOut, Won, DriveOff, End };
constexpr int bags = 4, crew = 3;

struct Eye { bool truck = true, aboard = false, driving = true, hidden = false; int standing = crew; float away = 1e9f, speed = 0, watcher = 0; bool struck = false, stops = true; };
struct Run { Phase phase = Phase::Load; float clock = 0, still = 0; };
Act step(Run& r, const Eye& e, float dt);

bool comes(int day, int clock, int last);
int bagWorth(int bag, unsigned luck);

struct Shared {
    int truck = -1;
    Phase phase = Phase::Away;
    int left = 0;
    unsigned luck = 0;
    uint64_t owner[bags] = {};
    bool operator==(const Shared&) const = default;
};
std::string pack(const Shared& s);
Shared read(const std::string& text);
bool takeBag(Shared& s, int bag, uint64_t who = 0);
int mine(const Shared& s, uint64_t me, int had);
inline bool there(const Shared& s, int bag) { return bag >= 0 && bag < bags && (s.left >> bag & 1); }
}
