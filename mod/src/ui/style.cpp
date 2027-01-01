#include "style.hpp"
#include "game.hpp"
#include "module.hpp"
#include "servers.hpp"
#include "imgui_internal.h"
#include <algorithm>
#include <cfloat>
#include <cmath>

namespace ui {
ImFont *semi, *semiItalic;
float G = 1, S = 1;
std::atomic<bool> stepBack{false};

static layout::Board overlays;
static std::atomic<unsigned> hudParts{layout::Unknown};
static Look look = Look::Menu;

static layout::Board& board() {
    ImGuiIO& io = ImGui::GetIO();
    bool covered = game::menuOpen() || game::videoOpen() || servers::open() || modules::covers();
    overlays.frame(ImGui::GetFrameCount(), {io.DisplaySize.x, io.DisplaySize.y, servers::uiScale(io.DisplaySize.y), covered, hudParts}, io.DeltaTime);
    return overlays;
}

Slot slot(const char* id, Place place, ImVec2 size, int rank) {
    auto& i = board().ask(id, place, size.x, size.y, rank);
    if (!i.placed) return {};
    return {{std::floor(i.at.x), std::floor(i.at.y)}, {i.at.w, i.at.h}, i.shown};
}

void keep(ImVec2 at, ImVec2 size) { board().keep({at.x, at.y, size.x, size.y}); }
bool clear(ImVec2 at, ImVec2 size) { return board().clear({at.x, at.y, size.x, size.y}); }

float room(Place place) { return board().room(place); }
void gameHud(unsigned parts) { hudParts = parts; }

static ImDrawList* begin(const Slot& s) {
    ImDrawList* d = ImGui::GetBackgroundDrawList();
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * s.alpha);
    d->PushClipRect(s.at, {s.at.x + s.size.x, s.at.y + s.size.y}, true);
    return d;
}

ImDrawList* hudBox(const Slot& s, unsigned mark) {
    ImDrawList* d = begin(s);
    ImVec2 end{s.at.x + s.size.x, s.at.y + s.size.y};
    d->AddRectFilled(s.at, end, tone(0, 0.63f), 6.4f * G);
    if (mark) d->AddRectFilled(s.at, {s.at.x + 6.4f * G, end.y}, tone(mark), 6.4f * G, ImDrawFlags_RoundCornersLeft);
    return d;
}

void endHudBox() {
    ImGui::GetBackgroundDrawList()->PopClipRect();
    ImGui::PopStyleVar();
}

void shade(ImDrawList* d, ImVec2 a, ImVec2 b, float strength, float border) {
    constexpr int steps = 8, line = steps * 2 + 2;
    float w = b.x - a.x, h = b.y - a.y, bx = std::min(border * G, w / 2), by = std::min(border * G, h / 2);
    float xs[line], ys[line], power[line];
    for (int i = 0; i <= steps; i++) {
        float part = (float)i / steps;
        xs[i] = a.x + bx * part, xs[line - 1 - i] = b.x - bx * part;
        ys[i] = a.y + by * part, ys[line - 1 - i] = b.y - by * part;
        power[i] = power[line - 1 - i] = std::pow(part, 1.55f);
    }
    ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    d->PrimReserve((line - 1) * (line - 1) * 6, line * line);
    unsigned first = d->_VtxCurrentIdx;
    for (int y = 0; y + 1 < line; y++)
        for (int x = 0; x + 1 < line; x++) {
            unsigned k = first + unsigned(y * line + x);
            for (unsigned v : {k, k + 1, k + line + 1, k, k + line + 1, k + line}) d->PrimWriteIdx((ImDrawIdx)v);
        }
    for (int y = 0; y < line; y++)
        for (int x = 0; x < line; x++) d->PrimWriteVtx({xs[x], ys[y]}, uv, tone(0, strength * power[x] * power[y]));
}

float keyWidth(const char* key) { return std::max(24 * G, measure(key, 15).x + 14 * G); }

void keyCap(ImDrawList* d, ImVec2 p, const char* key, float held) {
    float w = keyWidth(key), h = 24 * G;
    ImVec2 a{std::floor(p.x), std::floor(p.y - h / 2)}, b{a.x + w, a.y + h};
    d->AddRectFilled(a, b, tone(0xFFFFFF), 4 * G);
    if (held > 0) d->AddRectFilled({a.x, b.y - h * std::min(held, 1.f)}, b, tone(0x54E717, 0.75f), 4 * G);
    hudText(d, {a.x + w / 2, p.y}, key, 15, 0x1E1E1E, 0.5f);
}

ImDrawList* hudShade(const Slot& s, float strength, float border) {
    ImDrawList* d = begin(s);
    shade(d, s.at, {s.at.x + s.size.x, s.at.y + s.size.y}, strength, border);
    return d;
}

