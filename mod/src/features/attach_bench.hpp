#pragma once
#include "attach_plan.hpp"
#include "attach_stage.hpp"
#include <atomic>
#include <map>
#include <memory>

struct Frame;

namespace attach::bench {
struct Gun {
    int slot = 0;
    std::string id, name, icon;
    int rounds = 0;
    Numbers bare;
};
struct View {
    std::vector<Gun> guns;
    std::map<std::string, int> owned;
    float cash = 0;
    int revision = 0;
    std::string note;
    bool good = true;
};
struct Wish { int slot = -1; std::string from, to; };

std::shared_ptr<const View> view();
void show(View next);
void order(const Wish& wish);
void look(const std::string& id, const stage::Pose& pose);

extern std::atomic<int> openKey;
extern std::atomic<bool> demoOn;
bool isOpen();
void open();
void close();
bool key(int vk);
void load();
void save();
void tick(const ::Frame& f);
void leave();
void demo();
void draw();
void screen(const View& v);
void settings();
}
