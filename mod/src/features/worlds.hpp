#pragma once
#include "worlds_core.hpp"

namespace worlds {
struct View {
    bool open = false, playing = false, host = false, known = false, asks = true, shared = false;
    int slot = 0, opened = 0;
    unsigned waiting = 0;
    std::string name, note;
    Setup setup;
    std::vector<Preset> mine;
    std::vector<std::string> outfits;
};

bool ask(int slot, const std::string& name, const servers::Rules& rules, float bank, int server);
void created();
void forget();
std::string active();
std::string keyFor(int slot);
bool rulesOf(const std::string& key, servers::Rules& out);
void setRules(const std::string& key, const servers::Rules& rules);

View view();
bool open();
void create(const Setup& setup);
void cancel();
void change(const Setup& setup);
void setAsks(bool value);
void savePreset(const std::string& name, const Setup& setup);
void rename(const std::string& from, const std::string& to);
void removeSaved(const std::string& name);

void draw();
void settings();
void back();
}
