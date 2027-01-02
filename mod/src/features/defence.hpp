#pragma once
#include "crime.hpp"
#include "defence_core.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include <atomic>
#include <memory>

namespace defence {
struct Options { std::atomic<int> often{(int)Often::Normal}, robbers{0}; std::atomic<bool> friends{true}, siren{true}; };
extern Options options;

struct Door { Vec3 at, out; };
struct Home { std::string code, name; float stock = 0, away = 0; int doors = 0; };
struct ShelfHere { std::string id, site; float away = 0; };

void worldEnter();
void worldLeave();
std::vector<Home> homes(Vec3 me, bool count);
std::string codeOf(const std::string& nameOrCode);
std::string nameOf(const std::string& code);
const std::vector<Door>& doorsOf(const std::string& code);
bool someoneNear(const std::string& code, float metres);
bool anyoneAsleep();
float worthIn(const std::string& code);
std::string takeFrom(const std::string& code, int lots, unsigned seed);

struct Rack { il::Held storage, slot; std::string id; int count = 0; Vec3 stand, face; };
std::vector<Rack> racksFor(const std::string& code, int lots, unsigned seed);
Goods grab(Rack& rack);
int putBack(const Goods& goods);
void bar(const std::string& code, bool shut);
void breakOpen(const std::string& code, int door);
std::vector<Object*> guardBodies();

struct Report { heist::Phase phase = heist::Phase::None; heist::How how = heist::How::Open; bool failed = false; int standing = 0, planned = 0; float door = 0; Vec3 at; };
Report crewStep(State& s, bool calm, float dt);
void crewTick(float dt);
bool raider(Object* npc);
std::vector<Object*> raidersOut();
void raidOver();
void crewForget();
int rankNow();

struct RaidSeen { heist::Phase phase = heist::Phase::None; bool on = false, coming = false, shown = false, over = false; std::string name, line, lost; float left = 0, x = 0, y = 0, turn = 0, away = 0; int people = 0, standing = 0, bags = 0; };
void setRaid(const RaidSeen& seen);
void raidDraw();
std::vector<std::string> guardsDown();
void riflesTick(float dt);
void riflesLeave();
void guardsTick(const State& s, float dt);
void calmTick(bool host, float dt);
void calmClear();
void gearTick(const State& s, float dt);
void removeGear();

void text(const std::string& line);
void mapMark(const Vec3* at, const std::string& name);
void notice(const std::string& title, const std::string& line);
void phoneLeave();

struct Seen { std::string code, name, odds, about; bool alarm = false, door = false, camera = false, safehouse = false; int guards = 0, down = 0, doors = 0; float stock = 0, away = 0; int grade = 1; };
struct View {
    std::vector<Seen> homes;
    std::vector<Trophy> trophies;
    std::string crew, note, shelf, shelfSite, raidName;
    std::vector<std::string> members;
    int colour = 0, held = 0, robbed = 0;
    float balance = 0, left = 0;
    bool ready = false, host = false, good = true, wall = false, trophyShelf = false, raid = false, fight = false;
};
std::shared_ptr<const View> view();
void ask(const std::string& line);

struct Screen { bool open = false, known = false; float x0 = 0, y0 = 0, x1 = 0, y1 = 0; };
Screen screen();
void appTick(const Frame& f);
void appLeave();
void appClose();
void appDraw();
void bannerDraw();
void setBanner(const std::string& line, bool shown, float x, float y, float away);

void lookAt(const std::string& code, int door);
void cameraTick(float dt);
void cameraLeave();

namespace crew {
void publish(const std::string& state);
bool receive(std::string& state);
void ask(const std::string& line);
std::vector<std::string> asked();
void busy(bool now);
bool anyoneBusy();
std::vector<std::string> members();
void clear();
}

namespace safehouse {
ShelfHere shelfNear(Vec3 me);
void tick(const State& s, Vec3 me);
void leave();
}

void worldOpened(const std::string& key, unsigned long long worldTime);
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime);
void afterSave(const std::string& key, unsigned long long worldTime);
}
