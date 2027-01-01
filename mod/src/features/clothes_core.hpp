#pragma once
#include "outfits.hpp"
#include <string>
#include <vector>

namespace clothes {
struct Thing {
    std::string id, name, icon;
    int part = 0;
    float price = 0;
    bool colourable = false, sold = true;
    int colour = 0;
    std::vector<int> blocks;
};
using Pieces = std::vector<outfits::Piece>;

int indexOf(const std::vector<Thing>& all, const std::string& id);
const outfits::Piece* wearing(const Pieces& tried, const std::string& id);
void toggle(const std::vector<Thing>& all, Pieces& tried, const std::string& id);
bool paint(const std::vector<Thing>& all, Pieces& tried, const std::string& id, int colour);
Pieces dressed(const std::vector<Thing>& all, const Pieces& worn, const Pieces& tried);
Pieces toBuy(const std::vector<Thing>& all, const Pieces& tried);
float total(const std::vector<Thing>& all, const Pieces& tried);
constexpr int groupCount = 5;
int groupOf(int part);
}
