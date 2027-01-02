#pragma once
#include "breakin_core.hpp"
#include <string>

namespace handwork {
enum class Move { None, Once, Swing, Squeeze, Throw, Lever, Feel };
struct Verb { std::string name; bool roomDoor = false, bar = false, panel = false; };
Move moveOf(const Verb& verb);
bool needsMouse(Move move);

struct Input { float x = 0, y = 0; bool left = false; };
struct Line { std::string text; bool click = false; };
enum Heard { Bite = 1, Opened = 2, Scrape = 4, Touch = 8, Creak = 16 };

constexpr int squeezes = 5;
constexpr float handWide = 0.011f, handHigh = 0.007f, latchNear = 0.004f, latchHold = 0.25f, seated = 0.7f;

struct Hand {
    Move move = Move::None;
    breakin::Kind kind = breakin::Kind::None;
    float seconds = 1, share = 0, press = 0, x = 0, y = 0, kick = 0;
    int done = 0, heard = 0;
    void begin(Move how, breakin::Kind what, float time, unsigned seed);
    void step(const Input& in, float dt);
    bool over() const { return share >= 1; }
    Line line() const;
    void show(breakin::Job& job) const;
    breakin::V latch() const { return spot; }

private:
    std::vector<breakin::Blow> hits;
    breakin::V spot;
    float last = 0, held = 0, turn = 0;
    bool away = false;
    void squeeze(const Input& in, float most);
    void swing(const Input& in, float most);
    void lever(const Input& in, float most, float dt);
    void feel(const Input& in, float most, float dt);
};

struct Signs { bool use = false, inReach = true, free = true, same = true, menu = false, hurt = false, escape = false, refused = false; };
enum class End { Idle, Working, Stopped, Done };
struct Session {
    Hand hand;
    bool on = false, let = false;
    void begin(Move how, breakin::Kind what, float time, unsigned seed);
    void again();
    End step(const Signs& signs, const Input& in, float dt);
    void stop() { on = false; }
    bool holdsLook() const { return on && needsMouse(hand.move); }
};
}
