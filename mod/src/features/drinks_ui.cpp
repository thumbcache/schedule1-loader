#include "common.hpp"
#include "drinks.hpp"
#include "drinks_art.hpp"
#include "hook.hpp"
#include "imgui_internal.h"
#include "servers.hpp"
#include "style.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <utility>

namespace drinks {
using ui::G;
using ui::inside;
using ui::tone;
using ui::write;

enum Phase { Pouring, Blending, Shown };
struct Hand { ImVec2 at, move; bool down = false; };
struct Counter {
    Mix mix;
    Phase phase = Pouring;
    int bottle = -1;
    std::vector<std::pair<int, int>> used;
    Pour pour;
    int seed = 1;
    Blend blend;
    float pace = 0, tilt = 0, angle = 0, clock = 0, shake = 0, spill = 0;
    Result result;
    bool first = false;
};

static constexpr float width = 1180, height = 700, sceneX = 285, sceneY = 90, sceneW = 580, sceneH = 590, topY = 545, centerX = 505, textX = 575;
static constexpr float glassScale = 1650, bottleScale = 1020;
static std::atomic<bool> open{false};
static std::atomic<int> wanted{-1};
static std::atomic<bool> fresh{false};
static Counter now;
static int tab, bot;

bool barOpen() { return open; }
void openBar(int bottle) {
    wanted = bottle, fresh = true;
    open = true;
}
void closeBar() { open = false; }
void setBot(int scene) { bot = scene; }

static void reset(int bottle) {
    Glass glass = now.mix.glass;
    now = {};
    now.mix.glass = glass;
    now.bottle = bottle;
    now.seed = GetTickCount() % 97;
}

static int usedOf(int bottle) {
    int sum = 0;
    for (auto [b, n] : now.used) sum += b == bottle ? n : 0;
    return sum;
}

static int leftOf(const View& v, int bottle) {
    for (auto& row : v.shelf)
        if (row.bottle == bottle) return row.left - usedOf(bottle);
    return 0;
}

static void picture(const std::string& name, ImVec2 a, ImVec2 b, float alpha = 1, unsigned rgb = 0xFFFFFF) {
    if (ImTextureID t = art::find(name)) ImGui::GetWindowDrawList()->AddImage(t, a, b, {0, 1}, {1, 0}, tone(rgb, alpha));
}

static void icon(const char* model, ImVec2 at, float size, float alpha = 1, unsigned rgb = 0xFFFFFF) { picture(std::string("icon_") + model, at, {at.x + size, at.y + size}, alpha, rgb); }

static void centered(float x, float y, const char* text, float px, ImU32 color, ImFont* f = ui::semi) {
    ImVec2 p = inside(x, y);
    write({p.x - ui::measure(text, px, f).x / 2, p.y}, text, px, color, f);
}

static void addIce() {
    now.mix.ice = true;
    for (int i = 0; i < (int)bottles().size(); i++)
        if (bottles()[i].part == Ice) now.used.push_back({i, 1});
}

static void choose(int bottle, int left) {
    if (now.phase != Pouring || left <= 0 || (now.pour.begun && !now.pour.finished)) return;
    if (bottles()[bottle].part != Ice) return now.bottle = bottle, now.pour = {}, now.seed += 13, void();
    if (!now.mix.ice && now.mix.room() > 0.4f) addIce();
}

static void shelfRow(const View& v, const ShelfRow& row, float w) {
    const Bottle& b = bottles()[row.bottle];
    int left = row.left - usedOf(row.bottle);
    ImGui::PushID(row.bottle);
    ImVec2 p = ImGui::GetCursorScreenPos(), size{w, 44 * G};
    if (ImGui::InvisibleButton("##row", size)) choose(row.bottle, leftOf(v, row.bottle));
    bool lit = now.bottle == row.bottle && now.phase == Pouring;
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, {p.x + size.x, p.y + size.y}, lit ? tone(0x278218, 0.75f) : ImGui::IsItemHovered() && left > 0 ? tone(0x000000, 0.4f) : tone(0xFFFFFF, 0.04f), 4 * G);
    float dim = left > 0 ? 1 : 0.35f;
    icon(b.model, {p.x + 5 * G, p.y + 3 * G}, 38 * G, dim);
    write({p.x + 50 * G, p.y + 15 * G}, b.name, 13, tone(0xFFFFFF, dim));
    std::string rest = std::string(partInfo[b.part].name) + ", " + std::to_string(std::max(left, 0)) + " left";
    write({p.x + 50 * G, p.y + 31 * G}, rest.c_str(), 11, tone(lit ? 0xE0E0E0 : 0xBCBCBC, dim));
    ImGui::PopID();
}

