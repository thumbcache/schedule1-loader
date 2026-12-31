#pragma once
#include "rules.hpp"
#include "server_rules.hpp"
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace worlds {
struct Good { const char* id; int count; };
struct Kit { const char *key, *name; std::vector<Good> goods; };
struct Estate { const char *code, *name; };

struct Setup : servers::Rules {
    float cash = 0, bank = 0, spending = 1, fines = 1;
    int rank = 0, kit = 0, estate = 0;
    rules::Arrest arrest = rules::Arrest::Normal;
    rules::Death death = rules::Death::Normal;
    std::string outfit;
    bool operator==(const Setup&) const = default;
};
struct Preset { std::string name, about; Setup setup; };

enum Part : unsigned { PartRank = 1, PartEstate = 2, PartCash = 4, PartBank = 8, PartOutfit = 16, PartItem = 32 };
struct World {
    std::string name, stamp;
    Setup setup;
    unsigned kept = 0, loose = 0;
};
struct Book {
    std::map<std::string, World> worlds;
    bool ask = true;
};

const std::vector<Kit>& kits();
const std::vector<Estate>& estates();
const std::vector<const char*>& ranks();
const std::vector<Preset>& runs();

std::string clean(std::string text, size_t limit);
std::string encode(const Setup& setup);
void decode(Setup& setup, const std::string& key, const std::string& value);
std::string encode(const Book& book);
bool decode(const std::string& text, Book& book);
std::string encode(const std::vector<Preset>& presets);
bool decode(const std::string& text, std::vector<Preset>& presets);
std::string shareText(const Setup& setup);
bool readShare(const std::string& text, Setup& setup);

int findPreset(const std::vector<Preset>& presets, const std::string& name);
bool keepPreset(std::vector<Preset>& mine, const std::string& name, const Setup& setup);
bool renamePreset(std::vector<Preset>& mine, const std::string& from, const std::string& to);
bool removePreset(std::vector<Preset>& mine, const std::string& name);

unsigned wanted(const Setup& setup);
unsigned due(const World& world);
bool settle(World& world, const std::string& stamp, bool loaded);
void begin(World& world, unsigned parts, const std::string& stamp);
void undo(World& world, unsigned parts);

std::string fetch(const std::filesystem::path& path);
bool store(const std::filesystem::path& path, const std::string& text);
template <class T> bool open(const std::filesystem::path& path, T& out) {
    if (decode(fetch(path), out)) return true;
    std::filesystem::path spare = path;
    spare += ".new";
    return decode(fetch(spare), out);
}
std::string keyOf(const std::filesystem::path& folder);
std::string stampOf(const std::filesystem::path& folder);
}