void prompt(const char* id, const char* lead, const char* key, const std::string& words, float held, int rank, unsigned color) {
    float before = *lead ? measure(lead, 16).x + 7 * G : 0, cap = *key ? keyWidth(key) + 8 * G : 0, side = 46 * G;
    std::string text = fit(words, 16, ImGui::GetIO().DisplaySize.x * 0.8f - before - cap - side * 2);
    Slot s = slot(id, Place::Lower, {before + cap + measure(text.c_str(), 16).x + side * 2, 44 * G}, rank);
    if (!s) return;
    ImDrawList* d = hudShade(s, 0.72f, 52);
    float x = s.at.x + side, y = s.at.y + s.size.y / 2;
    if (*lead) hudText(d, {x, y}, lead, 16, 0xBCBCBC);
    if (*key) keyCap(d, {x + before, y}, key, held);
    hudText(d, {x + before + cap, y}, text, 16, color);
    endHudBox();
}

void tip(const char* id, const std::string& words, float alpha, int rank) {
    std::string text = fit(words, 14, ImGui::GetIO().DisplaySize.x * 0.8f);
    Slot s = slot(id, Place::Lower, {measure(text.c_str(), 14).x + 80 * G, 32 * G}, rank);
    if (!s) return;
    s.alpha *= alpha;
    ImDrawList* d = hudShade(s, 0.6f, 40);
    hudText(d, {s.at.x + s.size.x / 2, s.at.y + s.size.y / 2}, text, 14, 0xFFFFFF, 0.5f);
    endHudBox();
}

void message(const std::string& title, const std::string& under, float alpha, int rank) {
    float most = ImGui::GetIO().DisplaySize.x * 0.7f;
    std::string big = fit(title, 20, most), small = fit(under, 16, most);
    float w = std::max(measure(big.c_str(), 20).x, measure(small.c_str(), 16).x) + 150 * G;
    Slot s = slot("message", Place::Notice, {w, (small.empty() ? 58 : 82) * G}, rank);
    if (!s) return;
    s.alpha *= alpha;
    ImDrawList* d = hudShade(s, 0.75f, 80);
    float x = s.at.x + s.size.x / 2;
    hudText(d, {x, s.at.y + (small.empty() ? s.size.y / 2 : 27 * G)}, big, 20, 0xFFFFFF, 0.5f);
    if (!small.empty()) hudText(d, {x, s.at.y + 54 * G}, small, 16, 0xDCDCDC, 0.5f);
    endHudBox();
}

std::string fit(std::string text, float px, float room) {
    if (measure(text.c_str(), px).x <= room) return text;
    while (!text.empty() && measure((text + "...").c_str(), px).x > room) {
        while (text.size() > 1 && (text.back() & 0xC0) == 0x80) text.pop_back();
        text.pop_back();
    }
    while (!text.empty() && text.back() == ' ') text.pop_back();
    return text + "...";
}

void hudText(ImDrawList* d, ImVec2 p, const std::string& text, float px, unsigned rgb, float side, ImFont* f) {
    float w = side ? measure(text.c_str(), px, f).x * side : 0;
    d->AddText(f, em(px), {std::floor(p.x - w), std::floor(p.y - em(px) / 2)}, tone(rgb), text.c_str());
}

ImU32 tone(unsigned rgb, float a) { return IM_COL32(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255, int(255 * a * ImGui::GetStyle().Alpha)); }
float em(float px) { return px * 1.362f * G; }
ImVec2 measure(const char* s, float px, ImFont* f) { return f->CalcTextSizeA(em(px), FLT_MAX, 0, s); }

void write(ImVec2 left, const char* s, float px, ImU32 color, ImFont* f) {
    ImGui::GetWindowDrawList()->AddText(f, em(px), {std::floor(left.x), std::floor(left.y - em(px) / 2)}, color, s);
}

bool gameButton(const char* label, ImVec2 size, unsigned normal, unsigned hovered, float px, float alpha, ImFont* f) {
    if (look != Look::Menu && f == semi) {
        if (normal == 0x278218) return press(label, size, alpha < 1 ? Press::Off : Press::Main, px);
        if (normal == 0x707070) return press(label, size, alpha < 1 ? Press::Off : Press::Plain, px);
        if (normal == hovered) return press(label, size, Press::Off, px);
    }
    ImGui::PushID(label);
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton("##b", size);
    ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + size.x, p.y + size.y}, tone(ImGui::IsItemHovered() ? hovered : normal, alpha), std::min(6.4f * G, size.y * 0.3f));
    write({p.x + (size.x - measure(label, px, f).x) / 2, p.y + size.y / 2}, label, px, tone(0xFFFFFF), f);
    ImGui::PopID();
    return clicked;
}

void writeBold(ImVec2 p, const char* s, float px, ImU32 color) {
    write(p, s, px, color);
    ImGui::GetWindowDrawList()->AddText(semi, em(px), {std::floor(p.x) + std::max(0.5f, em(px) * 0.03f), std::floor(p.y - em(px) / 2)}, color, s);
}

struct Paint { unsigned bar, strip, tab, over, chosen; };
static const Paint& paint() {
    static const Paint red{0xC5564F, 0x823832, 0xC5564F, 0xA2322D, 0x523030}, blue{0x4F8CC5, 0x325B82, 0x4F8CC5, 0x2D69A2, 0x2B4257};
    return look == Look::Blue ? blue : red;
}

