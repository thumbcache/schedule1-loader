#pragma once
#include "imgui.h"
#include "layout.hpp"
#include <atomic>
#include <string>
#include <vector>

namespace ui {
extern float S, G;
extern ImFont *semi, *semiItalic;
extern std::atomic<bool> stepBack;
bool contains(const std::string& text, const char* needle);
std::string money(float v);

using layout::Place;
struct Slot {
    ImVec2 at, size;
    float alpha = 0;
    explicit operator bool() const { return alpha > 0; }
};
Slot slot(const char* id, Place place, ImVec2 size, int rank = 0);
void keep(ImVec2 at, ImVec2 size);
bool clear(ImVec2 at, ImVec2 size);
float room(Place place);
void gameHud(unsigned parts);
ImDrawList* hudBox(const Slot& slot, unsigned mark = 0);
ImDrawList* hudShade(const Slot& slot, float strength, float border = 60);
void endHudBox();
void shade(ImDrawList* d, ImVec2 a, ImVec2 b, float strength, float border = 60);
float keyWidth(const char* key);
void keyCap(ImDrawList* d, ImVec2 middleLeft, const char* key, float held = 0);
void prompt(const char* id, const char* lead, const char* key, const std::string& text, float held = 0, int rank = 80, unsigned color = 0xFFFFFF);
void tip(const char* id, const std::string& text, float alpha = 1, int rank = 10);
void message(const std::string& title, const std::string& under, float alpha, int rank = 70);

ImU32 tone(unsigned rgb, float a = 1);
float em(float px);
ImVec2 measure(const char* s, float px, ImFont* f = semi);
void write(ImVec2 left, const char* s, float px, ImU32 color, ImFont* f = semi);
bool gameButton(const char* label, ImVec2 size, unsigned normal, unsigned hovered, float px, float alpha = 1, ImFont* f = semi);
enum class Look { Menu, Red, Blue };
enum class Press { Plain, Main, Off, Danger };
std::string fit(std::string text, float px, float room);
void hudText(ImDrawList* d, ImVec2 middle, const std::string& text, float px, unsigned rgb, float side = 0, ImFont* f = semi);
void writeBold(ImVec2 left, const char* s, float px, ImU32 color);
bool press(const char* label, ImVec2 size, Press kind, float px = 15);
void shopFrame(ImVec2 at, ImVec2 size, const char* heading, Look look);
void leaveShop();
bool gamePanel(const char* id, const char* heading, float w, float h, float t, Look look = Look::Menu);
void endGamePanel();
ImVec2 inside(float x, float y);
void gameTabs(const char* const* names, int count, int& value);
void gameContent(const char* id, float w, float h, float top = 80);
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
