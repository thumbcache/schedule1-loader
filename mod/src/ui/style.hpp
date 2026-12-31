#pragma once
#include "imgui.h"
#include <atomic>
#include <string>
#include <vector>

namespace ui {
extern float S, G;
extern ImFont *semi, *semiItalic;
extern std::atomic<bool> stepBack;
bool contains(const std::string& text, const char* needle);
std::string money(float v);

ImU32 tone(unsigned rgb, float a = 1);
float em(float px);
ImVec2 measure(const char* s, float px, ImFont* f = semi);
void write(ImVec2 left, const char* s, float px, ImU32 color, ImFont* f = semi);
bool gameButton(const char* label, ImVec2 size, unsigned normal, unsigned hovered, float px, float alpha = 1, ImFont* f = semi);
bool gamePanel(const char* id, const char* heading, float w, float h, float t);
void endGamePanel();
ImVec2 inside(float x, float y);
void gameTabs(const char* const* names, int count, int& value);
void gameContent(const char* id, float w, float h);
void endGameContent();
ImVec2 gameRow(const char* label, float height = 34, float indent = 10);
bool gameTick(const char* label, bool& value, float width = 0);
bool gameSlider(const char* label, std::atomic<float>& value, float lo, float hi, const char* fmt);
bool gameDropdown(const char* label, const std::vector<std::string>& names, int& value, float width = 260);
bool gameInput(const char* id, const char* hint, char* text, size_t size, float width);
void hintText(const char* text);
bool slotRow(int number, const std::string& name, const std::string& a, const std::string& av, unsigned color, const std::string& b, const std::string& bv, const char* action, bool& pressed);

void videoScreen(float t);
void videoContent(float width, float height);
void serversScreen(float t);
}
