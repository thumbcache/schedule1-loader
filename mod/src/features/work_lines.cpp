#include "work_lines.hpp"
#include "breakin_core.hpp"
#include <algorithm>

namespace worklines {
std::string coins(int style, float t) {
    if (t >= breakin::coinTime(style)) return "";
    if (style == breakin::Jar) return t < 2.45f ? "Stop unscrewing the lid" : t < breakin::pourFrom + 0.1f ? "Stop lifting the jar" : t < breakin::pourTo ? "Stop pouring the coins" : "Stop, the jar is empty";
    if (t < breakin::scoopFrom) return style == breakin::Box ? "Stop opening the cash box" : "Stop pulling the drawer";
    return "Stop scooping the coins";
}

std::string till(float t) {
    if (t >= breakin::tillTime) return "";
    if (t < breakin::tillLead) return "Stop opening the register";
    int slot = std::clamp((int)((t - breakin::tillLead) / breakin::tillEach), 0, breakin::tillCount - 1);
    return breakin::slots[slot].coins ? "Stop taking the coins" : "Stop taking the notes";
}

std::string safe(bool scooping, float share) {
    if (share >= 1) return "";
    return scooping ? "Stop emptying the safe" : share < 0.5f ? "Stop turning the handle" : "Stop opening the safe";
}

std::string grinder(bool jammed, float spin, float press, int left, bool safe) {
    if (!left) return "";
    if (jammed) return "The disc binds: let go of the left mouse";
    if (spin < 0.3f) return safe ? "Aim at a ring, left mouse starts the grinder" : "Aim at the ring, left mouse starts the grinder";
    if (press < 0.2f) return "Right mouse too: push the disc in";
    std::string line = "Move the mouse slowly along the ring";
    return safe ? line + ", " + std::to_string(left) + " left" : line;
}

std::string stop(const std::string& verb) {
    if (verb == "search") return "Stop searching";
    if (verb == "bag") return "Stop filling the bag";
    if (verb == "take" || verb == "extra") return "Stop taking it";
    return verb == "heist" ? "Stop working on the door" : "";
}

std::string pins(bool holding, bool strong) { return holding ? "Let go when it is in the green" : strong ? "Hold Space: lift the next pin" : "Hold Space: lift the pin"; }
std::string dial(float heat) { return heat > 0.86f ? "Press Space: this is the number" : "Turn with A and D until the bar is full"; }
std::string window(bool car) { return car ? "Break the car window" : "Break the window"; }
}
