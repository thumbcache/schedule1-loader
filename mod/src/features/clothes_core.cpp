#include "clothes_core.hpp"
#include <algorithm>

namespace clothes {
using outfits::Piece;

int indexOf(const std::vector<Thing>& all, const std::string& id) {
    for (int i = 0; i < (int)all.size(); i++)
        if (all[i].id == id) return i;
    return -1;
}

const Piece* wearing(const Pieces& tried, const std::string& id) {
    auto it = std::find_if(tried.begin(), tried.end(), [&](const Piece& p) { return p.id == id; });
    return it == tried.end() ? nullptr : &*it;
}

static bool covers(const std::vector<Thing>& all, const Piece& over, int part) {
    int i = indexOf(all, over.id);
    return over.part == part || (i >= 0 && std::count(all[i].blocks.begin(), all[i].blocks.end(), part));
}
static bool clash(const std::vector<Thing>& all, const Piece& a, const Piece& b) { return covers(all, a, b.part) || covers(all, b, a.part); }

void toggle(const std::vector<Thing>& all, Pieces& tried, const std::string& id) {
    int i = indexOf(all, id);
    if (i < 0) return;
    if (std::erase_if(tried, [&](const Piece& p) { return p.id == id; })) return;
    Piece fresh{all[i].part, id, all[i].colourable ? all[i].colour : outfits::anyColour};
    std::erase_if(tried, [&](const Piece& p) { return clash(all, fresh, p); });
    tried.push_back(fresh);
}

bool paint(const std::vector<Thing>& all, Pieces& tried, const std::string& id, int colour) {
    int i = indexOf(all, id);
    if (i < 0 || !all[i].colourable || colour < 0 || colour >= outfits::colourCount) return false;
    for (auto& p : tried)
        if (p.id == id) return p.colour = colour, true;
    return false;
}

Pieces dressed(const std::vector<Thing>& all, const Pieces& worn, const Pieces& tried) {
    Pieces out;
    for (auto& w : worn)
        if (std::none_of(tried.begin(), tried.end(), [&](const Piece& t) { return clash(all, t, w); })) out.push_back(w);
    out.insert(out.end(), tried.begin(), tried.end());
    return out;
}

Pieces toBuy(const std::vector<Thing>& all, const Pieces& tried) {
    Pieces out;
    for (auto& p : tried)
        if (int i = indexOf(all, p.id); i >= 0 && all[i].sold) out.push_back(p);
    return out;
}

float total(const std::vector<Thing>& all, const Pieces& tried) {
    float sum = 0;
    for (auto& p : toBuy(all, tried)) sum += all[indexOf(all, p.id)].price;
    return sum;
}

int groupOf(int part) {
    using namespace outfits;
    if (part == Top || part == Outerwear) return 0;
    if (part == Bottom || part == Waist) return 1;
    if (part == Feet) return 2;
    if (part == Head || part == Eyes) return 3;
    return 4;
}
}
