#include "casino_limits_core.hpp"
#include <algorithm>
#include <cmath>

namespace casino {
std::vector<int> stepsFor(float cash) {
    int most = std::isfinite(cash) ? (int)std::clamp(std::floor((double)cash), 10., (double)ceiling) : 10;
    std::vector<int> out;
    for (int ten = 10; ten <= ceiling; ten *= 10) {
        for (int part : {1, 2, 5})
            if ((long long)ten * part <= most) out.push_back(ten * part);
        if (ten > ceiling / 10) break;
    }
    if (out.back() < most) out.push_back(most);
    return out;
}

int nearest(const std::vector<int>& steps, float bet) {
    int best = 0;
    for (int i = 0; i < (int)steps.size(); i++)
        if (std::fabs((double)steps[(size_t)i] - bet) < std::fabs((double)steps[(size_t)best] - bet)) best = i;
    return best;
}

std::vector<int> slotBets(const std::vector<int>& own) {
    std::vector<int> out = own;
    for (int more : {250, 500, 1000, 5000, 10000, 50000, 100000, 500000, 1000000, 10000000})
        if (out.empty() || more > out.back()) out.push_back(more);
    return out;
}
}
