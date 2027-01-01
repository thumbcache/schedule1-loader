#pragma once
#include "clothes_core.hpp"
#include <memory>

namespace clothes {
struct Shade { std::string name; float r = 1, g = 1, b = 1; };
struct View {
    std::vector<Thing> all;
    std::vector<Shade> shades;
    Pieces tried;
    std::string last;
    float cash = 0;
};
enum class Act { Toggle, Paint, Bare, Back, Cart };
struct Order { Act act = Act::Back; std::string id; int colour = 0; };
struct Pose { float turn = 0, zoom = 0; };

std::shared_ptr<const View> view();
void ask(const Order& order);
Pose pose();
void setPose(Pose pose);
void drawRoom(bool placeholder);
void drawHint(const std::string& key);
}
