#pragma once
#include "game.hpp"
#include "module.hpp"
#include "robbery_core.hpp"
#include "locks_core.hpp"
#include <atomic>
#include <optional>
#include <string>
#include <utility>
#include <vector>

struct Object;

namespace robbery {
constexpr const char* toolsId = "leet_break_tools";

struct Options { std::atomic<bool> tills{true}, breaks{true}, heists{true}, cars{true}, homes{true}; std::atomic<int> key{'U'}; };
extern Options options;

struct Prompt {
    std::string text, verb;
    int n = 0;
    float held = 0;
    bool ready = false;
    locks::Game game = locks::Game::None;
    bool strong = false, grind = false;
};
struct Job { int id = 0, n = 0; locks::Game game = locks::Game::None; bool strong = false; std::string verb; };
struct Hud { std::string title, line; float alarm = -1, part = -1; bool called = false; };
struct Row { std::string name, state; bool good = false; };
struct Bag { int id = 0, amount = 0, days = 0; };
struct View {
    bool known = false, tools = false;
    Prompt prompt;
    Hud hud;
    bool lock = false;
    Job job;
    int pin = 0, misses = 0;
    std::vector<Row> rows;
    std::vector<Bag> bags;
};

struct Flags { bool tills = true, breaks = true, heists = true, cars = true, homes = true; };
struct Sight { Person me; std::vector<bool> clerk, closed; int aim = -1; bool tools = false; int kit = 0; bool toolInHand = false; };

Spot spot(Vec3 v);
uint64_t codeOf(Object* player);
bool aimedAt(const Frame& f, Vec3 body, float wide, bool walls);
Sight look(const Frame& f, const Board& board, const Flags& flags, int day);
std::vector<Person> everyone();
void burstDoors(const Board& b);
void holdDoors(const Board& board, bool host);
void quietDoor(bool busy);
void quietShop(int shop);
Object* doorOf(int shop);
void hands(int shop, bool up);
void speak(int shop, const std::string& line);
bool putCash(const Frame& f, int amount, Spot at);
bool pocket(int amount);
bool putGoods(int shop, Spot at, int dice);
void clearWorld();
void listen(const Board& board, float dt);
enum class Noise { Thud, Rattle, Scratch, Turn, Cloth, Drawer, Notes, Coins, Dig, Drop, Pour, Single, Lid, Set, Latch, Slide, Shake };
void noise(Noise kind, Spot at, float loud);
void grinder(float spin, float contact, Spot at, float dt);
bool safeFull(int key);
bool barInBag();
struct Drawer { bool open = false; float left = 1; };
Drawer drawerOf(int shop, int key);
float dialNow();
extern std::atomic<bool> nativePrompt;
void quiet();

struct Said { std::string text; int shop = -1; };
void share(const std::string& board, const std::vector<Said>& said);
bool receive(std::string& board, std::vector<Said>& said);
void request(const std::string& line);
std::vector<std::pair<uint64_t, std::string>> requests();
void clearShare();

void declareItems();
void registerItems();

void hud(const Hud& h, const Prompt& p);
void panel(const View& v, float shown);
void lockGame(const View& v, float shown);
void pickGame(const Job& job, float shown);
void gameOver();
void gameSound(int kind);
struct Now { bool known = false, working = false, grinding = false; int day = 0; };
Now current();
bool usedToday(int key);
bool shopClosed(int shop);
void optionRows();
bool insideForced(int room);
bool breakingInto(int room);
bool quietly();
void send(const std::string& line);
void close();

void worldOpened(const std::string& key, unsigned long long worldTime);
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime);
void afterSave(const std::string& key, unsigned long long worldTime);
}
