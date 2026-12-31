#include "cars.hpp"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace cars {
const std::vector<Design> designs = {
    {"leet_apex", "Apex GT", "Mid engine sports car. Fast, planted and quick to turn.", "cheetah", 78000,
     {.top = 78, .torque = 1.35f, .brake = 1.4f, .steer = 33, .steerRate = 1.1f, .downforce = 8, .mass = 1350, .handbrake = 1.1f, .balance = {0, -0.12f, -0.05f}}, 0.05f},
    {"leet_vintage", "Heritage 38", "Thirties two door saloon. Slow, tall and soft, with a strong first gear.", "shitbox", 18000,
     {.top = 34, .torque = 1.25f, .brake = 0.95f, .steer = 34, .steerRate = 0.8f, .downforce = 4, .mass = 1150, .handbrake = 1.1f, .balance = {0, -0.04f, 0.02f}}, 0.03f},
    {"leet_coupe", "Meridian Concept", "Low concept coupe. Smooth power and a calm rear end.", "cheetah", 64000,
     {.top = 70, .torque = 1.2f, .brake = 1.25f, .steer = 34, .steerRate = 1, .downforce = 7, .mass = 1480, .handbrake = 1, .balance = {0, -0.1f, 0}}, 0.02f},
    {"leet_muscle", "Ironside 67", "Sixties muscle coupe. Huge torque, soft ride and slow to stop.", "hounddog", 36000,
     {.top = 62, .torque = 1.4f, .brake = 0.95f, .steer = 32, .steerRate = 0.85f, .downforce = 5, .mass = 1620, .handbrake = 1.2f, .balance = {0, -0.06f, 0.04f}}, 0.025f},
    {"leet_tourer", "Valkor V10", "Grand touring coupe. Quick, heavy and stable at speed.", "cheetah", 58000,
     {.top = 72, .torque = 1.3f, .brake = 1.3f, .steer = 33, .steerRate = 0.95f, .downforce = 7, .mass = 1710, .handbrake = 1, .balance = {0, -0.1f, 0.02f}}, 0.015f},
};

const Design* find(const std::string& id) {
    for (auto& d : designs)
        if (id == d.id) return &d;
    return nullptr;
}

const Design* byLetter(char letter) {
    size_t i = size_t(letter - 'a');
    return letter >= 'a' && i < designs.size() ? &designs[i] : nullptr;
}

char letterOf(const Design* design) { return char('a' + (design - designs.data())); }

static std::vector<Part> readParts(const Design& design) {
    std::vector<Part> out;
    std::ifstream f(std::filesystem::path(gameDir()) / L"leet-assets" / L"cars" / design.id / L"parts.txt");
    for (std::string line; std::getline(f, line) && out.size() < 80;) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::vector<std::string> cells;
        std::istringstream row(line);
        for (std::string cell; std::getline(row, cell, '\t');) cells.push_back(cell);
        if (cells.size() < 5) continue;
        Part p{cells[0], cells[1].empty() ? "" : "cars/" + std::string(design.id) + "/" + cells[1], cells[2], {}, {}, {}};
        std::istringstream words(cells[3]), numbers(cells[4]);
        if (p.kind == "look")
            for (float& value : p.look) words >> value;
        else
            for (std::string word; words >> word;) p.materials.push_back(word);
        numbers >> p.point.x >> p.point.y >> p.point.z;
        out.push_back(p);
    }
    logf("cars: %s has %d parts", design.id, (int)out.size());
    return out;
}

const std::vector<Part>& parts(const Design& design) {
    static std::map<std::string, std::vector<Part>> known;
    auto it = known.find(design.id);
    return it != known.end() ? it->second : known[design.id] = readParts(design);
}

void listFor(std::vector<Vehicle>& out) {
    for (auto& d : designs)
        if (!parts(d).empty()) out.push_back({d.id, d.name});
}
}
