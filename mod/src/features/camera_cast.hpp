#pragma once
#include "camera_math.hpp"
#include "il2cpp.hpp"

namespace camera {
struct Hit {
    V point, normal;
    float distance = 0;
    bool any = false;
};
enum Solid { SolidView, SolidBody, SolidAim, SolidLedge, SolidMark };
int maskOf(Solid kind);
Hit ray(V from, V way, float length, Solid kind);
Hit sphere(V from, V way, float radius, float length, Solid kind);
bool roomFor(V low, V high, float radius);
Object* transformOf(Object* component);
V vec(Object* o, const char* getter);
Q quat(Object* o, const char* getter);
void put(Object* o, const char* setter, V v);
void put(Object* o, const char* setter, Q q);
}
