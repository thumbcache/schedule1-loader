#pragma once
#include <string>

namespace parked {
inline std::string codeOf(const std::string& name) {
    static constexpr const char* known[][2] = {{"Sedan", "hounddog"}, {"SUV", "bruiser"}, {"Pickup", "dinkler"}, {"Coupe", "cheetah"}, {"Shitbox", "shitbox"}, {"Van", "veeper"}};
    std::string n = name.substr(0, name.find('('));
    while (!n.empty() && n.back() == ' ') n.pop_back();
    for (auto& k : known)
        if (n == k[0]) return k[1];
    return "";
}
struct Axle { int front = 0, rear = 0; };
inline Axle axleOf(const std::string& part) {
    if (part == "FrontAxlePosition") return {2, 0};
    if (part == "RearAxlePosition") return {0, 2};
    if (part.size() < 3 || (part[part.size() - 3] != '_' && part[part.size() - 3] != ' ')) return {};
    std::string end = part.substr(part.size() - 2);
    return {end == "FL" || end == "FR", end == "RL" || end == "RR"};
}
enum class Step { Wait, Swap, Back };
struct Now { bool real = false, there = true, touched = false, freshDay = false; float away = 999; };
inline Step stepOf(const Now& n) {
    if (!n.real) return n.away < 62 && n.away > 20 && !n.touched ? Step::Swap : Step::Wait;
    if (n.touched) return n.freshDay && n.away > 110 ? Step::Back : Step::Wait;
    return n.away > 110 ? Step::Back : Step::Wait;
}
}
