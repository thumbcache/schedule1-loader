#pragma once
#include "imgui.h"
#include <string>

namespace attach::stage {
constexpr int wide = 1240, high = 840;
struct Pose { float turn = 0, tilt = 0, zoom = 1; };
void show(const std::string& id, const Pose& pose, float dt);
void close();
void* texture();
ImTextureID picture();
}