static void shelf(const View& v) {
    write(inside(20, 102), "Your bottles", 14, tone(0xFFFFFF));
    ImGui::SetCursorScreenPos(inside(20, 118));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {4 * G, 4 * G});
    ImGui::BeginChild("##shelf", {252 * G, 562 * G});
    float w = 240 * G;
    for (auto& row : v.shelf) shelfRow(v, row, w);
    if (v.shelf.empty()) ui::hintText("Nothing to pour. The gas station"), ui::hintText("sells bottles, mixers and ice.");
    ImGui::EndChild();
    ImGui::PopStyleVar();
}

static float radiusAt(const GlassInfo& g, float y) {
    float t = std::clamp((y - g.low) / (g.top - g.low), 0.f, 1.f) * 11;
    int i = std::min((int)t, 10);
    if (!i && g.low < 0.05f) return g.radius[1];
    return g.radius[i] + (g.radius[i + 1] - g.radius[i]) * (t - i);
}

static float surfaceOf(const Mix& m, float extra) {
    const GlassInfo& g = glassInfo[m.glass];
    float part = std::clamp((m.volume() + extra + (m.ice ? 0.4f : 0)) / g.room, 0.f, 1.f), sum = 0, whole = 0;
    if (part <= 0) return g.low;
    for (int i = 0; i < 60; i++) {
        float r = radiusAt(g, g.low + (g.full - g.low) * (i + 0.5f) / 60);
        whole += r * r;
    }
    for (int i = 0; i < 60; i++) {
        float y = g.low + (g.full - g.low) * (i + 0.5f) / 60, r = radiusAt(g, y);
        if ((sum += r * r) >= whole * part) return y;
    }
    return g.full;
}

struct Tint { float r = 0, g = 0, b = 0, a = 0; ImU32 with(float light, float alpha) const { return ImGui::ColorConvertFloat4ToU32({std::min(r * light, 1.f), std::min(g * light, 1.f), std::min(b * light, 1.f), a * alpha * ImGui::GetStyle().Alpha}); } };

static Tint tintOf(const Mix& m, int extra, float amount) {
    float weight = 0, body = 0, total = 0;
    Tint t;
    for (int i = 0; i < PartCount; i++) {
        float have = m.amount[i] + (i == extra ? amount : 0), k = have * partInfo[i].body;
        unsigned c = partInfo[i].color;
        t.r += (c >> 16 & 255) / 255.f * k, t.g += (c >> 8 & 255) / 255.f * k, t.b += (c & 255) / 255.f * k;
        weight += k, body += k, total += have;
    }
    if (weight > 0) t.r /= weight, t.g /= weight, t.b /= weight;
    t.a = total > 0 ? std::clamp(0.16f + body / total * 1.5f, 0.18f, 0.96f) : 0;
    return t;
}

static ImVec2 glassPoint(float x, float y) { return inside(centerX + x * glassScale, topY - y * glassScale); }

static void drawLiquid(const Mix& m, int extra, float amount) {
    const GlassInfo& g = glassInfo[m.glass];
    float top = surfaceOf(m, amount);
    if (top <= g.low + 0.0004f) return;
    Tint t = tintOf(m, extra, amount);
    ImDrawList* d = ImGui::GetWindowDrawList();
    constexpr int rows = 40;
    ImVec2 last[2] = {};
    for (int i = 0; i <= rows; i++) {
        float y = g.low + (top - g.low) * i / rows, r = radiusAt(g, y);
        ImVec2 a = glassPoint(-r, y), b = glassPoint(r, y);
        if (i) d->AddQuadFilled(last[0], a, b, last[1], t.with(1, 1));
        last[0] = a, last[1] = b;
    }
    float wide = radiusAt(g, top) * glassScale * G, flat = std::max(wide * 0.09f, 2.f);
    d->AddEllipseFilled(glassPoint(0, top), {wide, flat}, t.with(1.25f, 1));
}

