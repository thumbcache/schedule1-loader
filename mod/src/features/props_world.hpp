#pragma once
#include "frame.hpp"
#include "use_math.hpp"
#include <string>

namespace props {
Object* make(Object* parent, const std::string& name);
Object* skin(const std::string& sheet, float r = 1, float g = 1, float b = 1);
Object* anchor(const char* name, use::Place at);
void put(Object* thing, use::Place at);
void set(Object* thing, use::Place at);
void show(Object* thing, bool on);
void drop(il::Held& held);
}
