#pragma once
#include <array>
#include <string>

namespace cartheft {
constexpr int wires = 6, mistakes = 3;
enum class Colour { Red, Blue, Yellow, Green, Black, White };
enum class Part { Power, Starter, Running, Fried };

struct Wiring {
    std::array<Colour, wires> order{};
    std::array<bool, wires> bare{};
    Colour power = Colour::Red, hot = Colour::Red, starter = Colour::Yellow;
    Part part = Part::Power;
    int first = -1, misses = 0;
    float spin = 0, catchAt = 1.5f, slack = 0.35f;
    bool over() const { return part == Part::Running || part == Part::Fried; }
};
enum class Touch { Nothing, Picked, Twisted, Sparked };

const char* nameOf(Colour c);
Wiring wiring(unsigned seed, float price);
Touch touch(Wiring& w, int wire);
bool crank(Wiring& w, bool held, float dt);

struct Alarm {
    float ringing = 0, told = -1;
    bool on() const { return ringing > 0; }
};
bool armed(float price, unsigned luck);
void trip(Alarm& a, bool loud);
bool hearing(Alarm& a, bool running, float dt);

enum class Target { None, Driver, Door, Sit };
struct Sight { bool alive = false, owned = false, police = false, kept = false, driver = false, player = false, mine = false; float speed = 0, away = 99; };
Target targetOf(const Sight& s);
}