bool press(const char* label, ImVec2 size, Press kind, float px) {
    struct Tones { unsigned plain, over, down; };
    bool shop = look != Look::Menu;
    Tones t = kind == Press::Main ? shop ? Tones{0x4FC557, 0x2DA23A, 0x3F7946} : Tones{0x278218, 0x3BB727, 0x1F6613}
        : kind == Press::Danger ? Tones{0xCA6F62, 0xB0594A, 0x93493F}
        : kind == Press::Off ? shop ? Tones{0x565656, 0x565656, 0x565656} : Tones{0x3A3A3A, 0x3A3A3A, 0x3A3A3A}
                             : shop ? Tones{0x6E6E6E, 0x5A5A5A, 0x484848} : Tones{0x707070, 0x4D4D4D, 0x3A3A3A};
    ImGui::PushID(label);
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton("##p", size);
    unsigned fill = ImGui::IsItemActive() ? t.down : ImGui::IsItemHovered() ? t.over : t.plain;
    ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + size.x, p.y + size.y}, tone(fill), std::min((shop ? 8.5f : 6.4f) * G, size.y * 0.3f));
    std::string text = fit(label, px, size.x - (size.x < 60 * G ? 4 : 12) * G);
    ImVec2 at{p.x + (size.x - measure(text.c_str(), px).x) / 2, p.y + size.y / 2};
    ImU32 ink = tone(kind == Press::Off ? 0xA0A0A0 : 0xFFFFFF);
    if (shop && kind == Press::Main) writeBold(at, text.c_str(), px, ink);
    else write(at, text.c_str(), px, ink);
    ImGui::PopID();
    return clicked && kind != Press::Off;
}

void shopFrame(ImVec2 at, ImVec2 size, const char* heading, Look chosen) {
    look = chosen;
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(at, {at.x + size.x, at.y + size.y}, tone(0x3B3B3B));
    d->AddRectFilled(at, {at.x + size.x, at.y + 36 * G}, tone(paint().bar));
    writeBold({at.x + 20 * G, at.y + 18 * G}, fit(heading, 19, size.x * 0.6f).c_str(), 19, tone(0xFFFFFF));
}
void leaveShop() { look = Look::Menu; }

bool gamePanel(const char* id, const char* heading, float w, float h, float t, Look chosen) {
    ImVec2 screen = ImGui::GetIO().DisplaySize;
    G = std::min({G, (screen.x - 40) / w, (screen.y - 40) / h});
    ImVec2 size{w * G, h * G}, at{std::floor((screen.x - size.x) / 2), std::floor((screen.y - size.y) / 2)};
    keep(at, size);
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
    if (chosen != Look::Menu) return shopFrame(at, size, heading, chosen), open;
    ImGui::GetWindowDrawList()->AddRectFilled(at, {at.x + size.x, at.y + size.y}, tone(0, 0.784f));
    write({at.x + 30 * G, at.y + 30 * G}, heading, 18, tone(0xFFFFFF));
    return open;
}

void endGamePanel() {
    leaveShop();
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
    bool shop = look != Look::Menu;
    if (shop) d->AddRectFilled(inside(0, 36), {ImGui::GetWindowPos().x + ImGui::GetWindowWidth(), inside(0, 71).y}, tone(paint().strip));
    for (int i = 0; i < count; i++) {
        if (shop) {
            ImVec2 a = inside(20 + i * 105.f, 41), b{a.x + 100 * G, a.y + 25 * G};
            ImGui::SetCursorScreenPos(a);
            ImGui::PushID(i);
            if (ImGui::InvisibleButton("##t", {b.x - a.x, b.y - a.y})) value = i;
            ImGui::PopID();
            d->AddRectFilled(a, b, tone(value == i ? paint().tab : ImGui::IsItemHovered() ? paint().over : paint().chosen), 6.4f * G);
            write({a.x + (b.x - a.x - measure(names[i], 15).x) / 2, (a.y + b.y) / 2}, names[i], 15, tone(0xFFFFFF, value == i ? 1 : 0.75f));
            continue;
        }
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

void gameContent(const char* id, float w, float h, float top) {
    ImVec2 a = inside(20, top);
    if (look == Look::Menu) ImGui::GetWindowDrawList()->AddRectFilled(a, {a.x + w * G, a.y + h * G}, tone(0xFFFFFF, 0.05f));
    else ImGui::GetWindowDrawList()->AddRectFilled(a, {a.x + w * G, a.y + h * G}, tone(0x313131), 9 * G);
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
    d->AddRectFilled(a, {a.x + box, a.y + box}, tone(look != Look::Menu ? ImGui::IsItemHovered() ? 0x6E6E6E : 0x565656 : ImGui::IsItemHovered() ? 0x4D4D4D : 0x373737), 4 * G);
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
    float field = look != Look::Menu ? 0.337f : 0.216f;
    ImGui::PushStyleColor(ImGuiCol_FrameBg, {field, field, field, 1});
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, {field + 0.034f, field + 0.034f, field + 0.034f, 1});
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, {field + 0.034f, field + 0.034f, field + 0.034f, 1});
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, {field + 0.3f, field + 0.3f, field + 0.3f, 1});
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
