#pragma once
#include "game.hpp"
#include "jobs_board.hpp"
#include "module.hpp"

namespace jobs {
struct Options { std::atomic<bool> enabled{true}, friends{true}; std::atomic<int> key{'K'}; };
extern Options options;
struct View {
    Board board;
    bool host = false, ready = false;
};
struct Mark { bool shown = false; float x = 0, y = 0, distance = 0; std::string text; };

void showQuest(const Job& job);
void endQuest(bool won);
void clearQuest();

void showOffers(const Board& b);
void tell(Kind kind, const std::string& text);
bool answered(std::string& out);
void clearPhone();

World lookAround(const Frame& f, const Job& job);
bool prepareCar(Job& job);
void retireCar();
bool prepareQuarry(Job& job);
Quarry quarryNow(const Job& job);
void releaseQuarry(bool caught);
void clearQuarry();
bool peopleReady();
void tidyCars();
int impact(const Frame& f, const Job& job);
void showParcel(const Point* at);
void clearWorld();
Mark project(const Frame& f, Point at);

uint64_t me();
void publish(const Board& b);
bool receive(Board& b);
std::vector<std::pair<uint64_t, std::string>> requests();
void request(const std::string& line);
bool partner(uint64_t id);
void clearShare();

void list(const View& v, float shown);
void raceMark(const Mark& m);
void optionRows();
void act(const std::string& line);
void close();
}
