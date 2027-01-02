#pragma once
#include "frame.hpp"
#include "use_math.hpp"

namespace cardoor {
constexpr int driver = -1;
bool open(Object* vehicle, int side, bool wanted);
struct Stash { float open = 0, taken = 0; const char* thing = nullptr; bool boot = false; };
bool stash(Object* vehicle, const Stash& now);
bool gloveAt(Object* vehicle, use::V& out);
float openness(Object* vehicle, int side);
struct Shape;
bool busy(Object* vehicle);
Object* bodyOf(Object* vehicle);
bool shapeOf(Object* mesh, Shape& out);
Object* meshFrom(const Shape& s);
}
