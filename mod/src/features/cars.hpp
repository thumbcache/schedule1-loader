#pragma once
#include "game.hpp"
#include "il2cpp.hpp"
#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace cars {
struct Tuning {
    float top = 0, torque = 1, brake = 1, steer = 0, steerRate = 1, downforce = 0, mass = 0, reverse = 0, handbrake = 1;
    Vec3 balance{}, view{};
    bool rearDrive = false;
};

struct Design {
    const char *id, *name, *about, *base;
    float price;
    Tuning drive;
    float lift = 0;
};

struct Part {
    std::string kind, file, target;
    std::vector<std::string> materials;
    Vec3 point;
    float look[6];
};

struct Skin;
extern const std::vector<Design> designs;
extern std::atomic<float> trim;
void listFor(std::vector<Vehicle>& out);
const Design* find(const std::string& id);
const Design* byLetter(char letter);
char letterOf(const Design* design);
const std::vector<Part>& parts(const Design& design);

Object* prefab(const Design& design);
std::shared_ptr<Skin> wear(Object* vehicle, const Design& design);
bool prepare(const Design& design);
void follow(Skin& skin);
void label(Skin& skin);
void undress(Skin& skin);
const Design* designOf(const Skin& skin);
Object* vehicleOf(const Skin& skin);
std::string styleOf(Object* vehicle);

Object* transformOf(Object* component);
Vec3 position(Object* transform);
Quat rotation(Object* transform);
}
