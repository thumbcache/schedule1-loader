#pragma once
#include <string>

namespace worklines {
std::string coins(int style, float seconds);
std::string till(float seconds);
std::string safe(bool scooping, float share);
std::string grinder(bool jammed, float spin, float press, int ringsLeft, bool safe);
std::string stop(const std::string& verb);
std::string pins(bool holding, bool strong);
std::string dial(float heat);
std::string window(bool car);
}
