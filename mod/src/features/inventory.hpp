#pragma once
#include "imgui.h"
#include "inventory_core.hpp"
#include <atomic>
#include <memory>

namespace inv {
struct Cell {
    std::string key, name, category, detail, icon;
    int count = 0, limit = 0, grade = -1;
    float value = 0, cash = 0;
    bool frozen = false, lost = false;
    bool has() const { return count > 0; }
};
struct PartView { std::string name; int need = 0, have = 0; };
struct RecipeView {
    std::string id, name, category, icon;
    int amount = 1, possible = 0;
    float seconds = 0;
    bool locked = false;
    std::vector<PartView> parts;
};
struct JobView { std::string name, icon, waiting; int left = 0; float part = 0; };
struct MixView { std::string base, mixer, result; };
struct View {
    std::vector<Cell> area[AreaCount];
    std::string player, boxTitle, notice;
    bool box = false, ready = false, busy = false;
    std::vector<RecipeView> recipes;
    std::vector<JobView> queue;
    std::vector<MixView> mixes;
};

struct Options {
    std::atomic<int> key{'I'}, dropKey{'B'};
    std::atomic<bool> containers{true}, pickup{true}, reload{true};
};
extern Options options;
extern std::atomic<bool> demo;
void loadOptions();
void saveOptions();

std::shared_ptr<const View> view();
void show(View&& next);
void say(const std::string& text);
void act(const Action& action);
void craftMore(const std::string& id, int count);
void dropJob(int index);
void requestClose();
void loseCarried();
bool saving();
void orderToss(bool stack);
void demoClose();
bool isOpen();

struct Orders {
    std::vector<Action> moves;
    std::vector<std::pair<std::string, int>> crafts;
    std::vector<int> drops;
    bool close = false;
    int toss = 0;
};
Orders takeOrders();

void screen(float shown);
void optionRows();
void demoTick();
void demoIcons();

namespace icons {
void offer(const std::string& id, void* texture, ImVec2 a, ImVec2 b);
bool known(const std::string& id);
void prepare();
ImTextureID find(const std::string& id);
void reset();
}
}
