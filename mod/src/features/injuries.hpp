#pragma once
#include "injuries_core.hpp"
#include <string>

struct Object;
struct Frame;

namespace injuries {
bool watch(const Frame& frame, Strike& strike);
void forgetCars();

const char* itemId(Treatment treatment);
int treatmentOf(const std::string& id);
void declareItems();
void registerItems();
void stockShops(bool open);
void forgetShops();

struct View {
    bool shown = false;
    Body body;
    std::string prompt;
    float promptAge = 99;
};
void show(View view);
void changed();
void drawStatus();
}
