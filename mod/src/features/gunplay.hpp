#pragma once
#include "gun_profile.hpp"
#include "gunplay_math.hpp"
#include <atomic>

namespace gunplay {
struct Options {
    std::atomic<bool> on{true}, marks{true}, automatic{true}, hip{true}, flipUp{false}, flipSide{false}, drop{true};
    std::atomic<float> strength{1}, recoil{1}, sway{1}, bob{1}, zoom{14}, shake{1};
    std::atomic<float> crossSize{1};
    std::atomic<int> inspect{'X'}, crossStyle{1};
};
extern Options opt;

enum Mark { MarkHit, MarkHead, MarkKill };
enum CrossStyle { CrossDot, CrossSmall, CrossGame, CrossOff };
struct View {
    bool cross = false;
    float fade = 1, spread = 0;
};
void show(const View& view);
void mark(Mark kind);
void demoView();

feel::V tweakOf(const std::string& itemId);
void loadOptions();
void saveOptions();
void drawView();
void drawSettings();
bool demoOpen();
void closeDemo();
}
