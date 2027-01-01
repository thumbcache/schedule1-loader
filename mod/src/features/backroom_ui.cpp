#include "backroom.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>

namespace backroom {
using namespace ui;
static constexpr float cardWide = 84, cardHigh = 118;

static void centred(ImDrawList* d, float x, float y, const std::string& text, float px, unsigned rgb = 0xFFFFFF) {
    ImVec2 m = measure(text.c_str(), px);
    d->AddText(semi, em(px), {x - m.x / 2, y - m.y / 2}, tone(rgb), text.c_str());
}

static void heart(ImDrawList* d, ImVec2 c, float s, ImU32 col, float way) {
    float r = s * 0.27f;
    d->AddCircleFilled({c.x - r * 0.92f, c.y - r * 0.5f * way}, r, col, 24);
    d->AddCircleFilled({c.x + r * 0.92f, c.y - r * 0.5f * way}, r, col, 24);
    ImVec2 a{c.x - r * 1.82f, c.y - r * 0.05f * way}, b{c.x + r * 1.82f, c.y - r * 0.05f * way}, tip{c.x, c.y + s * 0.5f * way};
    if (way > 0) d->AddTriangleFilled(a, b, tip, col);
    else d->AddTriangleFilled(a, tip, b, col);
    d->AddTriangleFilled({c.x - r, c.y}, {c.x, c.y - r * 0.8f * way}, {c.x + r, c.y}, col);
}
static void stem(ImDrawList* d, ImVec2 c, float s, ImU32 col) { d->AddTriangleFilled({c.x, c.y}, {c.x + s * 0.17f, c.y + s * 0.5f}, {c.x - s * 0.17f, c.y + s * 0.5f}, col); }

static void suit(ImDrawList* d, int kind, ImVec2 c, float s) {
    ImU32 col = tone(kind == 1 || kind == 2 ? 0xC62828 : 0x1B1B1F);
    if (kind == 1) return heart(d, c, s, col, 1);
    if (kind == 2) return d->AddQuadFilled({c.x, c.y - s * 0.52f}, {c.x + s * 0.36f, c.y}, {c.x, c.y + s * 0.52f}, {c.x - s * 0.36f, c.y}, col);
    stem(d, c, s, col);
    if (kind == 0) return heart(d, {c.x, c.y - s * 0.02f}, s, col, -1);
    float r = s * 0.22f;
    d->AddCircleFilled({c.x, c.y - s * 0.26f}, r, col, 24);
    d->AddCircleFilled({c.x - s * 0.24f, c.y + s * 0.08f}, r, col, 24);
    d->AddCircleFilled({c.x + s * 0.24f, c.y + s * 0.08f}, r, col, 24);
    d->AddCircleFilled({c.x, c.y}, s * 0.12f, col, 16);
}

static void drawCard(ImDrawList* d, ImVec2 p, int card, bool hidden) {
    float w = cardWide * G, h = cardHigh * G, r = 7 * G;
    d->AddRectFilled({p.x + 2 * G, p.y + 3 * G}, {p.x + w + 2 * G, p.y + h + 3 * G}, tone(0, 0.35f), r);
    d->AddRectFilled(p, {p.x + w, p.y + h}, tone(0xF4F1EA), r);
    if (hidden) {
        d->AddRectFilled({p.x + 6 * G, p.y + 6 * G}, {p.x + w - 6 * G, p.y + h - 6 * G}, tone(0x7A1D2B), 4 * G);
        for (int i = 0; i < 5; i++)
            for (int j = 0; j < 7; j++) {
                ImVec2 c{p.x + (16 + 13 * (float)i) * G, p.y + (17 + 14 * (float)j) * G};
                d->AddQuadFilled({c.x, c.y - 4 * G}, {c.x + 4 * G, c.y}, {c.x, c.y + 4 * G}, {c.x - 4 * G, c.y}, tone(0xC9893A, 0.55f));
            }
        return;
    }
    static const char* names[] = {"A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"};
    int kind = card / 13;
    d->AddText(semi, em(22), {p.x + 8 * G, p.y + 4 * G}, tone(kind == 1 || kind == 2 ? 0xC62828 : 0x1B1B1F), names[card % 13]);
    suit(d, kind, {p.x + 16 * G, p.y + 42 * G}, 15 * G);
    suit(d, kind, {p.x + w * 0.58f, p.y + h * 0.6f}, 44 * G);
}

static void row(ImDrawList* d, float x, float y, float room, const std::vector<int>& cards, int shown) {
    int n = std::min((int)cards.size(), std::max(shown, 2));
    if (!n) return;
    float step = std::min((cardWide + 12) * G, (room - cardWide * G) / (float)std::max(1, n - 1)), left = x - (step * (float)(n - 1) + cardWide * G) / 2;
    for (int i = 0; i < n; i++) drawCard(d, {left + step * (float)i, y}, cards[(size_t)i], i >= shown);
}

static std::string count(const std::vector<int>& cards, int shown) {
    std::vector<int> open(cards.begin(), cards.begin() + std::min((int)cards.size(), shown));
    return std::to_string(worth(open));
}

static bool button(const char* label, float x, float y, float w, bool can, bool main) {
    ImGui::SetCursorScreenPos(inside(x, y));
    return press(label, {w * G, 40 * G}, !can ? Press::Off : main ? Press::Main : Press::Plain);
}

static void cloth(ImDrawList* d, const View& v, float w) {
    ImVec2 a = inside(20, 58), b = inside(w - 20, 428);
    float middle = (a.x + b.x) / 2, room = b.x - a.x - 48 * G;
    d->AddRectFilled(a, b, tone(0x123A2A), 10 * G);
    d->AddRect({a.x + 8 * G, a.y + 8 * G}, {b.x - 8 * G, b.y - 8 * G}, tone(0xC9A24A, 0.45f), 8 * G, 0, 1.5f * G);
    const Hand& h = v.last;
    if (h.phase == Phase::None) {
        centred(d, middle, (a.y + b.y) / 2 - 12 * G, "Place your bet", 24);
        return centred(d, middle, (a.y + b.y) / 2 + 20 * G, "Blackjack pays 3 to 2. The house takes 5% of every win.", 14, 0xBFD3C6);
    }
    bool done = h.phase == Phase::Done;
    int shown = !done ? 1 : v.settled ? (int)h.house.size() : std::min((int)h.house.size(), 1 + int(v.since / turnTime));
    row(d, middle, a.y + 38 * G, room, h.house, shown);
    row(d, middle, b.y - (cardHigh + 38) * G, room, h.mine, (int)h.mine.size());
    centred(d, middle, a.y + 23 * G, "House " + count(h.house, shown), 14, 0xBFD3C6);
    centred(d, middle, b.y - 22 * G, "You " + count(h.mine, 99) + ", bet " + money((float)h.staked), 14, 0xBFD3C6);
    if (!v.settled) return;
    Result r = resultOf(h);
    std::string word = wordFor(r);
    if (v.paid) word += ", " + money((float)v.paid) + " back";
    float y = (a.y + b.y) / 2, half = measure(word.c_str(), 20).x / 2 + 22 * G;
    d->AddRectFilled({middle - half, y - 19 * G}, {middle + half, y + 19 * G}, tone(0, 0.82f), 6 * G);
    centred(d, middle, y, word, 20, v.paid > h.staked ? 0x8BE07A : v.paid ? 0xFFFFFF : 0xFF8A80);
}

static void betting(const View& v, float w) {
    static int choice = 0;
    float x = 20;
    for (int i = 0; i < (int)std::size(bets); i++) {
        std::string label = money((float)bets[i]);
        if (button(label.c_str(), x, 444, 92, v.cash >= (float)bets[i], i == choice)) choice = i;
        x += 100;
    }
    bool can = v.cash >= (float)bets[choice] && v.table.hands < handsPerNight && v.table.profit < nightStop;
    if (button("Deal", w - 170, 444, 150, can, true)) act("deal " + std::to_string(bets[choice]));
}

static void playing(const View& v, float w) {
    float each = (w - 60) / 3;
    bool more = canDouble(v.table) && v.cash >= (float)v.table.hand.bet;
    if (button("Hit", 20, 444, each, true, true)) act("hit");
    if (button("Stand", 30 + each, 444, each, true, false)) act("stand");
    if (button("Double", 40 + each * 2, 444, each, more, false)) act("double");
}

void panel(const View& v, float shown) {
    float w = 760, h = 550;
    gamePanel("backroom", "The High Table", w, h, shown, Look::Red);
    cloth(ImGui::GetWindowDrawList(), v, w);
    if (v.table.hand.phase == Phase::None) betting(v, w);
    else if (v.table.hand.phase == Phase::Playing) playing(v, w);
    const Table& t = v.table;
    std::string line = std::to_string(std::max(0, handsPerNight - t.hands)) + " hands left tonight, " + (t.profit < 0 ? "down " : "up ") + money((float)std::abs(t.profit)) + ". You have " + money(v.cash);
    if (t.profit >= nightStop) line = "The house has had enough of you tonight. You have " + money(v.cash);
    write(inside(20, h - 26), fit(line, 13, (w - 170) * G).c_str(), 13, tone(0xBCBCBC));
    ImGui::SetCursorScreenPos(inside(w - 134, h - 44));
    if (press("Close", {114 * G, 34 * G}, Press::Plain)) close();
    endGamePanel();
}
}
