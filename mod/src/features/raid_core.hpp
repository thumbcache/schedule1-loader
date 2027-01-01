#pragma once
#include <vector>

namespace heist {
enum class Phase { None, Coming, Arrived, Door, Inside, Leaving, Fleeing, Over };
enum class How { Open, Beaten, Escaped, Never };
enum class Role { Driver, Watch, Carrier, Cover };
enum class Task { Ride, GetOut, Watch, ToDoor, Breach, ToRack, Grab, Cover, ToCar, GetIn, Fight, RunOff, Gone };
enum class What { Open, Take, Drop, Lose, Broken, Hurry };

constexpr int crewLeast = 4, crewMost = 8, carsMost = 2, bagsMost = 3;
constexpr float grabTime = 12, walkTime = 25, driveTime = 150, policeTime = 40, longest = 900;

struct Crew { int people = 0, cars = 0; };
int crewSize(int strength, int rank, bool more);
Crew crewFor(int wanted, int seats, int room);

struct Man {
    Role role = Role::Cover;
    Task task = Task::Ride, before = Task::Ride;
    int car = -1, seat = -1, lot = -1;
    bool bag = false, down = false, gone = false, seated = false;
    float clock = 0, safe = 0;
    bool up() const { return !down && !gone; }
};
struct Car {
    bool lost = false, parked = false, going = false, away = false;
    float still = 0, clock = 0;
};

struct Body { bool down = false, gone = false, seated = false, arrived = false, threatened = false, hidden = false; };
struct Wheels { bool alive = true, hidden = false; float speed = 0, left = 1e9f, watcher = 1e9f; };
struct Eye {
    std::vector<Body> men;
    Wheels cars[carsMost];
};
struct Event { What what = What::Take; int man = -1; };

struct Heist {
    Phase phase = Phase::None;
    How how = How::Open;
    std::vector<Man> men;
    std::vector<Car> cars;
    float clock = 0, total = 0, breach = 0, door = 45, sinceDoor = 0;
    int lots = -1, next = 0, taken = 0, lost = 0;
    bool alarm = false, hurried = false, broken = false;
    bool running() const { return phase != Phase::None && phase != Phase::Over; }
    int standing() const;
    int bags() const;
};

Heist begin(const Crew& crew, float door, bool alarm);
std::vector<Event> step(Heist& h, const Eye& e, float dt);
void lots(Heist& h, int count);
void nothing(Heist& h, int man);
void scatter(Heist& h);
const char* lineOf(Phase phase);
}
