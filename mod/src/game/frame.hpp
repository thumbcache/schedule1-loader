#pragma once
#include "il2cpp.hpp"
namespace frame {
enum Event { EventScene, EventDepth, EventHands };
void install();
std::vector<Object*> findAll(Class* type);
}
