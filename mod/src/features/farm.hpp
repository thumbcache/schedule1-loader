#pragma once
#include <string>

struct Object;

namespace farm {
void worldOpened(const std::string& key, unsigned long long worldTime);
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime);
void afterSave(const std::string& key, unsigned long long worldTime);
}
namespace drugs { Object* farmed(int crop); }
