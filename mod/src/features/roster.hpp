#pragma once
#include "module.hpp"
#include "roster_core.hpp"
#include <atomic>

namespace roster {
struct Options {
    std::atomic<bool> list{true}, tags{true}, map{true}, marks{true}, news{true};
    std::atomic<int> listKey{VK_TAB}, markKey{'P'};
};
extern Options options;

struct Tag { std::string name; unsigned colour = 0xFFFFFF; float x = 0, y = 0, distance = 0, strength = 0; int health = -1; bool down = false; };
struct Spot { std::string name; unsigned colour = 0xFFFFFF; Edge at; float distance = 0, strength = 0; };
struct View {
    std::string title, count, time;
    std::vector<Row> rows;
    std::vector<Tag> tags;
    std::vector<Spot> spots;
};

void board(const View& v, float shown);
void overlay(const View& v);
void optionRows();
}
