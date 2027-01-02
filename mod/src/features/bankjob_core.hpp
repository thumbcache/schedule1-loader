#pragma once
#include <cstdint>
#include <string>

namespace bankjob {
struct P { float x = 0, y = 0, z = 0; };
constexpr P base{57.12f, 0.5f, 64.08f};
inline P world(P in) { return {base.x + in.x, base.y + in.y, base.z + in.z}; }
inline P room(P at) { return {at.x - base.x, at.y - base.y, at.z - base.z}; }
bool indoors(P in);

enum Crew : unsigned { Hacker = 1, Cracker = 2, Muscle = 4, Driver = 8 };
struct Hand { Crew who; const char *name, *job; int price; };
extern const Hand hands[4];

constexpr int piles = 13, boxes = 10, rest = 7;
enum class Phase { Idle, Live, Hot, Spent };
struct State {
    Phase phase = Phase::Idle;
    int day = -999;
    unsigned crew = 0, luck = 1, piles = 0, boxes = 0;
    bool gate = false, vault = false;
    float alarm = -1, crack = -1, empty = 0;
    uint64_t owner[bankjob::piles + bankjob::boxes] = {};
    bool operator==(const State&) const = default;
};
struct Seen { int day = 0; bool open = false, near = true; };
enum class Happened { Nothing, Called, VaultOpen, Over };

bool rested(const State& s, int day);
bool hire(State& s, int which, int day);
int costOf(unsigned crew);
bool act(State& s, uint64_t who, const std::string& line, const Seen& e);
Happened step(State& s, const Seen& e, float dt);
int worth(const State& s, int loot);
uint64_t mine(const State& s, uint64_t me, uint64_t had);
P pileAt(int i);
P boxAt(const State& s, int i);
float boxYaw(const State& s, int i);

std::string pack(const State& s);
bool read(const std::string& text, State& out);
}
