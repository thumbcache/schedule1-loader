#pragma once
#include "module.hpp"
#include <string>

namespace gameprompt {
bool show(const Frame& f, const std::string& text, float fill);
void step(const Frame& f, const std::string& text, bool click, float fill);
void clear();
}
