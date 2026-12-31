#pragma once
#include "character.hpp"

namespace character {
struct Paint { std::string texture, normal; int order = 0; bool replaceNormal = false; };
Object* avatarObject(const std::string& id);
Object* cloneObject(const std::string& donor, const std::string& id, const Paint& paint);
Object* clonePrefab(Object* component, const std::string& name);
struct Packed { Object* id = nullptr; Object* colors = nullptr; };
bool packed(const std::string& id, const Tint* tint, Packed& out);
bool packedFrom(Object* avatarObject, Packed& out);
}
