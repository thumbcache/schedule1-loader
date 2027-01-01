#include "roulette.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>

namespace roulette {
using namespace ui;
static constexpr float turn = 6.2831853f, stripWide = 1350, stripHigh = 48, stripGap = 10, boxWide = 250, boxHigh = 118, side = 15;
static constexpr unsigned redTone = 0xA32222, blackTone = 0x29292D, greenTone = 0x1E7A3C;
static int picked;

static unsigned colourOf(int n) { return !n ? greenTone : red(n) ? redTone : blackTone; }
static ImVec2 screen() { return ImGui::GetIO().DisplaySize; }

static unsigned chipTone(int amount) { return amount >= 10000000 ? 0x8C6B12 : amount >= 1000000 ? 0x9E2A5B : amount >= 500000 ? 0x3C4A57 : amount >= 100000 ? 0xB08A1E : amount >= 50000 ? 0x1F7F86 : amount >= 10000 ? 0x6B3F22 : amount >= 5000 ? 0x4B6B1E : amount >= 2500 ? 0x2E7D4F : amount >= 1000 ? 0xC77A1E : amount >= 500 ? 0x5B3A8C : amount >= 100 ? 0x26262B : amount >= 50 ? 0xA8322E : 0x2F5E9E; }
static std::string brief(int amount) {
    if (amount < 1000) return std::to_string(amount);
    if (amount >= 1000000) return std::to_string(amount / 1000000) + "M";
    int rest = amount % 1000 / 100;
    return std::to_string(amount / 1000) + (rest ? "." + std::to_string(rest) : "") + "k";
}
static void chip(ImDrawList* d, ImVec2 c, float r, int amount) {
    d->AddCircleFilled({c.x + G, c.y + 2 * G}, r, tone(0, 0.45f), 32);
    d->AddCircleFilled(c, r, tone(chipTone(amount)), 32);
    for (int k = 0; k < 6; k++) {
        float a = turn * (float)k / 6;
        d->PathArcTo(c, r * 0.88f, a - 0.2f, a + 0.2f, 5);
        d->PathStroke(tone(0xF2EEE2), 0, r * 0.22f);
    }
    d->AddCircle(c, r * 0.68f, tone(0xF2EEE2, 0.75f), 28, G);
    hudText(d, c, brief(amount), r / G * 0.62f, 0xFFFFFF, 0.5f);
}

static bool begin(const char* id, ImVec2 at, ImVec2 size, float alpha) {
    keep(at, size);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::max(alpha, 0.01f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::SetNextWindowPos(at);
    ImGui::SetNextWindowSize(size);
    ImGui::Begin(id, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::GetWindowDrawList()->AddRectFilled(at, {at.x + size.x, at.y + size.y}, tone(0, 0.63f), 6.4f * G);
    return ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
}
static void finish() {
    ImGui::End();
    ImGui::PopStyleVar(2);
}

static bool button(const char* key, const char* label, float& x, float wide, bool can, Press kind = Press::Plain) {
    ImVec2 mid = inside(x, stripHigh / 2);
    float cap = keyWidth(key);
    keyCap(ImGui::GetWindowDrawList(), mid, key);
    ImGui::SetCursorScreenPos({mid.x + cap + 6 * G, mid.y - 16 * G});
    x += cap / G + 6 + wide + 13;
    return press(label, {wide * G, 32 * G}, can ? kind : Press::Off, 14);
}

struct Keys { int digit = 0; bool space = false; };
static Keys typed() {
    Keys k;
    for (ImWchar c : ImGui::GetIO().InputQueueCharacters) {
        if (c >= '0' && c <= '9') k.digit = c == '0' ? 10 : c - '0';
        k.space |= c == ' ';
    }
    return k;
}

static bool strip(const View& v, float shown, bool ready) {
    const Limits& l = limits[v.desk ? 1 : 0];
    float usual = G;
    G = std::min(G, (screen().x - 20) / stripWide);
    ImVec2 size{stripWide * G, stripHigh * G};
    bool over = begin("roulette strip", {std::floor((screen().x - size.x) / 2), std::floor(screen().y - size.y - stripGap * G)}, size, shown);
    ImDrawList* d = ImGui::GetWindowDrawList();
    Keys keys = ready ? typed() : Keys{};
    float wheelTurn = ready ? ImGui::GetIO().MouseWheel : 0;
    if (keys.digit) picked = keys.digit - 1;
    if (wheelTurn != 0) picked = std::clamp(picked + (wheelTurn > 0 ? 1 : -1), 0, chipKinds - 1);
    for (int i = 0; i < chipKinds; i++) {
        float x = 12 + 70 * (float)i;
        ImVec2 mid = inside(x + 46, stripHigh / 2);
        keyCap(d, inside(x, stripHigh / 2), std::to_string((i + 1) % 10).c_str());
        ImGui::SetCursorScreenPos({mid.x - 19 * G, mid.y - 19 * G});
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##chip", {38 * G, 38 * G}) && ready) picked = i;
        ImGui::PopID();
        if (picked == i) d->AddCircle(mid, 20.5f * G, tone(0x00B6FF), 36, 2.5f * G);
        chip(d, mid, 17 * G, l.chips[i]);
    }
    bool bets = ready && v.moment.stage == Stage::Betting && !v.table.round.on;
    int stake = sum(v.table.slip);
    float x = 716;
    auto key = [&](ImGuiKey k) { return ready && ImGui::IsKeyPressed(k, false); };
    if (button("C", "Clear", x, 74, bets && stake) || (bets && key(ImGuiKey_C))) act({"clear"});
    if (button("R", "Repeat", x, 74, bets && !v.table.last.empty()) || (bets && key(ImGuiKey_R))) act({"repeat"});
    if (button("D", "Double", x, 74, bets && stake) || (bets && key(ImGuiKey_D))) act({"double"});
    bool can = bets && v.opened && stake >= l.least && v.cash >= (float)stake;
    if (button("Space", "Spin", x, 84, can, Press::Main) || (bets && keys.space)) act({"spin"});
    if (button("Esc", "Back", x, 66, ready)) close();
    finish();
    G = usual;
    return over;
}

static std::string pointed(const View& v, unsigned& color) {
    if (v.told > 0) return color = 0xFF6161, v.words;
    const Limits& l = limits[v.desk ? 1 : 0];
    if (v.table.round.on || v.moment.stage == Stage::Throwing || (v.moment.stage == Stage::Rolling && v.moment.sign <= 0)) return "No more bets";
    if (v.moment.stage != Stage::Betting && !v.outcome.staked) return "Wait for the next round";
    if (v.moment.stage != Stage::Betting && v.outcome.known) return v.outcome.paid ? color = 0x54E717, "You get " + money((float)v.outcome.paid) : "Nothing this time";
    if (v.hover >= 0) return nameOf(v.hover) + ", pays " + std::to_string(payout(spots()[(size_t)v.hover].kind)) + " to 1";
    return color = 0xBCBCBC, "From " + money((float)l.least) + " a spin, no table limit";
}

static bool corner(const View& v, float shown) {
    ImVec2 size{boxWide * G, boxHigh * G};
    bool over = begin("roulette box", {std::floor(screen().x - size.x - side * G), std::floor(side * G)}, size, shown);
    ImDrawList* d = ImGui::GetWindowDrawList();
    int stake = sum(v.moment.stage == Stage::Betting && !v.table.round.on ? v.table.slip : v.table.round.on ? v.table.round.bets : v.outcome.bets);
    auto row = [&](float y, const char* name, const std::string& value, unsigned color) {
        hudText(d, inside(12, y), name, 14, 0xBCBCBC);
        hudText(d, inside(boxWide - 12, y), value, 16, color, 1);
    };
    row(18, "Total bet", money((float)stake), 0xFFFFFF);
    if (v.left > 0) hudText(d, inside(boxWide / 2 + 4, 18), "Spin in " + std::to_string((int)std::ceil(v.left)) + " s", 12, v.left <= lastCall ? 0xFFFFFF : 0xBCBCBC, 0.5f);
    row(41, "Cash", money(v.cash), 0x54E717);
    if (v.table.history.empty()) hudText(d, inside(12, 67), "No numbers yet", 12, 0xBCBCBC);
    for (size_t i = 0; i < v.table.history.size() && i < 9; i++) {
        ImVec2 a = inside(12 + 25.4f * (float)i, 57), b{a.x + 22 * G, a.y + 20 * G};
        d->AddRectFilled(a, b, tone(colourOf(v.table.history[i])), 4 * G);
        if (!i) d->AddRect(a, b, tone(0xFFFFFF), 4 * G, 0, 1.4f * G);
        hudText(d, {(a.x + b.x) / 2, (a.y + b.y) / 2}, std::to_string(v.table.history[i]), 12, 0xFFFFFF, 0.5f);
    }
    unsigned color = 0xFFFFFF;
    std::string line = pointed(v, color);
    hudText(d, inside(12, 99), fit(line, 14, (boxWide - 24) * G), 14, color);
    finish();
    return over;
}

static void sign(const View& v) {
    float aspect = screen().x / std::max(1.f, screen().y), sx = 0, sy = 0, a = v.moment.sign;
    if (a <= 0 || !v.outcome.known || !seen(v.eye, aspect, {made.wheelX, made.wheelHigh + 0.26f, made.wheelZ}, sx, sy)) return;
    int n = v.outcome.number;
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, a);
    ImDrawList* d = ImGui::GetBackgroundDrawList();
    ImVec2 c{std::floor(sx * screen().x), std::floor(std::max(sy * screen().y, 90 * G) - 10 * G * (1 - a))};
    shade(d, {c.x - 170 * G, c.y - 78 * G}, {c.x + 170 * G, c.y + 100 * G}, 0.44f);
    d->AddRectFilled({c.x - 40 * G, c.y - 40 * G}, {c.x + 40 * G, c.y + 40 * G}, tone(colourOf(n)), 12.8f * G);
    d->AddRect({c.x - 40 * G, c.y - 40 * G}, {c.x + 40 * G, c.y + 40 * G}, tone(0xE8D9A8), 12.8f * G, 0, 2 * G);
    hudText(d, {c.x, c.y - 2 * G}, std::to_string(n), 44, 0xFFFFFF, 0.5f);
    hudText(d, {c.x, c.y + 60 * G}, v.outcome.paid ? money((float)v.outcome.paid) : !n ? "Zero" : red(n) ? "Red" : "Black", 24, v.outcome.paid ? 0x54E717 : 0xFFFFFF, 0.5f);
    ImGui::PopStyleVar();
}

void overlay(const View& v, float shown) {
    ImGuiIO& io = ImGui::GetIO();
    Pointer p;
    p.aspect = screen().x / std::max(1.f, screen().y), p.top = 24 * G / std::max(1.f, screen().y), p.bottom = 70 * G / std::max(1.f, screen().y);
    p.x = io.MousePos.x / std::max(1.f, screen().x), p.y = io.MousePos.y / std::max(1.f, screen().y);
    if (shown <= 0) return point(p);
    bool ready = v.settled && shown > 0.5f && !game::menuOpen();
    sign(v);
    bool over = corner(v, shown);
    over |= strip(v, shown, ready);
    p.on = ready && !over && p.x >= 0 && p.y >= 0 && p.x <= 1 && p.y <= 1;
    point(p);
    if (!p.on || v.moment.stage != Stage::Betting) return;
    int amount = limits[v.desk ? 1 : 0].chips[picked];
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) act({"put", amount, p.x, p.y});
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) act({"take", amount, p.x, p.y});
}
}
