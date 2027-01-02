#pragma once
#include "breakin_core.hpp"
#include "insides_core.hpp"

namespace safes {
using use::V;
struct Safe { int room = -1, key = 0; V floor; float yaw = 0; };
struct Line { std::string room; places::Spot at; float yaw = 0; };
constexpr float dialX = -0.055f, handleX = 0.105f, knobY = 0.44f, hingeX = -0.263f, front = 0.25f, latchX = 0.245f;

std::vector<Line> read(const std::string& text);
std::vector<Safe> placed(const std::vector<Line>& lines, const std::vector<insides::Inside>& rooms);
use::Place placeOf(const Safe& s);
breakin::Job jobAt(const Safe& s, breakin::Kind kind, float floor);
bool touches(const Safe& s, const breakin::Job& job);
float grinderTurns(const breakin::Job& job, float share, float time);
}
