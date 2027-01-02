#pragma once
#include "game.hpp"
#include "il2cpp.hpp"
#include <string>
#include <vector>

namespace road {
struct Spot { Vec3 at; float yaw = 0; };
struct Model { std::string code; int seats = 0; };

float flat(Vec3 a, Vec3 b);
Vec3 spotOf(Object* component);
float watcher(Vec3 at);
bool hidden(Vec3 at);
bool blocked(Vec3 from, Vec3 to);
bool ground(Vec3 wanted, float reach, Vec3& found);
bool unseen(Vec3 goal, float least, float most, Vec3& found);

bool entry(Vec3 goal, const std::vector<Vec3>& taken, Spot& out);
bool kerb(Vec3 door, const std::vector<Vec3>& taken, Spot& out);
bool away(Vec3 from, Spot& out);
bool passing(Vec3 middle, float least, float most, bool unseen, Spot& out);

std::vector<Model> models();
Object* make(const std::string& code, const Spot& spot);
bool drive(Object* car, Vec3 to, bool fast, bool afresh);
void halt(Object* car);
bool roomBehind(Object* car);
bool back(Object* car);
void lights(Object* car);
float speedOf(Object* car);
bool occupied(Object* car);
void scrap(Object* car);
void abandon(Object* car);
void keep(Object* car);
void tidy();
void steady(float dt);
void forget();
}
