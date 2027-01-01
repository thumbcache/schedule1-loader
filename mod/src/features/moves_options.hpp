#pragma once
#include <atomic>

namespace moves {
struct Options {
    std::atomic<bool> gaits{true};
    std::atomic<bool> slide{true}, climb{true}, hands{true}, tackle{true};
    std::atomic<float> tilt{1}, chance{0.6f};
};
extern Options opt;
struct Rule { bool on = false; float chance = 0; };
extern std::atomic<bool> hosting, ruled;
extern std::atomic<float> hostChance;
void loadOptions();
void saveOptions();
void drawSettings();
Rule ruleNow(bool host);
}
