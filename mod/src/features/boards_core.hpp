#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace boards {
constexpr int hour = 60, dayLong = 1440, dawn = 7 * hour, dusk = 21 * hour;
constexpr int shopWait = 3 * hour, homeWait = 2 * hour, mostDays = 7, mostKept = 4000;

enum class Kind { Thing, Home, Shop };
enum class Stage { Whole, Cracked, Broken, Boarded };
struct Rules { bool on = true; int days = 2; };
struct Pane {
    Kind kind = Kind::Thing;
    Stage stage = Stage::Whole;
    int since = 0;
    bool shut = false;
};
struct Moment { int now = 0; bool open = true, watched = false; };

struct Owner { Kind kind = Kind::Home; const char* shop = nullptr; };
Owner ownerOf(const std::string& path);
bool isDoor(const std::string& path);

bool daytime(int now);
int nextMorning(int since);
void notice(Pane& pane, const Moment& moment);
bool due(const Pane& pane, const Moment& moment, const Rules& rules);
Stage next(const Pane& pane, const Moment& moment, const Rules& rules);

struct Clock {
    int now = 0, calm = 0;
    bool known = false;
    bool read(int minutes);
};
void settle(Pane& pane, int now);

struct Spot { float x = 0, y = 0, z = 0; };
struct Mark { uint8_t x = 0, y = 0; bool shot = false; };
struct Kept {
    int pane = 0;
    Spot at;
    Stage stage = Stage::Broken;
    int since = 0;
    bool shut = false;
    std::vector<Mark> marks;
};
std::string pack(const std::vector<Kept>& all);
bool unpack(const std::string& text, std::vector<Kept>& all);
enum class Sight { Never, Free, Always };
Sight sightOf(float away, bool aims, float facing);
int locate(const Kept& one, const std::vector<Spot>& panes);
}
