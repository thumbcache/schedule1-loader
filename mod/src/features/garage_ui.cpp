#include "garage.hpp"
#include "servers.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>

namespace garage {
using namespace ui;
static int page = -1;
static bool fresh = true;

static void words(float x, float y, const std::string& text, float px, unsigned rgb = 0xFFFFFF) { write(inside(x, y), text.c_str(), px, tone(rgb)); }
static void ending(float right, float y, const std::string& text, float px, unsigned rgb = 0xFFFFFF) {
    ImVec2 p = inside(right, y);
    write({p.x - measure(text.c_str(), px).x, p.y}, text.c_str(), px, tone(rgb));
}
static std::string percent(float v) { return std::to_string((int)std::lround(v * 100)) + "%"; }

static std::string stateOf(const View& v, Work w) {
    if (w == Work::Repair) return v.car.damage > 0 ? percent(v.car.damage) + " damaged" : "Nothing broken";
    return choices(w)[v.car.at(w)].name;
}

static constexpr float wide = 430, tall = 606;

static void swatch(ImVec2 p, float size, unsigned rgb) {
    ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + size, p.y + size}, tone(rgb), 5 * G);
    ImGui::GetWindowDrawList()->AddRect(p, {p.x + size, p.y + size}, tone(0xFFFFFF, 0.25f), 5 * G);
}

static bool line(int id, float height, bool chosen, ImVec2& at) {
    float width = ImGui::GetContentRegionAvail().x;
    at = ImGui::GetCursorScreenPos();
    ImVec2 end{at.x + width, at.y + height * G};
    ImGui::PushID(id);
    bool clicked = ImGui::InvisibleButton("##line", {width, height * G});
    ImGui::PopID();
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(at, end, tone(ImGui::IsItemHovered() ? 0x525252 : 0x464646), 6.4f * G);
    if (chosen) d->AddRect({at.x + G, at.y + G}, {end.x - G, end.y - G}, tone(0x00B6FF), 6.4f * G, 0, 2 * G);
    ImGui::Dummy({width, 5 * G});
    return clicked;
}

static void right(ImVec2 at, float width, float y, const std::string& text, float px, unsigned rgb) {
    write({at.x + width - 14 * G - measure(text.c_str(), px).x, at.y + y * G}, text.c_str(), px, tone(rgb));
}

static void groups(const View& v) {
    float width = ImGui::GetContentRegionAvail().x;
    for (int i = 0; i < workCount; i++) {
        ImVec2 at;
        if (line(i, 50, false, at)) page = i, show(i, -1);
        Work w = (Work)i;
        write({at.x + 16 * G, at.y + 17 * G}, nameOf(w), 16, tone(0xFFFFFF));
        write({at.x + 16 * G, at.y + 35 * G}, ui::fit(stateOf(v, w), 13, width - 60 * G).c_str(), 13, tone(w == Work::Repair && v.car.damage > 0 ? 0xFF982F : 0xBCBCBC));
        float x = at.x + width - 22 * G, y = at.y + 25 * G;
        ImVec2 arrow[] = {{x - 4 * G, y - 6 * G}, {x + 2 * G, y}, {x - 4 * G, y + 6 * G}};
        ImGui::GetWindowDrawList()->AddPolyline(arrow, 3, tone(0xBCBCBC), 0, 2 * G);
    }
}

static void bar(const char* name, float mine, float next, float most) {
    float width = ImGui::GetContentRegionAvail().x;
    ImVec2 p = ImGui::GetCursorScreenPos(), a{p.x + 110 * G, p.y + 8 * G}, b{p.x + width - 4 * G, p.y + 16 * G};
    ImDrawList* d = ImGui::GetWindowDrawList();
    auto part = [&](float v) { return a.x + (b.x - a.x) * std::clamp(v / most, 0.f, 1.f); };
    write({p.x + 4 * G, p.y + 12 * G}, name, 13, tone(0xBCBCBC));
    d->AddRectFilled(a, b, tone(0x2A2A2A), 3 * G);
    if (next > mine) d->AddRectFilled(a, {part(next), b.y}, tone(0x4FC557), 3 * G);
    if (next < mine) d->AddRectFilled(a, {part(mine), b.y}, tone(0xCA6F62), 3 * G);
    d->AddRectFilled(a, {part(std::min(mine, next)), b.y}, tone(0xE0E0E0), 3 * G);
    ImGui::Dummy({width, 24 * G});
}

