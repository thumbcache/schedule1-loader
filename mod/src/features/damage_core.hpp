#pragma once
#include <cstddef>
#include <vector>

namespace damage {
struct Dent { int axis = 0; float side = 1, u = 0, v = 0, radius = 0, depth = 0; };
struct Box { float lo[3] = {}, hi[3] = {}; };
Box boxOf(const float* points, size_t count);
std::vector<Dent> dentsOf(int seed, int stage);
int press(float* points, float* normals, size_t count, const Box& box, const std::vector<Dent>& dents);
float felt(float along, float mine, float other);
}
