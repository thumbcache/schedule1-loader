#pragma once
#include <string>
#include <vector>

namespace updates {
struct Release {
    int build = 0;
    std::string name;
    std::vector<std::string> notes;
};
Release read(const std::string& list);
bool newer(const Release& now, const Release& next);
}
