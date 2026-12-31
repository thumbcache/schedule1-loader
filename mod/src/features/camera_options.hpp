#pragma once
#include <atomic>

namespace camera {
struct Options {
    std::atomic<float> foot{0}, sprint{12}, car{0}, seat{0}, held{0}, distance{2.2f}, look{1};
    std::atomic<int> key{'C'}, swap{'Z'};
    std::atomic<bool> leftSide{false}, returns{true}, outside{false}, inCar{false};
};
extern Options opt;
extern std::atomic<bool> dirty;
void loadOptions();
void saveOptions();
void drawSettings();
bool keyRow(const char* label, std::atomic<int>& key);
}
