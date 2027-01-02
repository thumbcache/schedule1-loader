#pragma once
#include "breakin_core.hpp"
#include <optional>

namespace breakin {
struct Side { float hinge = 0, latch = 0, sill = 0, skin = 0; V hip; };
std::optional<Side> sideOf(const std::string& body, const std::string& cabin);
Job carJob(Kind kind, const Side& side, use::Place car, float ground);
Job bedJob(Kind kind, use::Place bed, V feet, float high);
}
