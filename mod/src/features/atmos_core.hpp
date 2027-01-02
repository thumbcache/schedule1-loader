#pragma once
#include <string>
#include <vector>

namespace atmos {
enum class Level { Off, Soft, Strong, Count };
const std::vector<std::string>& levelNames();
float beamGain(Level l);
struct Layer { float density, height, lift, scale, drift; };
Layer ground(Level l, float hour, float damp, float roof);
Layer bank(Level l, float hour, float damp, float roof);
float ease(float now, float want, float rate, float dt);
struct Loose { float mass = 0, drag = 0, height = 0; bool any() const { return mass > 0; } };
Loose looseOf(const std::string& name);
struct Kick { float x = 0, y = 0, z = 0; bool any = false; };
Kick kick(float dx, float dy, float dz, float vx, float vz, float mass);
bool onLine(const float* from, const float* way, float range, const float* at, float radius, float* where);
}