static void power(const View& v, Work w, int level) {
    Car other = v.car;
    if (level >= 0) other.level[(int)w] = level;
    Drive now = driveOf(v.car, true), then = driveOf(other, true);
    bar("Acceleration", now.torque, then.torque, 2);
    bar("Top speed", now.top, then.top, 2);
    bar("Brakes", now.brake, then.brake, 2);
    ImGui::Dummy({1, 6 * G});
}

static void parts(const View& v, Work w, int chosen) {
    auto& all = choices(w);
    float width = ImGui::GetContentRegionAvail().x;
    for (int i = 0; i < (int)all.size(); i++) {
        ImVec2 at;
        if (line(i, 44, chosen == i, at)) show((int)w, i == v.car.at(w) ? -1 : i);
        float lead = 14 * G, price = priceOf(v.car, w, i, v.worth);
        if (all[i].rgb) swatch({at.x + 10 * G, at.y + 9 * G}, 26 * G, all[i].rgb), lead = 48 * G;
        write({at.x + lead, at.y + 22 * G}, ui::fit(all[i].name, 15, width - lead - 90 * G).c_str(), 15, tone(0xFFFFFF));
        bool own = v.car.at(w) == i;
        right(at, width, 22, own ? "Fitted" : price > 0 ? money(price) : "Free", 14, own ? 0xBCBCBC : v.balance >= price ? 0x54E717 : 0xFF6161);
    }
}

static void damage(const View& v) {
    static const char* states[] = {"The car is in good shape.", "Scratches and small dents.", "Dented, the engine lost some power.", "Badly beaten up, the engine smokes."};
    float width = ImGui::GetContentRegionAvail().x;
    ImVec2 p = ImGui::GetCursorScreenPos(), a{p.x + 4 * G, p.y + 34 * G}, b{p.x + width - 4 * G, p.y + 42 * G};
    write({p.x + 4 * G, p.y + 14 * G}, ui::fit(states[wear(v.car.damage)], 14, width - 8 * G).c_str(), 14, tone(0xFFFFFF));
    ImGui::GetWindowDrawList()->AddRectFilled(a, b, tone(0x2A2A2A), 3 * G);
    if (v.car.damage > 0) ImGui::GetWindowDrawList()->AddRectFilled(a, {a.x + (b.x - a.x) * v.car.damage, b.y}, tone(0xE5882A), 3 * G);
    ImGui::Dummy({width, 58 * G});
}

static void buyRow(const View& v, Work w, int level) {
    bool repair = w == Work::Repair, wants = repair ? v.car.damage > 0 : level >= 0 && level != v.car.at(w);
    std::string about = repair ? choices(w)[0].about : choices(w)[wants ? level : v.car.at(w)].about;
    if (w == Work::Stash && wants && level) about = "Hides " + std::to_string(hiddenSlots(level, v.slots)) + " of " + std::to_string(v.slots) + " trunk slots";
    float price = wants ? priceOf(v.car, w, repair ? 0 : level, v.worth) : 0;
    bool rich = v.balance >= price, can = wants && v.ready && rich;
    std::string text = !v.note.empty() ? v.note : wants && !rich ? "Not enough money on your card" : about;
    unsigned ink = !v.note.empty() ? v.good ? 0x54E717 : 0xFF6161 : wants && !rich ? 0xFF6161 : 0xBCBCBC;
    words(20, tall - 100, ui::fit(text, 13, (wide - 40) * G), 13, ink);
    ImGui::SetCursorScreenPos(inside(20, tall - 82));
    if (press("Back", {110 * G, 36 * G}, Press::Plain, 16)) page = -1, show(-1, -1);
    ImGui::SetCursorScreenPos(inside(140, tall - 82));
    std::string label = !wants ? repair ? "Nothing to repair" : "Pick a part to try it" : std::string(repair ? "Repair for " : "Buy for ") + (price > 0 ? money(price) : "nothing");
    if (press(label.c_str(), {(wide - 160) * G, 36 * G}, can ? Press::Main : Press::Off, 16) && can) press("work", (int)w, repair ? 0 : level, price);
}

