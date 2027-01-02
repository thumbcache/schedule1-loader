#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "use_math.hpp"

namespace hands {
using use::Q;
using use::V;

constexpr int boneCount = 16;
struct Rod { V at, along; float radius = 0.015f, half = 0.2f; };
struct Fingers { float bend[5][3] = {}, across = 0; };
struct Skin {
    std::vector<V> points, normals;
    std::vector<uint8_t> bones, weights;
    std::vector<uint32_t> index;
    V head[boneCount], tail[boneCount];
};
struct Joints { V at[boneCount]; Q turn[boneCount]; };

bool read(const std::string& bytes, Skin& out);
Skin mirrored(const Skin& s);
Fingers loose(float curl);
Fingers around(const Skin& s, const Rod& rod);
Fingers pinch(const Skin& s, V point);
Fingers mixed(const Fingers& a, const Fingers& b, float t);
Joints jointsOf(const Skin& s, const Fingers& f);
float gapTo(const Skin& s, const Joints& j, int bone, const Rod& rod);
float thickOf(int finger);
void shape(const Skin& s, const Fingers& f, Q fore, V* points, V* normals);
}
