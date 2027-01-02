#pragma once
#include "breakin_core.hpp"
#include "cartheft_core.hpp"

struct Object;

namespace cartheft {
struct View { bool shown = false; Wiring wiring; float alarm = 0; int pulse = 0; };
void wirePanel(const View& v, float shown);
void pick(int wire);
void hold(bool on);
void stopLooking();
bool busy();
void forced(Object* car);
breakin::Job doorJob(Object* car, breakin::Kind kind, float seconds);
}
namespace traffic { bool dragOut(Object* car); }
namespace market { void stolen(Object* car); }
