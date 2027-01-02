#pragma once
#include "breakin_core.hpp"
#include "insides_core.hpp"

namespace coins {
using use::V;
struct Pot { int key = 0, style = breakin::Jar; V base; float yaw = 0; bool plain = false; };
struct Line { std::string place, surface; places::Spot at, was; float yaw = 0; int style = breakin::Jar; bool tips = false; };
constexpr int nothing = -1;
constexpr float gap = 0.44f;

std::vector<Line> read(const std::string& text);
std::vector<Pot> placed(const std::vector<Line>& lines, const std::vector<insides::Inside>& rooms);
std::vector<int> bare(const std::vector<Pot>& pots, const std::vector<insides::Inside>& rooms);
V aimAt(const Pot& p);
use::Place placeOf(const Pot& p);
breakin::Job jobAt(const Pot& p, float floor);
breakin::Job lying(const Pot& p);
bool touches(const Pot& p, const breakin::Job& job);
bool inFront(const Pot& p, V feet);
const char* textOf(int style);
V fallAt(V from, V to, float time, int n);
enum class Cue { None, Twist, LidOff, Lift, Pour, SetDown, Open, Pull, Dig, Drop };
struct Beat { float at; Cue cue; };
std::vector<Beat> beatsOf(int style);
}
