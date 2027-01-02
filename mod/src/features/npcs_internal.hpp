#pragma once
#include "il2cpp.hpp"
#include "module.hpp"
#include "npcs.hpp"
#include "npcs_named.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>

namespace npcs {
enum class Order { Free, Wait, Walk, Follow, Flee, Fight, Leave, Routine };
enum class Stage { Plan, Inside, Walking, Acting, Sitting };

struct Speech {
    std::string line;
    std::vector<Choice> choices;
    bool set = false, sent = true;
};

struct Street {
    Stage stage = Stage::Plan;
    int door = -1, bench = -1, tries = 0;
    bool enter = false, sit = false;
    float until = 0;
    Id partner = 0, mate = 0;
    std::string act;
};

struct Person {
    Id id = 0;
    Spec spec;
    il::Held npc, appearance, outfit, target;
    bool ready = false, street = false, over = false, dropped = false, sent = false, chosen = false, running = false, arrived = false;
    Order order = Order::Wait;
    Vec3 goal;
    float born = 0, next = 0, moved = 0, fallen = 0;
    int stuck = 0;
    Speech speech;
    int named = -1, culled = 0;
    uint32_t told = 0;
    const Stop* stop = nullptr;
    bool greeted = false;
    float asked = 0, pause = 1;
    Street life;
    std::vector<std::function<void(End)>> endings;
};

struct Door { il::Held door, building; Vec3 at; std::string guid; int index = 0, region = 0; };
struct Bench { il::Held seat; Vec3 at; };

struct Memory { int talks = 0, bought = 0, lastTalk = -1, lastBuy = -1, awayUntil = -1; };

extern float now;
extern Vec3 watcher;

std::vector<std::unique_ptr<Person>>& everybody();
Person* find(Id id);
Person& add(const Spec& spec, bool street);
void drop(Person& p);
void finish(Person& p, End how);

Object* unityList(const char* field);
Object* behaviours(Person& p);
Object* part(Person& p, const char* getter);
Vec3 spot(Object* component);
float flat(Vec3 a, Vec3 b);
std::vector<Object*> players();
Object* nearestPlayer(Vec3 to, float* distance = nullptr);

Spec settled(Spec spec);
Object* dressed(Person& p);
void forgetLooks();

bool prepareBodies(int wanted);
bool bodiesWork();
bool embody(Person& p);
void release(Person& p);
void dropBodies(bool alive);
bool everyoneHasIt();
void shareMine();
void publish();
void mirror();

bool goTo(Person& p, Vec3 to, bool run = false);
void halt(Person& p);
bool moving(Person& p);
bool reacting(Person& p);
bool startAct(Person& p, const char* name, Vec3 at, Vec3 facing, int item);
void stopAct(Person& p);
bool enterDoor(Person& p, const Door& d);
void exitDoor(Person& p);
bool inside(Person& p);
void sitOn(Person& p, const Bench& b);
void standUp(Person& p);
void obey(Person& p);
void speak(Person& p);
void answerChoices();
void forgetTalk();

const std::vector<Door>& doors();
const std::vector<Bench>& benches();
int doorNear(Vec3 at, float least, float most);
void forgetPlaces();
void streetTick(int wanted);
void liveStreet(Person& p);
int wantedNow(float setting);
float roll();
int clockNow();
float wetness();
bool taken(const Bench& b);
int benchNear(Vec3 at, float most);
void plan(Person& p, float pause);
void stopActing(Person& p);

struct Chunk {
    int x = 0, z = 0;
    auto operator<=>(const Chunk&) const = default;
};
Chunk chunkOf(Vec3 at);
std::map<Chunk, int> crowds();
void lose(Vec3 at, int minutes);
int missing(const std::vector<Vec3>& around);
float ease(Person& p);
void fullDetail(Person& p);
void townTick(int minutes);
void forgetChunks();

int today();
Memory& memoryOf(const Named& n);
void remember();
void forgetNamed();
void namedTick(bool wanted, int room);
void namedFell(Person& p, bool dead);
void liveNamed(Person& p);
void answer(Person& p, const std::string& line);
void askToBuy(Id id);

void paceReset();
void paceFrame(float milliseconds, int out, bool counts);
int paceCap();
bool paceReady();
}
