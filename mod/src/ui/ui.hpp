#pragma once
#include "common.hpp"
struct IDXGISwapChain;
namespace ui {
void load();
void WINAPI sceneReady(int);
void pollToggle();
bool message(HWND window, UINT msg, WPARAM w, LPARAM l);
void render(IDXGISwapChain* swapChain, HWND window);
}
