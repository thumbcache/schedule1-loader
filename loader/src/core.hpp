#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;

struct Item { std::string hash; uint64_t size = 0; size_t pack = 0; uint64_t at = 0; };
struct Manifest {
    int build = 0;
    std::string name, text;
    Item loader;
    std::vector<Item> packs;
    std::vector<std::string> notes;
    std::map<std::string, Item> files;
};

struct Problem { std::string text; };
using Progress = std::function<void(const std::string& text, double part)>;

bool safePath(const std::string& path);
Manifest parse(const std::string& text);
std::string hashOf(const Bytes& data);
std::string hashOf(const fs::path& file);
bool genuine(const Bytes& data, const Bytes& signature);
Bytes fetch(const std::string& name, uint64_t limit, const std::function<void(uint64_t)>& got = {});
fs::path findGame();
bool isGame(const fs::path& folder);
bool chooseGame(const fs::path& exe);
bool gameRunning();
void rememberSelf();
bool waitForGame(const Progress& say);
Manifest latest();
Manifest installed(const fs::path& game);
bool foreignLoader(const fs::path& game);
void update(const fs::path& game, const Manifest& next, const Progress& say);
void removeAll(const fs::path& game);
bool updateSelf(const Manifest& next);
