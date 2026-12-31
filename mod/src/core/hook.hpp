#pragma once
#include "common.hpp"
namespace hook {
DWORD WINAPI start(void*);
bool focused();
HWND handle();
}
