#pragma once
#include "gunpose_math.hpp"
#include "il2cpp.hpp"
#include <functional>

namespace gunpose {
V vec(Object* transform, const char* getter);
Q quat(Object* transform, const char* getter);
void put(Object* transform, const char* setter, V value);
void put(Object* transform, const char* setter, Q value);
Object* transformOf(Object* component);
Object* named(Object* transform, const char* name, int depth);
void eachMesh(Object* transform, int depth, const std::function<void(Object* transform, Object* mesh, Object* renderer)>& visit);
void extents(Object* gun, float& top, float& rear);

struct Movers {
    struct Part {
        il::Held node;
        V at;
        Q turn;
    };
    struct Shared {
        float wrote = 0;
        bool on = false;
        float read(float value) const { return on && std::abs(value - wrote) < 0.004f ? 0 : value; }
        bool write(float value, bool wanted) {
            bool due = wanted || on;
            wrote = value, on = wanted;
            return due;
        }
    };
    Part bolt, magazine, slide, clip, lever, barrel, bead, flip, pump, cylinder;
    Shared flipping, pumping, spinning;
    bool moved = false;
    void find(Object* gun);
    void read(Clock& clock);
    void apply(const Parts& parts, const Hold& hold, const Clock& clock);
    void forget();

private:
    void shareOut(const Parts& parts, const Clock& clock);
};

struct Copy {
    il::Held root;
    bool make(Object* hand, Object* gun);
    void destroy();
};
}
