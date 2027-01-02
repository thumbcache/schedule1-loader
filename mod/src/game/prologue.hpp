#pragma once
#include <cstdint>
#include <string>

namespace prologue {
using Name = std::string (*)(uint64_t);
void hook();
void tick(bool inLobby, bool hosting, Name name);
}