static void drawIce(const Mix& m, float top) {
    if (!m.ice) return;
    ImDrawList* d = ImGui::GetWindowDrawList();
    const GlassInfo& g = glassInfo[m.glass];
    float room = radiusAt(g, top) - 0.014f, size = 11.5f * glassScale / 1000 * G;
    int count = m.glass == Shot ? 1 : room > 0.02f ? 5 : 4;
    for (int i = 0; i < count; i++) {
        float side = count > 1 ? (i % 2 ? 1 : -1) * (0.35f + 0.55f * (i / 2 % 2)) : 0, y = std::max(top - 0.004f - 0.019f * (i / 2), g.low + 0.012f), a = i * 1.1f + std::sin(now.clock * 1.3f + i) * 0.05f + now.angle * 0.1f;
        ImVec2 c = glassPoint(side * std::max(room, 0.f), y + std::sin(now.clock * 1.7f + i * 2) * 0.0008f), q[4];
        for (int k = 0; k < 4; k++) q[k] = {c.x + std::cos(a + k * 1.5708f + 0.785f) * size * 1.3f, c.y + std::sin(a + k * 1.5708f + 0.785f) * size * 1.3f};
        d->PathClear();
        for (int k = 0; k < 4; k++) {
            ImVec2 p = q[k], n = q[(k + 1) % 4], b = q[(k + 3) % 4];
            ImVec2 from{p.x + (b.x - p.x) * 0.22f, p.y + (b.y - p.y) * 0.22f}, to{p.x + (n.x - p.x) * 0.22f, p.y + (n.y - p.y) * 0.22f};
            d->PathLineTo(from);
            d->PathBezierQuadraticCurveTo(p, to, 5);
        }
        d->PathFillConvex(tone(0xE6F2F7, 0.34f));
        d->AddLine({q[0].x * 0.8f + q[1].x * 0.2f, q[0].y * 0.8f + q[1].y * 0.2f - 1}, {q[0].x * 0.2f + q[1].x * 0.8f, q[0].y * 0.2f + q[1].y * 0.8f - 1}, tone(0xFFFFFF, 0.55f), 1.6f * G);
        d->AddLine({q[1].x * 0.78f + q[2].x * 0.22f, q[1].y * 0.78f + q[2].y * 0.22f}, {q[1].x * 0.3f + q[2].x * 0.7f, q[1].y * 0.3f + q[2].y * 0.7f}, tone(0xFFFFFF, 0.25f), 1.2f * G);
    }
}

static void drawGlass(const Mix& m, int extra, float amount) {
    drawLiquid(m, extra, amount);
    drawIce(m, surfaceOf(m, amount));
    picture(std::string("art_glass_") + glassInfo[m.glass].key, glassPoint(-0.105f, 0.203f), glassPoint(0.105f, -0.007f));
}

static void counterTop() {
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImVec2 a = inside(sceneX, sceneY), b = inside(sceneX + sceneW, sceneY + sceneH), edge = inside(sceneX, topY - 34);
    d->AddRectFilled(a, b, tone(0xFFFFFF, 0.05f));
    d->AddRectFilled(edge, b, tone(0x2F2620));
    for (int i = 0; i < 9; i++) {
        float y = topY - 24 + i * 21 + (i * 7 % 5);
        if (y > sceneY + sceneH - 5) break;
        d->AddLine(inside(sceneX, y), inside(sceneX + sceneW, y + (i % 3 - 1) * 3), tone(0x201914, 0.55f), (1 + i % 2) * G);
    }
    d->AddLine(edge, inside(sceneX + sceneW, topY - 34), tone(0x6B5747), 1.5f * G);
    d->AddEllipseFilled(inside(centerX, topY + 1), {62 * G, 7 * G}, tone(0, 0.35f));
    if (now.spill > 0) d->AddEllipseFilled(inside(centerX + 74, topY + 16), {(14 + now.spill * 46) * G, (3 + now.spill * 8) * G}, tone(0xD9D2C4, 0.28f));
}

static void bottleAt(const Bottle& b, ImVec2 mouth, float turn) {
    ImTextureID t = art::find(std::string("art_") + b.model);
    if (!t) return;
    float z = bottleScale * G, s = std::sin(turn), c = std::cos(turn);
    float open = b.part == Syrup || std::string(b.model) == "beer_can" ? b.height : b.height - 0.012f;
    auto at = [&](float x, float y) {
        float along = (open - y) * z;
        return ImVec2{mouth.x + along * s + x * z * c, mouth.y + along * c - x * z * s};
    };
    ImGui::GetWindowDrawList()->AddImageQuad(t, at(-0.0775f, 0.305f), at(0.0775f, 0.305f), at(0.0775f, -0.005f), at(-0.0775f, -0.005f), {0, 1}, {1, 1}, {1, 0}, {0, 0}, tone(0xFFFFFF));
}

