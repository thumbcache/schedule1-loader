#pragma once
#include <cmath>
#include <istream>
#include <sstream>
#include <string>
#include <vector>

namespace garden {
struct Tree { float x = 0, z = 0, dx = 0, dz = 0; bool gone() const { return dx == 0 && dz == 0; } };
struct Row { float z = 0, from = 0, to = 0; };
struct Plan { std::vector<Tree> trees; std::vector<Row> grass; std::vector<std::string> hide; };
inline constexpr float deep = 0.2f;

inline bool parse(std::istream& in, Plan& p) {
    std::string line, word;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::istringstream s(line);
        s >> word;
        if (word == "tree") {
            Tree t;
            if (!(s >> t.x >> t.z >> t.dx >> t.dz) || std::hypot(t.dx, t.dz) > 3) return false;
            p.trees.push_back(t);
        } else if (word == "grass") {
            Row r;
            if (!(s >> r.z >> r.from >> r.to) || r.to <= r.from) return false;
            p.grass.push_back(r);
        } else if (word == "hide") {
            if (line.size() < 10 || line.compare(0, 9, "hide Map/")) return false;
            p.hide.push_back(line.substr(5));
        } else return false;
    }
    return true;
}

inline const Tree* treeAt(const Plan& p, float x, float z) {
    for (auto& t : p.trees)
        if (std::hypot(t.x - x, t.z - z) < 0.3f) return &t;
    return nullptr;
}

template <class Cut> void mow(const Plan& p, float cornerX, float cornerZ, float cell, Cut cut) {
    for (auto& r : p.grass) {
        int z0 = (int)std::ceil((r.z - deep / 2 - cornerZ) / cell - 0.5f), z1 = (int)std::ceil((r.z + deep / 2 - cornerZ) / cell - 0.5f);
        int x0 = (int)std::ceil((r.from - cornerX) / cell - 0.5f), x1 = (int)std::ceil((r.to - cornerX) / cell - 0.5f);
        for (int z = z0; z < z1; z++)
            for (int x = x0; x < x1; x++) cut(x, z);
    }
}
}
