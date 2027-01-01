#pragma once
#include <vector>

namespace casino {
inline constexpr int ceiling = 50000000;
std::vector<int> stepsFor(float cash);
int nearest(const std::vector<int>& steps, float bet);
std::vector<int> slotBets(const std::vector<int>& own);
}