static void stream(ImVec2 mouth, float bottom, const Bottle& b, float flow, bool misses) {
    if (flow < 0.02f) return;
    ImDrawList* d = ImGui::GetWindowDrawList();
    float end = misses ? inside(0, topY + 10).y : bottom, thick = (b.part == Lime ? 2.2f : 5.5f) * G * std::min(1.f, flow / 0.6f);
    unsigned rgb = partInfo[b.part].color;
    float solid = partInfo[b.part].body < 0.1f ? 0.45f : 0.92f;
    ImVec2 last = mouth;
    for (int i = 1; i <= 14; i++) {
        float t = i / 14.f;
        ImVec2 p{mouth.x + std::sin(now.clock * 19 - t * 7) * 0.9f * G * t, mouth.y + (end - mouth.y) * t};
        if (b.part != Lime || (i + (int)(now.clock * 22)) % 3) d->AddLine(last, p, tone(rgb, solid), thick * (1.15f - 0.4f * t));
        last = p;
    }
    d->AddEllipseFilled({last.x, end}, {thick * 1.9f, thick * 0.55f}, tone(0xFFFFFF, 0.35f));
}

static void gauge(float level, unsigned rgb) {
    ImDrawList* d = ImGui::GetWindowDrawList();
    float x = sceneX + sceneW - 74, low = 470, unit = 105;
    d->AddRectFilled(inside(x, low - unit * 3), inside(x + 20, low), tone(0, 0.45f), 4 * G);
    for (int i = 1; i <= 6; i++) d->AddRectFilled(inside(x, low - unit * (i / 2.f + 0.045f)), inside(x + 20, low - unit * (i / 2.f - 0.045f)), tone(0x278218, 0.85f));
    if (level > 0) d->AddRectFilled(inside(x + 4, low - unit * std::min(level, 3.f)), inside(x + 16, low), tone(rgb, 0.95f), 2 * G);
    if (level > 0) d->AddLine(inside(x - 5, low - unit * std::min(level, 3.f)), inside(x + 25, low - unit * std::min(level, 3.f)), tone(0xFFFFFF), 2 * G);
    static const char* marks[] = {"1/2", "1", "1 1/2", "2", "2 1/2", "3"};
    for (int i = 0; i < 6; i++) write(inside(x + 30, low - unit * (i + 1) / 2.f), marks[i], 12, tone(i % 2 ? 0xFFFFFF : 0xBCBCBC));
    centered(x + 10, low + 16, "Measures", 11, tone(0xBCBCBC));
}

static bool owned(const View& v, int glass) { return v.glasses >> glass & 1; }
static bool untouched() { return now.mix.volume() <= 0 && !now.mix.ice && !now.pour.begun; }

static Hand handOf() {
    ImGuiIO& io = ImGui::GetIO();
    return {io.MousePos, io.MouseDelta, io.MouseDown[0] && ImGui::IsMouseHoveringRect(inside(sceneX, untouched() ? 232 : sceneY), inside(sceneX + sceneW, topY + 40))};
}

static void finishPour(const Bottle& b) {
    now.used.push_back({now.bottle, costOf(now.pour)});
    now.mix.amount[b.part] += settled(now.pour);
    now.mix.hands += steadiness(now.pour), now.mix.pours++;
    now.spill = std::min(1.f, now.spill + now.pour.lost * 0.6f);
    now.pour = {}, now.seed += 13;
}

