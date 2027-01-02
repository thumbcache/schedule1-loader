#pragma once
#include "moves_body.hpp"
#include <string>

struct Object;
struct Frame;

namespace moves {
void chase(Object* officer, float seconds);
bool lying();
bool caught();
void drawRules();

enum class Act { None, Slide, Climb, Vault, Fall, Work };
struct Doing {
    Act act = Act::None;
    use::Place root;
    float time = 0, lean = 0, height = 0, distance = 0.42f, top = 0, rung = 0.3f, reach = 0, risen = 0, share = 0, down = 0, dip = 0, sill = 0, beyond = 0, ground = 0;
    Figure figure;
    int tool[2] = {-1, -1};
    int over = 0;
    bool window = false;
};
const Doing& doing();

struct Task {
    Figure figure;
    use::Place root;
    use::V stand, lean, focus;
    float gaze = 0, wide = 50;
    int tool[2] = {-1, -1};
    bool hold = false, first = false;
    std::string shared;
};
void work(const Task& task);
void rest();
bool free();
use::V feetNow();

struct Gap { bool any = false; use::V at, way, landing; };
Gap windowAhead();
void climbIn();
void jolt(float down, float side, float roll);
void walkNotIn();

struct Helper {
    bool (*read)(const std::string& text, float seconds, Doing& out) = nullptr;
    void (*hold)(Object* owner, const int (&tool)[2], Object* const (&hand)[2], float shown) = nullptr;
};
void help(const Helper& helper);
}
