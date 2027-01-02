#pragma once
#include <cstdint>
#include <vector>

namespace sight {
struct Point { float x = 0, y = 0, z = 0; };
struct Cell { int column; float low, high; };
struct Cluster { Point centre, half; int first, count; };
struct Grid {
    Point origin;
    float size = 2;
    int wide = 0, words = 0;
    std::vector<Cell> cells;
    std::vector<Cluster> clusters;
};
struct Box { Point centre, size; float yaw = 0; };
constexpr float seen = 45, beyond = 75, whole = 110;
bool through(const Box& b, Point from, Point to, float room);
int widen(const Grid& g, const Box& b, uint64_t* bits);
}
