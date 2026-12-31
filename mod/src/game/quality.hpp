#pragma once
#include "game.hpp"
#include <iosfwd>
#include <map>
namespace quality {
struct Choice { const char* name; float value; };
struct Option {
    const char *id, *name, *hint;
    float presets[5];
    std::vector<Choice> choices;
};
const Option& option(int detail);
extern const std::vector<const char*> presetNames;
extern const std::vector<const char*> presetAbout;
void usePreset(int preset);
void reapply();
void tick(bool inWorld);
void load(const std::map<std::string, std::string>& values);
void save(std::ostream& out);
}
