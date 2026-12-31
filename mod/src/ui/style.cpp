#include "style.hpp"
#include "game.hpp"
#include "servers.hpp"
#include "imgui_internal.h"
#include <algorithm>
#include <cfloat>
#include <cmath>

namespace ui {
ImFont *semi, *semiItalic;
float G = 1, S = 1;
std::atomic<bool> stepBack{false};

ImU32 tone(unsigned rgb, float a) { return IM_COL32(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255, int(255 * a * ImGui::GetStyle().Alpha)); }
float em(float px) { return px * 1.362f * G; }
ImVec2 measure(const char* s, float px, ImFont* f) { return f->CalcTextSizeA(em(px), FLT_MAX, 0, s); }

void write(ImVec2 left, const char* s, float px, ImU32 color, ImFont* f) {
    ImGui::GetWindowDrawList()->AddText(f, em(px), {std::floor(left.x), std::floor(left.y - em(px) / 2)}, color, s);
}

bool gameButton(const char* label, ImVec2 size, unsigned normal, unsigned hovered, float px, float alpha, ImFont* f) {
    ImGui::PushID(label);
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton("##b", size);
    ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + size.x, p.y + size.y}, tone(ImGui::IsItemHovered() ? hovered : normal, alpha), std::min(6.4f * G, size.y * 0.3f));
    write({p.x + (size.x - measure(label, px, f).x) / 2, p.y + size.y / 2}, label, px, tone(0xFFFFFF), f);
    ImGui::PopID();
    return clicked;
}

bool gamePanel(const char* id, const char* heading, float w, float h, float t) {
    ImVec2 screen = ImGui::GetIO().DisplaySize;
    G = std::min({G, (screen.x - 40) / w, (screen.y - 40) / h});
    ImVec2 size{w * G, h * G}, at{std::floor((screen.x - size.x) / 2), std::floor((screen.y - size.y) / 2)};
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, t);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.4f * G);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 4 * G);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 8 * G);
    ImGui::PushFont(semi, em(14) / S);
    ImGui::SetNextWindowPos(at);
    ImGui::SetNextWindowSize(size);
    bool open = ImGui::Begin(id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::GetWindowDrawList()->AddRectFilled(at, {at.x + size.x, at.y + size.y}, tone(0, 0.784f));
    write({at.x + 30 * G, at.y + 30 * G}, heading, 18, tone(0xFFFFFF));
    return open;
}

void endGamePanel() {
    ImGui::End();
    ImGui::PopFont();
    ImGui::PopStyleVar(6);
}

ImVec2 inside(float x, float y) {
    ImVec2 p = ImGui::GetWindowPos();
    return {p.x + x * G, p.y + y * G};
}

void gameTabs(const char* const* names, int count, int& value) {
    ImDrawList* d = ImGui::GetWindowDrawList();
    for (int i = 0; i < count; i++) {
        ImVec2 p = inside(20 + i * 105.f, 55), e{p.x + 100 * G, p.y + 25 * G};
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##t", {e.x - p.x, e.y - p.y})) value = i;
        ImGui::PopID();
        if (value == i) d->AddRectFilled(p, e, tone(0xFFFFFF, 0.05f), 5 * G, ImDrawFlags_RoundCornersTop);
        else if (ImGui::IsItemHovered()) d->AddRectFilled(p, e, tone(0, 0.47f), 5 * G, ImDrawFlags_RoundCornersTop);
        write({p.x + (e.x - p.x - measure(names[i], 14).x) / 2, (p.y + e.y) / 2}, names[i], 14, tone(0xFFFFFF, value == i ? 1 : 0.75f));
    }
}

void gameContent(const char* id, float w, float h) {
    ImVec2 a = inside(20, 80);
    ImGui::GetWindowDrawList()->AddRectFilled(a, {a.x + w * G, a.y + h * G}, tone(0xFFFFFF, 0.05f));
    ImGui::SetCursorScreenPos(a);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10 * G, 8 * G});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {5 * G, 5 * G});
    ImGui::BeginChild(id, {w * G, h * G}, ImGuiChildFlags_AlwaysUseWindowPadding);
}

