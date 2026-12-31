#pragma once
#include "inventory_core.hpp"
#include "rules.hpp"

namespace arrest {
struct Taking { bool carried = false, worn = false; };
struct Loss { std::string name; int count = 0; };
struct Shed { int dropped = 0, kept = 0; };

extern const std::vector<std::string> basics;
Taking takes(rules::Arrest rule);
bool mayRespawn(rules::Death rule);
bool losesCarried(rules::Death rule, bool arrested);
using Name = std::function<std::string(inv::Slot&)>;
void seize(const inv::Slots& from, const Name& name, const std::vector<std::string>& spare, std::vector<Loss>& out);
void add(std::vector<Loss>& out, const std::string& name, int count);
Shed shed(const inv::Slots& from, const inv::Spawn& spawn);
std::vector<std::string> notice(const std::vector<Loss>& losses, float cash, int most);
}
