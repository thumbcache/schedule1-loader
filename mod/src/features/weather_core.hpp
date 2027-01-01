#pragma once
#include <string>
#include <vector>

namespace weather {
enum class Mix { Own, Dry, Changing, Fog, Wet, Storm, Count };
struct Day { const char *id, *line; float clear, grey, fog, rain, storm; };
const std::vector<Day>& days();
const Day* dayOf(const std::string& id);
const std::vector<std::string>& mixNames();
float weightOf(Mix mix, const std::string& id, float own);
std::string lineOf(const std::string& id);
bool daily(const std::string& id);
}
