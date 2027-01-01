#include "use_options.hpp"
#include "common.hpp"
#include "style.hpp"
#include "use_play.hpp"
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>

namespace use::options {
static std::atomic<int> weed{SmokeMixed};

static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-use.ini"; }

int smoke() { return weed; }
void setSmoke(int choice) { weed = std::clamp(choice, 0, (int)SmokeMixed); }

void load() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);)
        if (line.rfind("weed=", 0) == 0) setSmoke(std::atoi(line.c_str() + 5));
}

void save() { std::ofstream(file()) << "weed=" << weed.load() << '\n'; }

void settings() {
    int choice = weed;
    if (ui::gameDropdown("Smoke weed with", {"Joint", "Bong", "Mixed"}, choice)) setSmoke(choice), save();
    ui::hintText("Mixed picks the bong about one time in three.");
}
}
