#pragma once
#include <string>

namespace heli {
struct P { float x = 0, y = 0, z = 0; };
enum class Stage { Off, Coming, Circling, Leaving };
constexpr float round = 26, above = 30, clear = 16, longest = 300, pause = 200;

struct Alarm {
    float heat = 0, wait = 0;
    bool step(int level, float dt);
};
struct Flight {
    Stage stage = Stage::Off;
    P at, speed;
    float yaw = 0, pitch = 0, roll = 0, turn = 0, clock = 0, calm = 0;
};
struct Goal { P focus; float roof = 0, watcher = 0; bool wanted = false; };

Flight start(P focus, float angle, float ground);
void fly(Flight& f, const Goal& g, float dt);
void follow(Flight& f, const Flight& told, float age, float dt);
P lampAt(P focus, bool seen, float clock);
struct Told { std::string who; Flight flight; P focus; };
std::string pack(const Told& t);
bool unpack(const std::string& text, Told& t);
}
