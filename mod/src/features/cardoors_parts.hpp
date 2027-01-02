#pragma once
#include "cardoor_core.hpp"
#include "il2cpp.hpp"

namespace cardoor {
struct Axes {
    V at, x, y, z;
    V out(V p) const { return at + x * p.x + y * p.y + z * p.z; }
    V turn(V n) const { return use::unit(x * (n.x / use::dot(x, x)) + y * (n.y / use::dot(y, y)) + z * (n.z / use::dot(z, z))); }
    V back(V p) const {
        V d = p - at;
        return {use::dot(d, x) / use::dot(x, x), use::dot(d, y) / use::dot(y, y), use::dot(d, z) / use::dot(z, z)};
    }
    V unturn(V n) const { return use::unit(V{use::dot(n, x), use::dot(n, y), use::dot(n, z)}); }
};

struct Worn {
    const Plan* plan = nullptr;
    Object *root = nullptr, *renderer = nullptr;
    std::vector<bool> stays, clear;
};
bool axesOf(Object* from, Object* to, Axes& a);
bool read(Object* mesh, const Axes& a, Shape& s);
Object* meshOf(const Shape& s, const Axes* back, V from);
Worn wornBy(Object* vehicle, bool body);
bool wears(Object* mesh);
namespace boots { bool wears(Object* mesh); }
}
