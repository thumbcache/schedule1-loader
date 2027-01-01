#pragma once
#include "use_math.hpp"
#include "substances.hpp"
#include <functional>
#include <string>

namespace toll {
enum class Stage { Sober, Tipsy, Drunk, Wasted, Blackout, Poisoning };

Stage alcoholStage();
float danger();
bool down();
bool acting();

void holding(const substances::Dose* dose);

struct Patient {
    use::V at;
    std::string name;
    std::function<void()> saved;
};
bool carriesNaloxone();
void offerHelp(const Patient& patient);

void worldOpened(const std::string& key, unsigned long long worldTime);
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime);
void afterSave(const std::string& key, unsigned long long worldTime);
}
