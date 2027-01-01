#include "clothes.hpp"
#include "inventory.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>

namespace clothes {
using namespace ui;
static constexpr unsigned faint = 0xBCBCBC, warm = 0xE5882A;
static constexpr float width = 770, height = 1000;

static void turning(float edge) {
    static bool held;
    ImGuiIO& io = ImGui::GetIO();
    Pose p = pose();
    bool outside = io.MousePos.x < edge;
    if (ImGui::IsMouseClicked(0)) held = outside;
    if (!ImGui::IsMouseDown(0)) held = false;
    if (held) p.turn = std::remainder(p.turn - io.MouseDelta.x * 0.4f, 360.f);
    if (outside && io.MouseWheel) p.zoom = std::clamp(p.zoom + io.MouseWheel * 0.12f, 0.f, 1.f);
    setPose(p);
}

static void card(const View& v, const Thing& t, float w) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    float h = 148 * G;
    ImGui::PushID(t.id.c_str());
    if (ImGui::InvisibleButton("##card", {w, h})) ask({Act::Toggle, t.id, 0});
    bool over = ImGui::IsItemHovered(), tried = wearing(v.tried, t.id) != nullptr;
    ImGui::PopID();
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, {p.x + w, p.y + h}, tone(over ? 0x484848 : 0x3B3B3B), 6.4f * G);
    float size = 84 * G, x = p.x + (w - size) / 2;
    if (ImTextureID image = inv::icons::find(t.icon)) d->AddImage(image, {x, p.y + 8 * G}, {x + size, p.y + 8 * G + size});
    if (tried) d->AddRect(p, {p.x + w, p.y + h}, tone(0x00B6FF), 6.4f * G, 0, 2 * G);
    write({p.x + 10 * G, p.y + 109 * G}, fit(t.name, 13, w - 20 * G).c_str(), 13, tone(0xFFFFFF));
    write({p.x + 10 * G, p.y + 130 * G}, t.sold ? money(t.price).c_str() : "Not for sale yet", 13, tone(t.sold ? 0x54E717 : warm));
}

static void rack(const View& v, int group) {
    constexpr int columns = 4;
    float space = 6 * G, w = std::floor((ImGui::GetContentRegionAvail().x - space * (columns - 1)) / columns);
    int shown = 0;
    for (auto& t : v.all) {
        if (groupOf(t.part) != group) continue;
        if (shown++ % columns) ImGui::SameLine(0, space);
        card(v, t, w);
    }
    if (!shown) hintText("The shop has nothing here.");
}

static void colours(const View& v, float y) {
    int i = indexOf(v.all, v.last);
    const outfits::Piece* piece = i >= 0 ? wearing(v.tried, v.last) : nullptr;
    if (!piece) return write(inside(30, y + 14), "Click a piece to put it on, click it again to take it off.", 13, tone(faint));
    if (!v.all[i].colourable) return write(inside(30, y + 14), (v.all[i].name + " comes in one colour.").c_str(), 13, tone(faint));
    std::string label = v.all[i].name;
    float size = 27, step = 710.f / 14;
    for (int c = 0; c < (int)v.shades.size(); c++) {
        const Shade& s = v.shades[c];
        ImVec2 p = inside(30 + (float)(c % 14) * step, y + 28 + (float)(c / 14) * 34), e{p.x + size * G, p.y + size * G};
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(c);
        if (ImGui::InvisibleButton("##shade", {size * G, size * G})) ask({Act::Paint, v.last, c});
        ImGui::PopID();
        bool chosen = piece->colour == c, over = ImGui::IsItemHovered();
        ImDrawList* d = ImGui::GetWindowDrawList();
        d->AddRectFilled(p, e, ImGui::GetColorU32({s.r, s.g, s.b, 1}), 4 * G);
        d->AddRect(p, e, tone(0xFFFFFF, chosen ? 1 : over ? 0.6f : 0.15f), 4 * G, 0, (chosen ? 2 : 1) * G);
        if (over || (chosen && label == v.all[i].name)) label = v.all[i].name + ", " + s.name;
    }
    write(inside(30, y + 10), label.c_str(), 13, tone(0xFFFFFF));
}

static bool button(const char* label, float x, float w, bool on, bool main) {
    ImGui::SetCursorScreenPos(inside(x, height - 52));
    return press(label, {w * G, 34 * G}, !on ? Press::Off : main ? Press::Main : Press::Plain);
}

static void footer(const View& v) {
    int count = (int)toBuy(v.all, v.tried).size();
    float sum = total(v.all, v.tried);
    std::string line = v.tried.empty() ? "You are wearing your own clothes." : std::to_string(count) + (count == 1 ? " piece, " : " pieces, ") + money(sum);
    write(inside(30, height - 72), line.c_str(), 14, tone(0xFFFFFF));
    std::string have = "You have " + money(v.cash) + " in cash";
    write(inside(width - 30 - measure(have.c_str(), 13).x / G, height - 72), have.c_str(), 13, tone(sum > v.cash ? warm : faint));
    if (button("Take off", 20, 110, !v.tried.empty(), false)) ask({Act::Bare, "", 0});
    if (button("Back to the shop", 448, 150, true, false)) ask({Act::Back, "", 0});
    if (button("Put in the cart", 606, 144, count > 0, true)) ask({Act::Cart, "", 0});
}

static void stand(ImVec2 screen, float edge) {
    float w = 300 * G, h = 820 * G, x = (edge - w) / 2, y = (screen.y - h) / 2;
    ImGui::GetBackgroundDrawList()->AddRectFilled({x, y}, {x + w, y + h}, tone(0, 0.35f), 4 * G);
}

void drawRoom(bool placeholder) {
    static const char* tabs[groupCount] = {"Tops", "Trousers", "Shoes", "Head", "Other"};
    static int tab;
    auto v = view();
    ImVec2 screen = ImGui::GetIO().DisplaySize;
    G = std::min(screen.y / 1080, screen.x * 0.42f / width);
    ImVec2 size{width * G, height * G}, at{std::floor(screen.x - size.x - 30 * G), std::floor((screen.y - size.y) / 2)};
    turning(at.x);
    if (placeholder) stand(screen, at.x);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 8 * G);
    ImGui::PushFont(semi, em(14) / S);
    ImGui::SetNextWindowPos(at);
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("fitting room", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    shopFrame(at, size, "Fitting room", Look::Blue);
    const char* help = "Drag to turn, scroll to zoom";
    write(inside(width - 20 - measure(help, 12).x / G, 18), help, 12, tone(0xFFFFFF, 0.85f));
    gameTabs(tabs, groupCount, tab);
    gameContent(tabs[tab], width - 40, height - 80 - 200);
    rack(*v, tab);
    endGameContent();
    colours(*v, height - 192);
    footer(*v);
    leaveShop();
    ImGui::End();
    ImGui::PopFont();
    ImGui::PopStyleVar(3);
}

void drawHint(const std::string& key) {
    ImVec2 screen = ImGui::GetIO().DisplaySize;
    const char* text = "Try clothes on";
    float cap = keyWidth(key.c_str()), w = cap + 8 * G + measure(text, 16).x + 28 * G, h = 40 * G;
    ImVec2 at{screen.x - w - 18 * G, screen.y - h - 18 * G};
    ImDrawList* d = ImGui::GetForegroundDrawList();
    d->AddRectFilled(at, {at.x + w, at.y + h}, tone(0, 0.63f), 6.4f * G);
    keyCap(d, {at.x + 14 * G, at.y + h / 2}, key.c_str());
    hudText(d, {at.x + 22 * G + cap, at.y + h / 2}, text, 16, 0xFFFFFF);
}
}
