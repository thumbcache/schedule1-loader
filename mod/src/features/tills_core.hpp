#pragma once
#include "breakin_core.hpp"
#include "insides_core.hpp"
#include "robbery_core.hpp"

namespace tills {
using use::V;
struct Till { int shop = -1, key = 0; V base; float yaw = 0; };
struct Line { std::string place; places::Spot at; float yaw = 0; };

std::vector<Line> read(const std::string& text);
std::vector<Till> placed(const std::vector<Line>& lines, const std::vector<insides::Inside>& rooms);
use::Place placeOf(const Till& t);
breakin::Job jobAt(const Till& t, float floor);
bool touches(const Till& t, const breakin::Job& job);
bool inFront(const Till& t, V feet);
int takenAt(float seconds);
}
