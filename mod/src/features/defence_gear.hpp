#pragma once
#include "defence.hpp"
#include "il2cpp.hpp"

namespace defence {
Class* unity(const char* name);
Object* transformOf(Object* o);
void destroy(il::Held& held);
Object* paint(float r, float g, float b, float metal, float smooth);
Object* model(Object* parent, const std::string& name, const std::vector<Object*>& paints);
Object* empty(const char* name, Object* parent);
Vec3 eyeOf(const std::string& code, int door, const Door& place);
bool atRest(Object* door, const Door& place);
Object* doorObject(const std::string& code, int index);
std::vector<Object*> shelvesIn(const std::string& code);
bool walkable(Vec3 wanted, Vec3& found);
Object* propertyOf(const std::string& code);
Vec3 middleOf(const std::string& code);
void guardsForget();
}
