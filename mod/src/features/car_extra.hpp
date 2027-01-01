#pragma once
#include "module.hpp"
#include <string>

namespace cars::extra {
void install();
void share();
void step(const Frame& f);
bool everyone();
std::string codeOf(Object* vehicle);
}
