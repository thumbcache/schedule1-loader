#pragma once
#include "robbery_core.hpp"
#include <algorithm>
#include <cmath>

namespace locks {
using robbery::Spot;
enum Kit { Bar = 1, Picks = 2, Smith = 4, Pliers = 8, Grinder = 16 };
struct Tool { const char* id; int bit; };
extern const std::vector<Tool> tools;

enum class Game { None, Pins, Dial };
constexpr int mistakes = 3, shutterKeys = 90000, cameraKeys = 91000;

bool strongShop(int shop);
bool strongHome(int home);
bool strongRoom(const std::string& id);
bool shuttered(int shop);

struct Plan {
    bool free = true;
    std::string text, verb;
    Game game = Game::None;
    bool strong = false;
};
Plan doorOf(int kit, bool strong, const std::string& force, const std::string& pick);
Plan safeOf(int kit, bool strong);
Plan shutterOf(int kit);

struct Gate { int key = 0; Spot at; float yaw = 0, width = 1.3f; int shop = -1, room = -1; };
std::vector<Gate> gates();
constexpr Spot shackle{0.026f, 0.535f, 0.06f};
Spot shackleOf(const Gate& g);
struct Eye { int key = 0; Spot at; float yaw = 0; int shop = -1, room = -1, home = -1; bool inside = false; };
std::vector<Eye> eyes();
bool sees(const Eye& e, Spot body);
bool doneToday(const robbery::Ledger& l, int key, int day);
void mark(robbery::Ledger& l, int key, int day);
constexpr int blinded = 500;
bool act(robbery::Board& b, const robbery::World& w, uint64_t who, const std::string& verb, int key, const robbery::Deed& d);

struct Play {
    Game game = Game::None;
    bool strong = false;
    unsigned seed = 1;
    int set = 0, misses = 0;
    float lift = 0, at = 0, turn = 0;
    bool holding = false, out = false;
    int steps() const;
    float target(int step) const;
    float slack() const;
    float heat() const;
    bool open() const { return set >= steps(); }
    bool broken() const { return misses >= mistakes; }
    bool over() const { return open() || broken(); }
    void pins(float dt, bool hold);
    void dial(float dt, float way, bool press);
};
}
