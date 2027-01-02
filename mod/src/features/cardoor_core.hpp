#pragma once
#include "use_math.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace cardoor {
using use::V;
struct Point { float z = 0, y = 0; };
struct Corner { V at, normal; float u = 0, v = 0; };
struct Shape {
    std::vector<Corner> corners;
    std::vector<std::vector<int>> parts;
    int triangles() const;
};
struct Plan {
    const char* code;
    std::vector<Point> outline;
    float inner, thick;
    V dash, boot;
    float depth = 0;
    float hinge() const;
    float latch() const;
};
struct Cut { Shape body, door, lining; V hinge; };

extern const std::vector<Plan> plans;
const Plan* planOf(const std::string& code);
bool inside(const Plan& plan, Point p, float slack = 0);
Cut split(const Shape& whole, const Plan& plan, int side, const std::vector<bool>& stays = {}, const std::vector<bool>& clear = {});
struct Channel { int format = -1, offset = 0, stream = 0; };
struct Packed {
    std::vector<uint8_t> streams[4], index;
    int stride[4] = {};
    Channel at, normal, uv;
    bool wide = false;
    struct Part { uint32_t start, count, base; };
    std::vector<Part> parts;
};
bool unpack(const Packed& p, int corners, Shape& out);

V swing(V p, V hinge, int side, float degrees);
}
