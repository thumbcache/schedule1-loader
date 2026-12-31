#pragma once
#include "game.hpp"
#include "glass.hpp"
namespace look {
glass::Look build(const Settings& s, float hour, bool deep);
bool any(const Settings& s, bool deep);
bool deep(const Settings& s);
extern const std::vector<const char*> packAbout;
extern const char* const qualityNames[5];
}