static void pourScene(const View& v, const Hand& hand, float dt) {
    static bool armed;
    if (!hand.down) armed = true;
    const Bottle* b = now.bottle >= 0 ? &bottles()[now.bottle] : nullptr;
    const GlassInfo& g = glassInfo[now.mix.glass];
    if (untouched() && !owned(v, now.mix.glass))
        for (int i = GlassCount - 1; i >= 0; i--)
            if (owned(v, i)) now.mix.glass = (Glass)i;
    bool ready = b && owned(v, now.mix.glass) && (leftOf(v, now.bottle) > (int)now.pour.level || now.pour.begun);
    drawGlass(now.mix, b ? b->part : -1, now.pour.level);
    if (!ready) return armed = false, void();
    float rim = g.radius[11] * glassScale * G, shake = now.pour.begun ? tremor(now.pour.time, now.seed) : 0;
    ImVec2 middle = glassPoint(0, g.top);
    float x = std::clamp(hand.at.x + shake * rim, inside(sceneX + 40, 0).x, inside(sceneX + sceneW - 90, 0).x), offset = (x - middle.x) / rim;
    bool held = hand.down && armed && leftOf(v, now.bottle) >= costOf(now.pour);
    stepPour(now.pour, dt, held, offset, now.mix.room());
    now.tilt += ((now.pour.speed > 0.02f || held ? 1.f : 0.f) - now.tilt) * std::min(1.f, dt * 9);
    ImVec2 mouth{x, middle.y - 46 * G};
    if (now.tilt > 0.6f) stream(mouth, glassPoint(0, surfaceOf(now.mix, now.pour.level)).y, *b, now.pour.speed, std::fabs(offset) >= 1);
    if (b->part == Lime) icon("lime", {mouth.x - 34 * G, mouth.y - 62 * G}, 68 * G);
    else bottleAt(*b, mouth, (72 + 40 * now.tilt) * 0.01745f);
    if (!untouched()) gauge(now.pour.level, partInfo[b->part].color);
    if (now.pour.finished) finishPour(*b), armed = false;
}

static void paceMeter(Method m) {
    ImDrawList* d = ImGui::GetWindowDrawList();
    float low, high, x = sceneX + 130, w = 320, y = 610;
    paceBand(m, low, high);
    float full = high * 1.6f;
    d->AddRectFilled(inside(x, y), inside(x + w, y + 14), tone(0, 0.5f), 4 * G);
    d->AddRectFilled(inside(x + w * low / full, y), inside(x + w * high / full, y + 14), tone(0x278218, 0.9f));
    float at = x + w * std::clamp(now.pace / full, 0.f, 1.f);
    d->AddRectFilled(inside(at - 2, y - 5), inside(at + 2, y + 19), tone(0xFFFFFF), 2 * G);
    d->AddRectFilled(inside(x, y + 24), inside(x + w * now.blend.progress, y + 28), tone(0xFFFFFF, 0.75f), 2 * G);
    centered(x + w / 2, y - 18, m == Shake ? "Shake up and down, keep the pace in the green" : "Stir in circles, keep the pace in the green", 13, tone(0xFFFFFF));
}

static void spoon() {
    const GlassInfo& g = glassInfo[now.mix.glass];
    float r = (radiusAt(g, g.top) - 0.008f) * 0.8f;
    ImVec2 tip = glassPoint(std::cos(now.angle) * r * 0.7f, g.low + 0.012f), end = glassPoint(std::cos(now.angle) * r * 1.1f + 0.018f, g.top + 0.075f);
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddLine(tip, end, tone(0x8E9196), 4 * G);
    d->AddLine({tip.x - G, tip.y}, {end.x - G, end.y}, tone(0xD8DBDF), 1.5f * G);
    d->AddCircleFilled(end, 5 * G, tone(0xB9BCC0));
    d->AddEllipseFilled(tip, {7 * G, 4 * G}, tone(0xA9ACB1));
}

static void blendScene(const Hand& hand, float dt) {
    static float before;
    float raw = 0;
    if (now.mix.method == Shake) {
        raw = std::fabs(hand.move.y) / (300 * G) / std::max(dt, 0.001f);
        now.shake = std::clamp((hand.at.y - inside(0, 330).y) / G, -120.f, 120.f);
    } else {
        ImVec2 c = glassPoint(0, 0.09f);
        float a = std::atan2(hand.at.y - c.y, hand.at.x - c.x), turn = std::remainder(a - before, 6.28318f);
        before = a;
        raw = std::fabs(turn) / 6.28318f / std::max(dt, 0.001f);
        now.angle += turn;
    }
    now.pace += (std::min(raw, 20.f) - now.pace) * std::min(1.f, dt * 6);
    stepBlend(now.blend, now.mix.method, now.pace, dt);
    if (now.mix.method == Shake) picture("art_shaker", inside(centerX - 116, 40 + now.shake * 0.5f), inside(centerX + 116, 504 + now.shake * 0.5f));
    else {
        drawLiquid(now.mix, -1, 0);
        spoon();
        drawIce(now.mix, surfaceOf(now.mix, 0));
        picture(std::string("art_glass_") + glassInfo[now.mix.glass].key, glassPoint(-0.105f, 0.203f), glassPoint(0.105f, -0.007f));
    }
    paceMeter(now.mix.method);
    if (now.blend.progress >= 0.999f) now.mix.blend = evenness(now.blend), now.phase = Pouring, now.pace = 0;
}

