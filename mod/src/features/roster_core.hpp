#pragma once
#include <string>
#include <vector>

namespace roster {
enum class Doing { OnFoot, Driving, Skating, Asleep, Down, Arrested, Menu, Count };
struct Mark { int turn = 0; float x = 0, y = 0, z = 0; };
struct Status {
    int health = 100, ping = -1, stars = 0;
    Doing doing = Doing::OnFoot;
    Mark mark;
};
std::string pack(const Status& s);
bool unpack(const std::string& text, Status& out);
int steadyPing(int known, int fresh);
int bars(int ping);

struct Row {
    std::string code, name, doing, place;
    unsigned colour = 0xFFFFFF;
    int health = -1, ping = -1, stars = 0;
    float distance = -1;
    bool me = false, host = false, here = false;
};
void sortRows(std::vector<Row>& rows);
std::vector<unsigned> coloursFor(const std::vector<std::string>& codes);
std::string doingText(Doing d);
std::string distanceText(float metres);
std::string shorten(const std::string& name, size_t letters);
std::string clockText(int time);

struct Hold {
    bool down = false, shown = false, phone = false;
    double since = 0;
    void begin(double now, bool opensPhone);
    bool step(bool held, bool allowed, double now);
};

struct Edge { float x = 0, y = 0, angle = 0; bool off = false; };
Edge edgeOf(float x, float y, float depth, float marginX, float marginY);
float tagStrength(float distance, float reach);

struct Heard { int turn = -1; double at = -100; };
bool freshMark(Heard& known, int turn, double now);
inline constexpr double markTime = 12, tapTime = 0.22;
}
