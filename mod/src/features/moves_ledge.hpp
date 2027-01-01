#pragma once
#include "camera_cast.hpp"
#include "moves_math.hpp"

namespace moves {
bool findLedge(V feet, V way, float tall, float radius, Ledge& found);
bool inClosedProperty(V start, V end);
bool roomAt(V feet, float tall, float radius);
}