static void lookAround() {
    static bool holds;
    ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsMouseClicked(0)) holds = !io.WantCaptureMouse;
    if (!ImGui::IsMouseDown(0)) holds = false;
    float x = holds ? io.MouseDelta.x : 0, y = holds ? io.MouseDelta.y : 0, zoom = io.WantCaptureMouse ? 0 : io.MouseWheel;
    if (x || y || zoom) orbit(x / G, y / G, zoom);
}

static void shop(const View& v) {
    if (fresh) page = v.work, fresh = false;
    ImVec2 screen = ImGui::GetIO().DisplaySize;
    G = std::min({G, (screen.x - 40) / wide, (screen.y - 40) / tall});
    ImVec2 size{wide * G, tall * G}, at{std::floor(28 * G), std::floor((screen.y - size.y) / 2)};
    keep(at, size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 8 * G);
    ImGui::PushFont(semi, em(14) / S);
    ImGui::SetNextWindowPos(at);
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("garage", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    shopFrame(at, size, v.name.c_str(), Look::Blue);
    ending(wide - 20, 18, money(v.balance), 16);
    bool picked = page >= 0 && page < workCount;
    Work w = (Work)std::max(page, 0);
    words(20, 56, picked ? nameOf(w) : "What do you want to change?", 16);
    ImGui::SetCursorScreenPos(inside(20, 76));
    ImGui::BeginChild("list", {(wide - 40) * G, (tall - (picked ? 190 : 156)) * G}, 0, ImGuiWindowFlags_NoBackground);
    if (!picked) groups(v);
    else if (w == Work::Repair) damage(v);
    else {
        int chosen = v.work == page ? v.level : -1;
        if (w == Work::Engine || w == Work::Ecu) power(v, w, chosen);
        parts(v, w, chosen < 0 ? v.car.at(w) : chosen);
    }
    ImGui::EndChild();
    if (picked) buyRow(v, w, v.work == page ? v.level : -1);
    else {
        ImGui::SetCursorScreenPos(inside(20, tall - 82 + 8));
        if (press("Drive out", {(wide - 40) * G, 36 * G}, Press::Plain, 16)) closeScreen();
    }
    words(20, tall - 22, "Hold the mouse beside the menu to look around, scroll to zoom", 12, 0x9A9A9A);
    leaveShop();
    ImGui::End();
    ImGui::PopFont();
    ImGui::PopStyleVar(4);
    lookAround();
}

static void sale(const View& v) {
    float w = 460, h = 250;
    gamePanel("scrap", "Sell for parts", w, h, 1, Look::Blue);
    words(30, 74, v.name, 18);
    ending(w - 30, 74, money(v.price), 18, 0x54E717);
    words(30, 104, "They take the whole car apart. You do not get it back.", 13, 0xDDDDDD);
    words(30, 126, v.car.damage > 0 ? "It is " + percent(v.car.damage) + " damaged, so they pay less." : "Empty the trunk first, they keep what is inside the car.", 13, 0xBCBCBC);
    if (!v.note.empty()) words(30, 158, v.note, 13, v.good ? 0x54E717 : 0xFF6161);
    ImGui::SetCursorScreenPos(inside(30, h - 56));
    if (gameButton("Keep it", {190 * G, 36 * G}, 0x707070, 0x4D4D4D, 15)) closeScreen();
    ImGui::SetCursorScreenPos(inside(w - 220, h - 56));
    bool can = v.ready && v.price > 0;
    if (gameButton("Sell the car", {190 * G, 36 * G}, can ? 0x278218 : 0x3A3A3A, can ? 0x3BB727 : 0x3A3A3A, 15) && can) press("scrap", 0, 0, v.price);
    endGamePanel();
}

void draw() {
    View v = view();
    if (!v.open) return void(fresh = true);
    G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    v.sale ? sale(v) : shop(v);
}
}
