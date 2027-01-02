#include "sight_core.hpp"
#include <algorithm>
#include <cmath>

namespace sight {
static Point local(const Box& b, Point p) {
    float a = b.yaw * 0.0174533f, c = std::cos(a), s = std::sin(a), x = p.x - b.centre.x, z = p.z - b.centre.z;
    return {x * c - z * s, p.y - b.centre.y, x * s + z * c};
}

bool through(const Box& b, Point from, Point to, float room) {
    Point p = local(b, from), q = local(b, to);
    float in = 0, out = 1;
    const float start[3] = {p.x, p.y, p.z}, way[3] = {q.x - p.x, q.y - p.y, q.z - p.z}, half[3] = {b.size.x / 2 + room, b.size.y / 2 + room, b.size.z / 2 + room};
    for (int i = 0; i < 3; i++) {
        if (std::fabs(way[i]) < 1e-5f) {
            if (std::fabs(start[i]) > half[i]) return false;
            continue;
        }
        float one = (-half[i] - start[i]) / way[i], two = (half[i] - start[i]) / way[i];
        in = std::max(in, std::min(one, two)), out = std::min(out, std::max(one, two));
    }
    return in <= out;
}

static bool owns(const Box& b, const Cluster& c) {
    Point p = local(b, c.centre);
    float reach = std::max({c.half.x, c.half.y, c.half.z});
    if (reach > std::max({b.size.x, b.size.y, b.size.z})) return false;
    return std::fabs(p.x) < b.size.x / 2 + 1.5f && std::fabs(p.y) < b.size.y / 2 + 3 && std::fabs(p.z) < b.size.z / 2 + 1.5f;
}

int widen(const Grid& g, const Box& b, uint64_t* bits) {
    if (!bits || g.wide < 1 || g.words < 1 || (int)g.clusters.size() > g.words * 64) return 0;
    std::vector<int> own, near_;
    for (int i = 0; i < (int)g.clusters.size(); i++) {
        auto& c = g.clusters[i];
        if (owns(b, c)) own.push_back(i);
        else if (std::hypot(c.centre.x - b.centre.x, c.centre.z - b.centre.z) < beyond) near_.push_back(i);
    }
    if (own.empty()) return 0;
    int added = 0;
    for (size_t k = 0; k < g.cells.size(); k++) {
        auto& cell = g.cells[k];
        Point eye{g.origin.x + (cell.column % g.wide + 0.5f) * g.size, std::min(cell.low + 1.7f, cell.high), g.origin.z + (cell.column / g.wide + 0.5f) * g.size};
        float away = std::hypot(eye.x - b.centre.x, eye.z - b.centre.z);
        if (away > whole) continue;
        uint64_t* row = bits + k * g.words;
        auto shows = [&](int i) { return row[i / 64] >> (i % 64) & 1; };
        auto show = [&](int i) { if (!shows(i)) row[i / 64] |= 1ull << (i % 64), added++; };
        if (std::none_of(own.begin(), own.end(), shows)) continue;
        for (int i : own) show(i);
        if (away > seen) continue;
        for (int i : near_) {
            auto& c = g.clusters[i];
            if (!shows(i) && through(b, eye, c.centre, std::min(1.5f, std::max(c.half.x, c.half.z) * 0.3f))) show(i);
        }
    }
    return added;
}
}
