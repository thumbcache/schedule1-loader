#include "cars.hpp"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace cars {
const std::vector<Design> designs = {
    {"leet_apex", "Apex GT", "Mid engine sports car. Fast, planted and quick to turn.", "cheetah", 40000,
     {.top = 78, .torque = 1.35f, .brake = 1.4f, .steer = 33, .steerRate = 1.1f, .downforce = 8, .mass = 1350, .handbrake = 1.1f, .balance = {0, -0.12f, -0.05f}}, 0.05f},
    {"leet_vintage", "Heritage 38", "Thirties two door saloon. Slow, tall and soft, with a strong first gear.", "shitbox", 8000,
     {.top = 34, .torque = 1.25f, .brake = 0.95f, .steer = 34, .steerRate = 0.8f, .downforce = 4, .mass = 1150, .handbrake = 1.1f, .balance = {0, -0.04f, 0.02f}}, 0.03f},
    {"leet_coupe", "Meridian Concept", "Low concept coupe. Smooth power and a calm rear end.", "cheetah", 36000,
     {.top = 70, .torque = 1.2f, .brake = 1.25f, .steer = 34, .steerRate = 1, .downforce = 7, .mass = 1480, .handbrake = 1, .balance = {0, -0.1f, 0}}, 0.02f},
    {"leet_muscle", "Ironside 67", "Sixties muscle coupe. Huge torque, soft ride and slow to stop.", "hounddog", 19000,
     {.top = 62, .torque = 1.4f, .brake = 0.95f, .steer = 32, .steerRate = 0.85f, .downforce = 5, .mass = 1620, .handbrake = 1.2f, .balance = {0, -0.06f, 0.04f}}, 0.025f},
    {"leet_tourer", "Valkor V10", "Grand touring coupe. Quick, heavy and stable at speed.", "cheetah", 32000,
     {.top = 72, .torque = 1.3f, .brake = 1.3f, .steer = 33, .steerRate = 0.95f, .downforce = 7, .mass = 1710, .handbrake = 1, .balance = {0, -0.1f, 0.02f}}, 0.015f},
    {"leet_trail", "Cragstone 4x4", "Upright off roader on all terrain tyres. Climbs anything, leans in corners.", "bruiser", 22000,
     {.top = 46, .torque = 1.35f, .brake = 1, .steer = 34, .steerRate = 0.85f, .downforce = 4, .mass = 2250, .handbrake = 1.1f, .balance = {0, -0.12f, 0}}, 0.02f},
    {"leet_hauler", "Oxbow Crew", "Full size crew cab pickup with a long bed. Strong pull and a wide turn.", "dinkler", 25000,
     {.top = 48, .torque = 1.45f, .brake = 1, .steer = 35, .steerRate = 0.8f, .downforce = 4, .mass = 2500, .handbrake = 1.1f, .balance = {0, -0.12f, 0.04f}}, 0.02f},
    {"leet_hyper", "Seraph S1", "Carbon bodied hypercar with the engine behind the seats. Nothing in town is faster.", "cheetah", 4800000,
     {.top = 118, .torque = 1.9f, .brake = 1.75f, .steer = 32, .steerRate = 1.2f, .downforce = 13, .mass = 1280, .handbrake = 1.1f, .balance = {0, -0.16f, -0.05f}}, 0.02f},
    {"leet_grand", "Belmorra Twelve", "Hand built twelve cylinder tourer with a wood and leather cabin.", "cheetah", 2900000,
     {.top = 98, .torque = 1.65f, .brake = 1.5f, .steer = 33, .steerRate = 1, .downforce = 9, .mass = 1690, .handbrake = 1, .balance = {0, -0.12f, 0.02f}}, 0.02f},
    {"leet_racer", "Strake Cup", "Track car with plates. Roll cage, slick grip and a very loud exhaust.", "cheetah", 1650000,
     {.top = 92, .torque = 1.7f, .brake = 1.85f, .steer = 36, .steerRate = 1.3f, .downforce = 16, .mass = 1240, .handbrake = 1.2f, .balance = {0, -0.16f, 0}}, 0.015f},
    {"leet_castle", "Castellan", "Large luxury off roader with four leather seats and plenty of weight.", "bruiser", 1100000,
     {.top = 66, .torque = 1.7f, .brake = 1.3f, .steer = 34, .steerRate = 0.9f, .downforce = 6, .mass = 2600, .handbrake = 1.1f, .balance = {0, -0.16f, 0}}, 0.02f},
    {"leet_tuner", "Kessel RS", "Nineties coupe with wide arches, a big wing and a turbo that wakes up late.", "cheetah", 68000,
     {.top = 76, .torque = 1.4f, .brake = 1.35f, .steer = 38, .steerRate = 1.15f, .downforce = 7, .mass = 1320, .handbrake = 1.35f, .balance = {0, -0.1f, 0.02f}}, 0.02f},
    {"leet_compact", "Juno 98", "Light three door with a rev happy engine. Cheap to buy and fun to throw around.", "shitbox", 12500,
     {.top = 52, .torque = 1.35f, .brake = 1.2f, .steer = 36, .steerRate = 1.1f, .downforce = 5, .mass = 1070, .handbrake = 1.3f, .balance = {0, -0.08f, 0.02f}}, 0.02f},
    {"leet_saloon", "Marlow 200", "Plain four door from the eighties. Nobody ever looks at it twice.", "hounddog", 6500,
     {.top = 42, .torque = 1.05f, .brake = 0.95f, .steer = 34, .steerRate = 0.85f, .downforce = 4, .mass = 1380, .handbrake = 1, .balance = {0, -0.08f, 0.02f}}, 0.02f},
    {"leet_pipit", "Pipit 1.1", "The smallest new car you can buy. Slow, simple and easy to park.", "shitbox", 4500,
     {.top = 35, .torque = 1.05f, .brake = 1, .steer = 38, .steerRate = 1, .downforce = 4, .mass = 880, .handbrake = 1.1f, .balance = {0, -0.08f, 0}}, 0.02f},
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
