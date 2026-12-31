#pragma once
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <string>

void logf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
const std::wstring& gameDir();
