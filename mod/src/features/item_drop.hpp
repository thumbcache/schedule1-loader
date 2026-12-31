#pragma once
#include "inventory_core.hpp"
#include <functional>

struct Object;

namespace inv::drops {
struct Turn {
    float dt = 0;
    bool host = false, frozen = false;
    Object *player = nullptr, *camera = nullptr;
    std::function<std::string(Object*)> give;
    std::function<bool(Object*)> fits;
};
void load(const std::vector<std::string>& lines);
void enter(bool saves);
void tick(const Turn& turn);
void leave();
std::string place(Object* item);
std::string spill(Object* item, int number);
std::vector<std::string> forfeit();
std::vector<std::string> save();
std::vector<std::string> owed();
bool changed();
}