void endGameContent() {
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
}

ImVec2 gameRow(const char* label, float height, float indent) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    write({p.x + indent * G, p.y + height * G / 2}, label, 14, tone(0xFFFFFF));
    return p;
}

bool gameTick(const char* label, bool& value, float width) {
    ImGui::PushID(label);
    float w = width > 0 ? width : ImGui::GetContentRegionAvail().x, box = 22 * G;
    ImVec2 p = gameRow(label);
    bool clicked = ImGui::InvisibleButton("##t", {w, 34 * G});
    if (clicked) value = !value;
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImVec2 a{p.x + w - box - 10 * G, p.y + 6 * G};
    d->AddRectFilled(a, {a.x + box, a.y + box}, tone(ImGui::IsItemHovered() ? 0x4D4D4D : 0x373737), 4 * G);
    if (value) {
        ImVec2 mark[] = {{a.x + 5.5f * G, a.y + 11.5f * G}, {a.x + 9.5f * G, a.y + 15.5f * G}, {a.x + 16.5f * G, a.y + 7 * G}};
        d->AddPolyline(mark, 3, tone(0xFFFFFF), 0, 2.4f * G);
    }
    ImGui::PopID();
    return clicked;
}

bool gameSlider(const char* label, std::atomic<float>& value, float lo, float hi, const char* fmt) {
    ImGui::PushID(&value);
    float w = ImGui::GetContentRegionAvail().x, v = value, track = 250 * G;
    ImVec2 p = gameRow(label, 34, 28), a{p.x + w - track - 70 * G, p.y + 11 * G};
    ImGui::SetCursorScreenPos({a.x, p.y});
    ImGui::InvisibleButton("##s", {track, 34 * G});
    bool active = ImGui::IsItemActive();
    if (active) value = v = lo + (hi - lo) * std::clamp((ImGui::GetIO().MousePos.x - a.x) / track, 0.f, 1.f);
    float t = std::clamp((v - lo) / (hi - lo), 0.f, 1.f);
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(a, {a.x + track, a.y + 12 * G}, tone(0, 0.43f), 5 * G);
    if (t > 0.02f) d->AddRectFilled(a, {a.x + track * t, a.y + 12 * G}, tone(0x707070), 5 * G);
    d->AddCircleFilled({a.x + track * t, a.y + 6 * G}, 9 * G, tone(active || ImGui::IsItemHovered() ? 0xC8C8C8 : 0xFFFFFF));
    char text[32];
    snprintf(text, sizeof text, fmt, v);
    write({a.x + track + 18 * G, p.y + 17 * G}, text, 14, tone(0xFFFFFF));
    ImGui::SetCursorScreenPos({p.x, p.y + 34 * G});
    ImGui::Dummy({1, 0});
    ImGui::PopID();
    return active;
}

bool gameDropdown(const char* label, const std::vector<std::string>& names, int& value, float width) {
    ImGui::PushID(label);
    ImVec2 p = gameRow(label);
    float w = ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorScreenPos({p.x + w - (width + 10) * G, p.y + 3 * G});
    ImGui::SetNextItemWidth(width * G);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {12 * G, (28 * G - ImGui::GetFontSize()) / 2});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {6 * G, 6 * G});
    ImGui::PushStyleColor(ImGuiCol_FrameBg, {0.44f, 0.44f, 0.44f, 1});
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, {0.30f, 0.30f, 0.30f, 1});
    ImGui::PushStyleColor(ImGuiCol_Button, {0.44f, 0.44f, 0.44f, 1});
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, {0.30f, 0.30f, 0.30f, 1});
    ImGui::PushStyleColor(ImGuiCol_PopupBg, {0.357f, 0.357f, 0.357f, 1});
    ImGui::PushStyleColor(ImGuiCol_Header, {0, 0, 0, 0.25f});
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, {0, 0, 0, 0.39f});
    bool changed = false;
    ImGui::SetNextWindowSizeConstraints({width * G, 0}, {width * G, 400 * G});
    if (ImGui::BeginCombo("##d", value >= 0 && value < (int)names.size() ? names[value].c_str() : "")) {
        for (int i = 0; i < (int)names.size(); i++) {
            ImGui::PushID(i);
            if (ImGui::Selectable(names[i].c_str(), value == i)) value = i, changed = true;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::PopStyleColor(7);
    ImGui::PopStyleVar(2);
    ImGui::SetCursorScreenPos({p.x, p.y + 34 * G});
    ImGui::Dummy({1, 0});
    ImGui::PopID();
    return changed;
}

bool gameInput(const char* id, const char* hint, char* text, size_t size, float width) {
    ImGui::SetNextItemWidth(width * G);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {12 * G, (30 * G - ImGui::GetFontSize()) / 2});
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4 * G);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, {0.216f, 0.216f, 0.216f, 1});
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, {0.25f, 0.25f, 0.25f, 1});
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, {0.25f, 0.25f, 0.25f, 1});
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, {0.49f, 0.49f, 0.49f, 1});
    bool changed = ImGui::InputTextWithHint(id, hint, text, size);
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(2);
    return changed;
}

