#pragma once
#include "cardoor_core.hpp"

namespace boot {
using cardoor::Corner;
using cardoor::Shape;
using use::V;
enum class Hang { Up, Down, Left, Right, Twin };
struct Lid {
    const char* code;
    Hang hang;
    V low, high, pivot;
    float slim, wide;
    const char *part, *twin;
    V floor, room;
    bool cut() const { return !part; }
};
extern const std::vector<Lid> lids;
const Lid* lidOf(const std::string& code);
use::Q turned(const Lid& lid, float open, bool twin = false);
V edgeOf(const Lid& lid, V pivot);
V gripAt(const Lid& lid, V pivot, float open);

struct Carved { Shape body, lid, lining, tub; V pivot, floor, room; float rear = 0; int dropped = 0; };
Carved carve(const Shape& whole, const Lid& lid, const std::vector<bool>& stays = {}, const std::vector<bool>& clear = {});
Lid fitted(const Lid& lid, const Carved& made);

enum class Load { Junk, Cash, Goods };
struct Laid { const char* model; V at; float turn = 0, high = 0; bool prize = false; };
std::vector<Laid> trunk(int seed, const Lid& lid, Load load);
std::vector<Laid> glovebox(int seed, Load load);
bool bare(int seed);
}
