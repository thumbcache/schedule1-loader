#pragma once
#include <string>
#include <vector>

struct Object;

namespace models {
Object* mesh(const std::string& file);
Object* texture(const std::string& file);
Object* material(Object* donor, const std::string& textureFile, float r = 1, float g = 1, float b = 1, float metallic = 0, float smoothness = 0.4f);
Object* sprite(const std::string& file);
void keep(Object* unityObject);

Object* dataTexture(const std::string& file);
Object* detailed(Object* donor, const std::string& baseFile, const std::string& normalFile, const std::string& maskFile, float r = 1, float g = 1, float b = 1);
int submeshes(const std::string& meshFile);
Object* attach(Object* parentTransform, const std::string& name, Object* mesh, const std::vector<Object*>& materials, int layer);
}
