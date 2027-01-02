#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace packed {
bool is(const std::vector<char>& data);
std::vector<char> open(std::vector<char> data, uint32_t limit = 64u << 20);
}