static void glassRow(const View& v) {
    if (!untouched()) return;
    centered(textX, 112, v.glasses ? "Choose a glass" : "You have no glass. Gas stations and the boutique sell them.", 13, tone(0xFFFFFF));
    ImDrawList* d = ImGui::GetWindowDrawList();
    for (int i = 0; i < GlassCount; i++) {
        float x = sceneX + 20 + i * 91.f;
        ImGui::SetCursorScreenPos(inside(x, 128));
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##glass", {85 * G, 96 * G}) && owned(v, i)) now.mix.glass = (Glass)i;
        ImGui::PopID();
        bool lit = now.mix.glass == i && owned(v, i);
        float strong = owned(v, i) ? 1.f : 0.28f;
        d->AddRectFilled(inside(x, 128), inside(x + 85, 224), lit ? tone(0x278218, 0.75f) : tone(0x000000, ImGui::IsItemHovered() && owned(v, i) ? 0.5f : 0.3f), 4 * G);
        picture(std::string("art_glass_") + glassInfo[i].key, inside(x + 6, 129), inside(x + 79, 202), strong);
        centered(x + 42.5f, 212, glassInfo[i].name, 11, tone(owned(v, i) ? 0xFFFFFF : 0x808080));
    }
}

static void hint(const View& v) {
    const char* text = "Pick a bottle on the left";
    if (now.bottle >= 0) text = bottles()[now.bottle].part == Lime ? "Hold the mouse to squeeze, let go on a green line" : "Hold the mouse to pour, let go on a green line";
    if (now.mix.room() < 0.25f) text = "The glass is full";
    if (now.pour.begun) text = now.pour.away >= 1 ? "You are missing the glass" : "Keep it over the glass";
    if (!owned(v, now.mix.glass)) text = "You need a glass to pour into";
    if (!v.matched) text = "Custom items are off right now, see the mod settings";
    centered(textX, 625, text, 13, tone(now.pour.begun && now.pour.away >= 1 ? 0xE05A4A : 0xFFFFFF));
}

static std::string amountText(float a) {
    char t[16];
    snprintf(t, sizeof t, "%.1f", a);
    std::string s = t;
    return s.size() > 2 && s.back() == '0' ? s.substr(0, s.size() - 2) : s;
}

static void serveNow(const View& v) {
    now.result = judge(now.mix);
    now.first = now.result.known && std::find(v.known.begin(), v.known.end(), now.result.recipe->id) == v.known.end();
    now.phase = Shown;
    order({now.mix, std::exchange(now.used, {})});
}

static void contents(const View& v) {
    write(inside(885, 102), "In the glass", 14, tone(0xFFFFFF));
    ImDrawList* d = ImGui::GetWindowDrawList();
    float y = 120;
    for (int i = 0; i < PartCount; i++) {
        bool ice = i == Ice && now.mix.ice;
        if (now.mix.amount[i] <= 0.05f && !ice) continue;
        d->AddRectFilled(inside(885, y), inside(1160, y + 28), tone(0xFFFFFF, 0.04f), 3 * G);
        d->AddCircleFilled(inside(901, y + 14), 5 * G, tone(partInfo[i].color));
        d->AddCircle(inside(901, y + 14), 5 * G, tone(0xFFFFFF, 0.45f), 0, G);
        write(inside(915, y + 14), partInfo[i].name, 13, tone(0xFFFFFF));
        std::string amount = ice ? "some" : amountText(now.mix.amount[i]);
        ImVec2 p = inside(1150, y + 14);
        write({p.x - ui::measure(amount.c_str(), 13).x, p.y}, amount.c_str(), 13, tone(0xBCBCBC));
        y += 31;
    }
    if (y == 120) write(inside(885, 134), "Empty", 13, tone(0xBCBCBC));
    if (now.mix.method != None && now.phase == Pouring) {
        std::string done = now.mix.method == Shake ? "Shaken, " : "Stirred, ";
        done += now.mix.blend > 0.8f ? "nicely" : now.mix.blend > 0.45f ? "well enough" : "badly";
        write(inside(885, y + 14), done.c_str(), 13, tone(0xBCBCBC));
    }
    bool some = now.mix.volume() > 0.4f && !now.pour.begun && now.phase == Pouring, blended = now.mix.method != None;
    auto button = [&](const char* label, float x, float by, float w, bool usable, bool main) {
        ImGui::SetCursorScreenPos(inside(x, by));
        bool hit = ui::gameButton(label, {w * G, 36 * G}, main && usable ? 0x278218 : usable ? 0x707070 : 0x3A3A3A, main && usable ? 0x3BB727 : usable ? 0x4D4D4D : 0x3A3A3A, 15);
        return hit && usable;
    };
    for (Method m : {Stir, Shake})
        if (button(m == Stir ? "Stir" : "Shake", m == Stir ? 885 : 1026, 548, 134, some && !blended, false)) now.mix.method = m, now.blend = {}, now.phase = Blending;
    if (button("Start over", 885, 592, 275, now.phase == Pouring && !now.pour.begun && (now.mix.volume() > 0 || now.mix.ice), false)) reset(now.bottle);
    if (button("Serve", 885, 640, 275, some && v.room && v.matched, true)) serveNow(v);
    if (some && !v.room) write(inside(885, 532), "Your hotbar is full", 12, tone(0xE0A13A));
}

