#pragma once
#include <map>
#include <string>
#include <vector>

namespace fines {
enum class Phase { Clear, Noticed, Stopped, Fleeing };
enum class Event { None, Stop, Paid, Flee, Over };

struct Sight {
    bool open = false, drinking = false, seen = false, wanted = false;
    float abv = 0, distance = 0;
};
struct Case {
    Phase phase = Phase::Clear;
    float notice = 0, left = 0, grace = 0, since = 0;
    int serial = 0, amount = 0, count = 0, day = 0;
};
struct Record { int count = 0, day = 0; };
using Book = std::map<std::string, Record>;

inline constexpr float sightRange = 18, patience = 20, runAway = 9;
inline constexpr int forgetDays = 3;

int amountOf(float abv, bool drinking, int count, float factor);
int countOn(const Record& record, int day);
Event step(Case& c, const Sight& s, float moved, int day, float factor, float dt);
Event answer(Case& c, bool paid);

struct Notice {
    std::string code;
    Phase phase = Phase::Clear;
    int serial = 0, amount = 0;
    float abv = 0;
    bool operator==(const Notice&) const = default;
};
std::string pack(const std::vector<Notice>& notices);
std::vector<Notice> unpack(const std::string& text);

struct Bill { float cash = 0, bank = 0; bool ok = false; };
Bill split(int amount, float cash, float bank);

std::string encode(const Book& book);
Book decode(const std::string& text);
}
