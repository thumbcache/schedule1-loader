#include "fights.hpp"
#include "style.hpp"
#include <algorithm>

namespace fights {
using namespace ui;

static constexpr unsigned faint = 0xBCBCBC, good = 0x54E717, bad = 0xFF6161;
static int bet = 0, wagered = 100;

static void line(ImVec2 p, float x, float y, const std::string& text, float px, unsigned rgb = 0xFFFFFF) { write({p.x + x * G, p.y + y * G}, text.c_str(), px, tone(rgb)); }
static void right(ImVec2 p, float x, float y, const std::string& text, float px, unsigned rgb = 0xFFFFFF) { line({p.x - measure(text.c_str(), px).x, p.y}, x, y, text, px, rgb); }
static std::string dollars(int n) { return ui::money(n); }
static std::string times(float odds) {
    char text[16];
    snprintf(text, sizeof text, "x%.2f", odds);
    return text;
}

static ImVec2 box(float h, float strength) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + ImGui::GetContentRegionAvail().x, p.y + h * G}, tone(0xFFFFFF, strength));
    return p;
}
static void below(ImVec2 p, float h) {
    ImGui::SetCursorScreenPos({p.x, p.y + h * G});
    ImGui::Dummy({1, 0});
}
static bool button(const char* label, ImVec2 at, float w, bool can, bool main) {
    ImGui::SetCursorScreenPos(at);
    return press(label, {w * G, 30 * G}, !can ? Press::Off : main ? Press::Main : Press::Plain, 14);
}

static void amount(const char* title, int& value, int least) {
    static const int steps[] = {0, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000, 100000, 200000, 500000, 1000000, 2000000, 5000000, 10000000, 50000000};
    ImGui::PushID(title);
    ImVec2 p = box(44, 0.08f);
    float w = ImGui::GetContentRegionAvail().x / G;
    line(p, 14, 22, title, 14);
    int at = int(std::lower_bound(std::begin(steps), std::end(steps), value) - std::begin(steps));
    bool less = at > 0 && steps[at - 1] >= least, more = at < (int)std::size(steps) - 1;
    if (button("-", {p.x + (w - 176) * G, p.y + 7 * G}, 34, less, false)) value = steps[at - 1];
    std::string text = value ? dollars(value) : "None";
    line(p, w - 101 - measure(text.c_str(), 15).x / G / 2 + 12, 22, text, 15);
    if (button("+", {p.x + (w - 44) * G, p.y + 7 * G}, 34, more, false)) value = steps[at + 1];
    below(p, 50);
    ImGui::PopID();
}

static void fighterRow(const View& v, int i) {
    const Fighter& f = ladder[(size_t)i];
    const Board& b = v.board;
    bool can = allowed(b, i), beaten = i < b.beaten, last = i + 1 == (int)ladder.size();
    ImGui::PushID(i);
    ImVec2 p = box(58, i == b.beaten ? 0.10f : 0.04f);
    float w = ImGui::GetContentRegionAvail().x / G;
    line(p, 14, 19, f.name, 16, can ? 0xFFFFFF : 0x808080);
    line(p, 14, 41, can ? fit(f.about, 12, (w - 420) * G) : last ? "The champion" : "Beat the others first", 12, can ? faint : 0x707070);
    if (beaten) line(p, 26 + measure(f.name, 16).x / G, 19, "Beaten", 12, good);
    right(p, w - 236, 19, "Prize " + dollars(prizeOf(b, i)), 14, can ? 0xFFFFFF : 0x808080);
    right(p, w - 236, 41, bet ? "Own bet pays " + times(ownOdds(b, i)) : "", 12, faint);
    int cost = f.fee + bet;
    bool pays = can && v.cash >= cost && v.health >= fitEnough && b.fought < boutsPerNight && v.people;
    std::string label = "Fight for " + dollars(cost);
    if (can && button(label.c_str(), {p.x + (w - 214) * G, p.y + 14 * G}, 200, pays, true)) act("enter " + std::to_string(i) + " " + std::to_string(bet));
    below(p, 63);
    ImGui::PopID();
}

static void fightPage(const View& v) {
    amount("Bet on yourself", bet, 0);
    for (int i = 0; i < (int)ladder.size(); i++) fighterRow(v, i);
    if (v.health < fitEnough) hintText("You are too hurt to fight. Heal up first.");
    hintText("Fists only. Leaving the ring or pulling a weapon loses the bout. If you go down you wake up outside with everything you had.");
}

