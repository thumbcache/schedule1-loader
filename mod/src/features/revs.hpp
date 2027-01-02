#pragma once
struct Object;

namespace revs {
bool held(Object* vehicle);
float foot(Object* vehicle);
void turning(Object* vehicle, float share);
float rubber(Object* vehicle);
}
