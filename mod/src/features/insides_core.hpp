#pragma once
#include "loot_types.hpp"
#include "places_core.hpp"

namespace insides {
struct Goods { const char *kind, *text; float seconds; int least, most, rest, alarm; };
struct Take { const Goods* goods = nullptr; robbery::Spot at; };
struct Leaf { places::Spot hinge; float yaw = 0, swing = 90; std::string paint; };
struct Inside {
    places::Place place;
    std::string root;
    std::vector<std::string> hide, away;
    std::vector<Take> takes;
    std::vector<Leaf> leaves;
    std::vector<places::Spot> off;
    places::Spot door, doorSize{1, 2, 1};
    places::Area span;
    places::Spot front;
    int opens = 0, closes = 2400, home = -1;
    bool shared = false, glow = false;
};
constexpr int step = 100, mostTakes = 99;
std::vector<Inside>& rooms();
const Goods* goodsOf(const std::string& kind);
bool parse(std::istream& in, Inside& out);
bool openAt(const Inside& room, int minute);
bool within(const Inside& room, places::Spot feet);
places::Spot outward(const Inside& room);
bool indoors(const Inside& room, places::Spot feet);
const Take* takeOf(int key);
int keyOf(int room, int take);
int roomOf(int home);
int behind(robbery::Spot pane, robbery::Spot normal, bool listed = false);
bool hides(const Inside& r, const std::string& above, const std::string& name);
bool rested(const robbery::Ledger& l, int key, int day);
bool forced(const robbery::Ledger& l, int room, int day);
int aimed(const robbery::Ledger& l, robbery::Spot eye, robbery::Spot way, int day, int minute);
void tidy(robbery::Ledger& l, int day);
}