void hintText(const char* text) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    float wrap = std::max(120 * G, ImGui::GetContentRegionAvail().x - 20 * G), size = em(12);
    float tall = semi->CalcTextSizeA(size, FLT_MAX, wrap, text).y;
    ImGui::GetWindowDrawList()->AddText(semi, size, {std::floor(p.x + 10 * G), std::floor(p.y + 10 * G - size / 2)}, tone(0xA8A8A8), text, nullptr, wrap);
    ImGui::Dummy({1, 20 * G + std::max(0.f, tall - size)});
}

bool slotRow(int number, const std::string& name, const std::string& a, const std::string& av, unsigned color, const std::string& b, const std::string& bv, const char* action, bool& pressed) {
    ImGui::PushID(number);
    float w = ImGui::GetContentRegionAvail().x, h = 58 * G;
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton("##row", {action ? w - 100 * G : w, h});
    bool hovered = ImGui::IsItemHovered();
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, {p.x + w, p.y + h}, tone(0xFFFFFF, 0.04f));
    if (hovered) d->AddRectFilled(p, {p.x + w, p.y + h}, tone(0, 0.39f));
    char n[8];
    snprintf(n, sizeof n, "%d", number);
    d->PushClipRect(p, {p.x + w, p.y + h}, true);
    write({p.x + 8 * G, p.y + h / 2}, n, 44, tone(0, 0.49f), semiItalic);
    write({p.x + 48 * G, p.y + 19 * G}, name.c_str(), 18, tone(0xFFFFFF));
    float x = p.x + 48 * G, y = p.y + 42 * G;
    write({x, y}, a.c_str(), 12, tone(0xFFFFFF));
    x += measure(a.c_str(), 12).x + 5 * G;
    write({x, y}, av.c_str(), 12, tone(color));
    x = std::max(x + measure(av.c_str(), 12).x + 24 * G, p.x + 260 * G);
    write({x, y}, b.c_str(), 12, tone(0xFFFFFF));
    write({x + measure(b.c_str(), 12).x + 5 * G, y}, bv.c_str(), 12, tone(0xA0A0A0));
    d->PopClipRect();
    if (action) {
        ImGui::SetCursorScreenPos({p.x + w - 92 * G, p.y + 16 * G});
        pressed = gameButton(action, {80 * G, 26 * G}, 0x278218, 0x3BB727, 14);
    }
    ImGui::SetCursorScreenPos({p.x, p.y + h});
    ImGui::Dummy({1, 0});
    ImGui::PopID();
    return clicked;
}

bool contains(const std::string& text, const char* needle) { return !*needle || ImStristr(text.c_str(), nullptr, needle, nullptr); }

std::string money(float v) {
    std::string digits = std::to_string((long long)v);
    for (int i = (int)digits.size() - 3; i > (digits[0] == '-' ? 1 : 0); i -= 3) digits.insert(i, ",");
    return "$" + digits;
}
}
