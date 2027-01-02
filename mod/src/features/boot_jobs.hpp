#pragma once
#include "boot_core.hpp"
#include "breakin_core.hpp"

namespace boot {
breakin::Job liftJob(const Lid& lid, use::Place car, float ground);
breakin::Job fetchJob(const Lid& lid, use::Place car, float ground, V thing, float high);
struct Dash { V at; float skin, latch, hinge; };
inline constexpr float glassFall = 50;
V dashIn(const Dash& d, V tray, float open);
breakin::Job dashJob(const Dash& d, use::Place car, float ground);
breakin::Job dashFetch(const Dash& d, use::Place car, float ground, V thing, float high);
}