static void resultScene() {
    const Result& r = now.result;
    icon(r.recipe->model, inside(textX - 125, 118), 250 * G);
    centered(textX, 398, r.recipe->name, 26, tone(0xFFFFFF));
    static const unsigned colors[] = {0x7D5B4A, 0x8FA35A, 0x6FB6E8, 0xB57BE8, 0xF2C94C};
    int grade = r.quality < 20 ? 0 : r.quality < 42 ? 1 : r.quality < 66 ? 2 : r.quality < 87 ? 3 : 4;
    centered(textX, 430, qualityName(r.quality), 17, tone(colors[grade]));
    char line[96];
    snprintf(line, sizeof line, "%s, %d%% alcohol", proofName(r.proof), r.proof);
    centered(textX, 458, line, 14, tone(0xD0D0D0));
    centered(textX, 484, now.first ? "New recipe card!" : r.note.c_str(), 14, tone(now.first ? 0x3BB727 : 0xBCBCBC));
    ImGui::SetCursorScreenPos(inside(textX - 140, 610));
    if (ui::gameButton("Make another", {134 * G, 36 * G}, 0x278218, 0x3BB727, 15)) return reset(-1);
    ImGui::SetCursorScreenPos(inside(textX + 6, 610));
    if (ui::gameButton("Done", {134 * G, 36 * G}, 0x707070, 0x4D4D4D, 15)) reset(-1), closeBar();
}

static void card(const Recipe& r, bool known, float x, float y, float w, float h) {
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(inside(x, y), inside(x + w, y + h), tone(0xFFFFFF, known ? 0.06f : 0.03f), 4 * G);
    icon(r.model, inside(x + 6, y + 8), 78 * G, known ? 1 : 0.55f, known ? 0xFFFFFF : 0x000000);
    write(inside(x + 90, y + 18), known ? r.name : "Not found yet", 14, tone(known ? 0xFFFFFF : 0x909090));
    if (!known) {
        std::string clue = std::string("Has ") + partInfo[r.parts[0].first].name + " in it", in = std::string("Served in a ") + glassInfo[r.glass].name;
        std::transform(clue.begin() + 4, clue.end(), clue.begin() + 4, [](char c) { return (char)tolower(c); });
        std::transform(in.begin() + 1, in.end(), in.begin() + 1, [](char c) { return (char)tolower(c); });
        write(inside(x + 90, y + 40), clue.c_str(), 12, tone(0x808080));
        write(inside(x + 90, y + 57), in.c_str(), 12, tone(0x808080));
        return;
    }
    std::string lines[4];
    for (size_t i = 0; i < r.parts.size(); i++) {
        auto [part, amount] = r.parts[i];
        std::string& l = lines[r.parts.size() > 4 ? i / 2 : i];
        l += (l.empty() ? "" : ", ") + amountText(amount) + " " + partInfo[part].name;
    }
    for (int i = 0; i < 4; i++) write(inside(x + 90, y + 35 + i * 14.5f), lines[i].c_str(), 11, tone(0xC0C0C0));
    std::string how = std::string(r.method == Shake ? "Shake" : r.method == Stir ? "Stir" : "Just pour") + (r.ice ? ", ice" : "");
    ImVec2 p = inside(x + w - 8, y + 18);
    write({p.x - ui::measure(how.c_str(), 11).x, p.y}, how.c_str(), 11, tone(0x909090));
}

