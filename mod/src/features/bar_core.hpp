#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace bar {
constexpr int countersMost = 3, seats = 3, guestsADay = 10, counterPrice = 1200, refund = 600, opens = 1400, closes = 200;
constexpr float patience = 210, drinkTime = 24, walkMost = 75, goodLeast = 20;

struct Spot { float x = 0, y = 0, z = 0; };
struct Counter {
    int number = 0;
    std::string site;
    Spot at;
    float yaw = 0;
    bool open = true;
};
struct State {
    unsigned seed = 1;
    int next = 1, day = -1, today = 0, served = 0, walked = 0;
    float taken = 0, takenToday = 0;
    std::vector<Counter> counters;
};

enum class Stage { Walking, Waiting, Drinking, Leaving };
struct Guest {
    int id = 0, counter = 0, seat = 0;
    std::string drink;
    Stage stage = Stage::Walking;
    float left = walkMost, waited = 0;
    bool reminded = false;
};
struct Room {
    std::vector<Guest> guests;
    float next = 6;
    int asked = 0;
};

struct Answer { bool ok = false; std::string text; };
struct Deal { bool ok = false; std::string text; int price = 0, tip = 0; };
struct Now { int counter = 0; bool present = false, calm = false, people = false, hours = false; };
enum class Do { Nothing, Come, Remind, GiveUp, Go };
struct Step { Do what = Do::Nothing; int guest = 0; };

Counter* counterOf(State& s, int number);
const Counter* counterOf(const State& s, int number);
const Counter* counterAt(const State& s, const std::string& site);
Answer mayBuy(const State& s, const std::string& site, float cash);
int add(State& s, const std::string& site, Spot at, float yaw);
bool move(State& s, int number, Spot at, float yaw);
bool remove(State& s, int number);

bool openAt(int clock);
void newDay(State& s, int day);
bool roomFor(const State& s, const Room& r, const Now& now);
std::string drinkFor(const State& s, const Room& r, const std::vector<std::string>& known);
int freeSeat(const Room& r, int counter);
Guest& welcome(State& s, Room& r, int id, int counter, const std::string& drink);
Guest* guestOf(Room& r, int id);
void dismiss(Room& r, int id);
Step step(const State& s, Room& r, const Now& now, float dt);
void atTheBar(Guest& g);

Deal price(const Guest& g, const std::string& id, int value);
void sold(State& s, Guest& g, const Deal& d);

Spot place(const Counter& c, float across, float ahead);
Spot seatOf(const Counter& c, int seat);
std::vector<Spot> outline(const Counter& c);
constexpr float wide = 2.0f, deep = 0.66f, high = 1.08f;

std::string pack(const State& s);
bool unpack(const std::string& text, State& out);
}