static void sideRow(const View& v, bool first) {
    const Card& c = v.board.card;
    const Fighter& f = ladder[(size_t)(first ? c.a : c.b)];
    ImGui::PushID(first);
    ImVec2 p = box(64, 0.04f);
    float w = ImGui::GetContentRegionAvail().x / G, odds = oddsOf(c, first);
    line(p, 14, 21, f.name, 17);
    line(p, 14, 45, fit(f.about, 12, (w - 360) * G), 12, faint);
    right(p, w - 236, 21, times(odds), 17);
    right(p, w - 236, 45, "Pays " + dollars(paysOn(wagered, odds)), 12, faint);
    std::string label = "Bet " + dollars(wagered);
    bool can = v.cash >= wagered && v.people;
    if (button(label.c_str(), {p.x + (w - 214) * G, p.y + 17 * G}, 200, can, true)) act("wager " + std::to_string(first) + " " + std::to_string(wagered));
    below(p, 69);
    ImGui::PopID();
}

static void betPage(const View& v) {
    amount("Your bet", wagered, leastBet);
    sideRow(v, true), sideRow(v, false);
    hintText("The next bout starts when you have placed your bet. The house keeps a tenth.");
}

void panel(const View& v, float shown) {
    static const char* tabs[] = {"Your fight", "Bets"};
    static int tab;
    float w = 660, h = 610;
    gamePanel("fights", "Fight Night", w, h, shown, Look::Red);
    gameTabs(tabs, 2, tab);
    gameContent(tabs[tab], w - 40, h - 80 - 64);
    if (tab == 0) fightPage(v);
    else betPage(v);
    endGameContent();
    const Board& b = v.board;
    std::string left = tab == 0 ? std::to_string(std::max(0, boutsPerNight - b.fought)) + " bouts left tonight, " + std::to_string(b.won) + " won, " + std::to_string(b.lost) + " lost" : std::to_string(b.betted) + (b.betted == 1 ? " bet tonight" : " bets tonight");
    write(inside(20, h - 34), fit(left + ". You have " + money(v.cash), 13, (w - 170) * G).c_str(), 13, tone(faint));
    ImGui::SetCursorScreenPos(inside(w - 134, h - 50));
    if (press("Close", {114 * G, 34 * G}, Press::Plain)) close();
    endGamePanel();
}

static void corner(ImDrawList* d, float x, float y, float w, const std::string& name, float part, float side) {
    part = std::clamp(part, 0.f, 1.f);
    float from = side ? x + w * (1 - part) : x;
    hudText(d, {x + w * side, y + 18 * G}, fit(name, 17, w), 17, 0xFFFFFF, side);
    d->AddRectFilled({x, y + 36 * G}, {x + w, y + 44 * G}, tone(0xFFFFFF, 0.16f), 2 * G);
    if (part > 0) d->AddRectFilled({from, y + 36 * G}, {from + w * part, y + 44 * G}, tone(part < 0.3f ? 0xDD4949 : 0x54E717), 2 * G);
}

static void counting(int count) {
    std::string big = std::to_string(std::max(1, count));
    ImVec2 m = measure(big.c_str(), 88, semiItalic);
    Slot s = slot("count", ui::Place::Middle, {m.x + 160 * G, m.y}, 95);
    if (!s) return;
    ImDrawList* d = hudShade(s, 0.5f);
    hudText(d, {s.at.x + s.size.x / 2, s.at.y + s.size.y / 2}, big, 88, 0xFFFFFF, 0.5f, semiItalic);
    endHudBox();
}

void hud(const View& v) {
    bool mine = v.bout.kind == Kind::Mine;
    if (v.ring.stage == Stage::Count) counting(v.ring.count);
    float w = 640 * G, each = 256 * G;
    Slot s = slot("bout", ui::Place::Top, {w, 58 * G}, 60);
    if (!s) return;
    ImDrawList* d = hudBox(s);
    std::string first = mine ? "You" : ladder[(size_t)v.bout.a].name, second = ladder[(size_t)std::max(0, mine ? v.bout.a : v.bout.b)].name;
    corner(d, s.at.x + 16 * G, s.at.y, each, first, mine ? (v.health - downAt) / (100 - downAt) : v.left, 1);
    corner(d, s.at.x + w - 16 * G - each, s.at.y, each, second, mine ? v.left : v.right, 0);
    int left = std::max(0, int(longest - v.ring.clock));
    char text[16] = "vs";
    if (v.ring.stage == Stage::Fighting) snprintf(text, sizeof text, "%d:%02d", left / 60, left % 60);
    hudText(d, {s.at.x + w / 2, s.at.y + 29 * G}, text, 20, v.ring.stage == Stage::Fighting ? 0xFFFFFF : 0xBCBCBC, 0.5f);
    endHudBox();
}

void banner(const std::string& title, const std::string& under, float strength) { message(title, under, strength); }
}