static void cards(const View& v) {
    float w = 281, h = 98;
    for (int i = 0; i < (int)recipes().size(); i++) {
        auto& r = recipes()[i];
        bool known = std::find(v.known.begin(), v.known.end(), r.id) != v.known.end();
        card(r, known, 20 + i % 4 * (w + 5.3f), 92 + i / 4 * (h + 6), w, h);
    }
    char text[96];
    snprintf(text, sizeof text, "%d of %d found. Mix something close to a card and it turns up here.", (int)v.known.size(), (int)recipes().size());
    write(inside(24, 640), text, 13, tone(0xBCBCBC));
}

struct Step { int bottle; float amount; };
static bool botDrives(Hand& hand, float dt) {
    static size_t at;
    static float rest = 1.2f, spin;
    static const std::vector<Step> plan = {{17, 1}, {5, 1}, {10, 2}, {16, 0.5f}};
    if (bot != 1) return false;
    const GlassInfo& g = glassInfo[now.mix.glass];
    ImVec2 middle = glassPoint(0, g.top);
    hand = {{middle.x, middle.y}, {0, 0}, false};
    if (now.phase == Blending) {
        spin += dt * 1.3f * 6.28318f;
        ImVec2 c = glassPoint(0, 0.09f);
        hand.at = {c.x + std::cos(spin) * 90 * G, c.y + std::sin(spin) * 90 * G};
        return true;
    }
    if ((rest -= dt) > 0 || now.phase != Pouring) return true;
    auto v = view();
    if (at < plan.size()) {
        Step s = plan[at];
        if (bottles()[s.bottle].part == Ice) return choose(s.bottle, 1), at++, rest = 0.5f, true;
        if (now.bottle != s.bottle) return choose(s.bottle, 1), rest = 0.4f, true;
        hand.at.x -= (now.pour.begun ? tremor(now.pour.time, now.seed) * 0.8f : 0) * g.radius[11] * glassScale * G;
        hand.down = now.pour.level < s.amount - 0.07f;
        if (!hand.down) at++, rest = 0.7f;
        return true;
    }
    if (now.mix.method == None) now.mix.method = Stir, now.blend = {}, now.phase = Blending, rest = 0.6f;
    else serveNow(*v);
    return true;
}

static void scene(const View& v, bool live) {
    float dt = std::min(ImGui::GetIO().DeltaTime, 0.05f);
    now.clock += dt;
    counterTop();
    ImGui::PushClipRect(inside(sceneX, sceneY), inside(sceneX + sceneW, sceneY + sceneH), true);
    if (now.phase == Shown) resultScene();
    else {
        Hand hand = handOf();
        if (!botDrives(hand, dt) && !live) hand.down = false;
        if (now.phase == Blending) blendScene(hand, dt);
        else pourScene(v, hand, dt), glassRow(v), hint(v);
    }
    ImGui::PopClipRect();
}

static void hotkeys() {
    static bool armed;
    static int last;
    if (ImGui::GetFrameCount() - last > 2) armed = false;
    last = ImGui::GetFrameCount();
    if (!ImGui::IsKeyDown(ImGuiKey_Tab)) armed = true;
    else if (armed) closeBar();
}

void drawBar() {
    static float shown;
    shown += ((open ? 1.f : 0.f) - shown) * std::min(1.f, ImGui::GetIO().DeltaTime * 13);
    if (!open && shown < 0.02f) shown = 0;
    if (fresh.exchange(false)) {
        reset(-1);
        int b = wanted;
        if (b >= 0 && bottles()[b].part != Ice) now.bottle = b;
        tab = 0;
    }
    if (shown <= 0) return;
    auto v = view();
    G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    if (ui::gamePanel("drinks", "Drinks", width, height, shown, ui::Look::Red)) {
        ImGui::SetCursorScreenPos(inside(width - 120, 5));
        if (ui::gameButton("Close", {100 * G, 26 * G}, 0x707070, 0x4D4D4D, 14)) closeBar();
        static const char* names[] = {"Mix", "Cards"};
        ui::gameTabs(names, 2, tab);
        if (tab == 0) shelf(*v), scene(*v, open), contents(*v);
        else cards(*v);
        if (open) hotkeys();
    }
    ui::endGamePanel();
}
}
