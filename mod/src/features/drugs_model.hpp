#pragma once
#include <string>
#include <vector>

struct Object;

namespace drugs {
struct Paint {
    std::string texture;
    float r = 1, g = 1, b = 1, metallic = 0, smooth = 0.4f;
};
struct Model {
    std::string mesh;
    std::vector<Paint> paints;
    float r = 1, g = 1, b = 1;
};

bool modelOf(const std::string& productId, Model& out);
std::vector<Object*> materialsFor(const Model& model);
}
