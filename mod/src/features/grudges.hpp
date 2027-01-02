#pragma once
#include "crime.hpp"
#include <string>

namespace grudges {
void seen(const crime::Report& what);
void worldOpened(const std::string& key, unsigned long long worldTime);
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime);
void afterSave(const std::string& key, unsigned long long worldTime);
}
