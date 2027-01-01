#include "roster.hpp"
#include "camera_options.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>

namespace roster {
using namespace ui;
static float strength = 1;

static ImU32 ink(unsigned rgb, float a = 1) { return tone(rgb, a * strength); }
static void text(ImDrawList* d, float x, float y, const std::string& s, float px, ImU32 colour) { d->AddText(semi, em(px), {std::floor(x), std::floor(y - em(px) / 2)}, colour, s.c_str()); }
static float width(const std::string& s, float px) { return measure(s.c_str(), px).x; }

static void signal(ImDrawList* d, float x, float y, int ping) {
    int have = bars(ping);
    unsigned colour = have >= 3 ? 0x54E717 : have == 2 ? 0xE5882A : 0xFF6161;
    for (int i = 0; i < 4; i++) {
        float h = (4 + i * 3) * G, left = x + i * 5 * G;
        d->AddRectFilled({left, y + 7 * G - h}, {left + 3 * G, y + 7 * G}, i < have ? ink(colour) : ink(0xFFFFFF, 0.18f));
    }
}

static void healthBar(ImDrawList* d, float x, float y, float w, int health) {
    d->AddRectFilled({x, y - 2 * G}, {x + w, y + 2 * G}, ink(0xFFFFFF, 0.18f), 2 * G);
    if (health > 0) d->AddRectFilled({x, y - 2 * G}, {x + w * std::min(health, 100) / 100.f, y + 2 * G}, ink(health > 50 ? 0x54E717 : health > 25 ? 0xE5882A : 0xFF6161), 2 * G);
}

static void line(ImDrawList* d, const Row& r, float x, float y, float w) {
    float bright = r.here ? 1 : 0.5f, middle = y + 17 * G;
    d->AddRectFilled({x, y}, {x + w, y + 34 * G}, ink(0xFFFFFF, r.me ? 0.11f : 0.05f));
    d->AddRectFilled({x, y}, {x + 3 * G, y + 34 * G}, ink(r.colour, bright));
    std::string name = fit(r.name, 15, (r.host && r.me ? 140 : r.host || r.me ? 170 : 208) * G);
    text(d, x + 14 * G, middle, name, 15, ink(0xFFFFFF, bright));
    float after = x + 22 * G + width(name, 15);
    if (r.host) text(d, after, middle, "Host", 11.5f, ink(0xFFE066, bright)), after += width("Host", 11.5f) + 8 * G;
    if (r.me) text(d, after, middle, "You", 11.5f, ink(0xBCBCBC));
    text(d, x + 236 * G, middle, r.doing, 12.5f, ink(r.stars ? 0xFF6161 : 0xCFCFCF, bright));
    if (!r.here) return;
    text(d, x + 340 * G, middle, shorten(r.place, 16), 12.5f, ink(0xBCBCBC));
    std::string away = r.me ? "" : distanceText(r.distance);
    text(d, x + 516 * G - width(away, 12.5f), middle, away, 12.5f, ink(0xBCBCBC));
    if (r.health >= 0) healthBar(d, x + 532 * G, middle, 62 * G, r.health);
    if (r.host) return;
    std::string ping = r.ping < 0 ? "" : std::to_string(r.ping) + " ms";
    text(d, x + 660 * G - width(ping, 11.5f), middle, ping, 11.5f, ink(0xBCBCBC));
    signal(d, x + w - 30 * G, middle, r.ping);
}

void board(const View& v, float shown) {
    size_t most = (size_t)std::max(1.f, (room(ui::Place::Board) / G - 92) / 37), count = std::min({v.rows.size(), (size_t)16, most});
    float w = 724 * G, h = (56 + count * 37 + 36) * G;
    Slot s = slot("players", ui::Place::Board, {w, h}, 90);
    if (!s) return;
    s.alpha *= std::clamp(shown, 0.f, 1.f);
    ImDrawList* d = hudBox(s);
    float x = s.at.x, y = s.at.y;
    hudText(d, {x + 18 * G, y + 27 * G}, fit(v.title, 19, w - 60 * G - width(v.count, 14)), 19, 0xFFFFFF);
    text(d, x + w - 18 * G - width(v.count, 14), y + 27 * G, v.count, 14, ink(0xCFCFCF));
    float at = y + 50 * G;
    for (size_t i = 0; i < count; i++, at += 37 * G) line(d, v.rows[i], x + 12 * G, at, w - 24 * G);
    text(d, x + 18 * G, y + h - 19 * G, v.time, 12.5f, ink(0xBCBCBC));
    std::string more = v.rows.size() > count ? "and " + std::to_string(v.rows.size() - count) + " more" : "";
    text(d, x + w - 18 * G - width(more, 12.5f), y + h - 19 * G, more, 12.5f, ink(0xBCBCBC));
    endHudBox();
}

static void shadowed(ImDrawList* d, float x, float y, const std::string& s, float px, unsigned rgb, float a) {
    text(d, x + 1, y + 1, s, px, tone(0, 0.8f * a));
    text(d, x, y, s, px, tone(rgb, a));
}

static void tag(ImDrawList* d, const Tag& t, ImVec2 size) {
    float x = t.x * size.x, y = t.y * size.y - 12 * G;
    std::string name = shorten(t.name, 24), under = t.down ? "Down" : t.distance > 12 ? distanceText(t.distance) : "";
    float wide = width(name, 14);
    if (!clear({x - wide / 2, y - 24 * G}, {wide, 40 * G})) return;
    shadowed(d, x - wide / 2, y, name, 14, t.colour, t.strength);
    if (!under.empty()) shadowed(d, x - width(under, 11) / 2, y - 15 * G, under, 11, t.down ? 0xFF6161 : 0xDDDDDD, t.strength);
    if (t.health < 0 || t.health >= 100 || t.down) return;
    strength = t.strength;
    healthBar(d, x - 24 * G, y + 12 * G, 48 * G, t.health);
    strength = 1;
}

static void spot(ImDrawList* d, const Spot& s, ImVec2 size) {
    ImVec2 c{s.at.x * size.x, s.at.y * size.y};
    float r = 8 * G;
    if (!clear({c.x - 24 * G, c.y - 32 * G}, {48 * G, 64 * G})) return;
    d->AddQuadFilled({c.x, c.y - r - 2}, {c.x + r + 2, c.y}, {c.x, c.y + r + 2}, {c.x - r - 2, c.y}, tone(0, 0.7f * s.strength));
    d->AddQuadFilled({c.x, c.y - r}, {c.x + r, c.y}, {c.x, c.y + r}, {c.x - r, c.y}, tone(s.colour, s.strength));
    if (s.at.off) {
        float a = s.at.angle, cs = std::cos(a), sn = std::sin(a);
        ImVec2 tip{c.x + cs * 22 * G, c.y + sn * 22 * G}, base{c.x + cs * 13 * G, c.y + sn * 13 * G};
        d->AddTriangleFilled(tip, {base.x - sn * 6 * G, base.y + cs * 6 * G}, {base.x + sn * 6 * G, base.y - cs * 6 * G}, tone(s.colour, s.strength));
    }
    std::string line = shorten(s.name, 18) + "  " + distanceText(s.distance);
    float half = width(line, 12) / 2, x = std::clamp(c.x, half + 8 * G, std::max(half + 8 * G, size.x - half - 8 * G));
    shadowed(d, x - half, c.y + (s.at.y > 0.8f ? -24 : 22) * G, line, 12, 0xFFFFFF, s.strength);
}

void overlay(const View& v) {
    ImDrawList* d = ImGui::GetBackgroundDrawList();
    ImVec2 size = ImGui::GetIO().DisplaySize;
    for (auto& t : v.tags) tag(d, t, size);
    for (auto& s : v.spots) spot(d, s, size);
}

void optionRows() {
    auto tick = [](const char* label, std::atomic<bool>& value) {
        bool on = value;
        if (gameTick(label, on)) value = on;
    };
    tick("Player list", options.list);
    camera::keyRow("Hold to show the list", options.listKey);
    hintText("A short tap on Tab still opens the phone. Hold it for the list.");
    tick("Names above friends", options.tags);
    tick("Names of friends on the map", options.map);
    tick("Marks from friends", options.marks);
    camera::keyRow("Mark a spot for friends", options.markKey);
    tick("Say who joins and leaves", options.news);
    hintText("Names hide behind walls. A mark stays for 12 seconds and only players with the mod see it.");
}
}
