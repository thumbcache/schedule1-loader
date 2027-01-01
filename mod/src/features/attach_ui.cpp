#include "attach_bench.hpp"
#include "inventory.hpp"
#include "servers.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>

namespace attach::bench {
using ui::G;
using ui::inside;
using ui::tone;
using ui::write;

static constexpr float width = 1180, height = 724, edge = 30, midX = 278, midW = 594, sideX = 885, sideW = 265, top = 86, sceneH = 406;
struct Draft {
    int slot = -1, revision = -1;
    std::string from;
    Build now;
    stage::Pose pose;
    float idle = 9;
};
static Draft draft;

static const Gun* chosen(const View& v) {
    for (auto& g : v.guns)
        if (g.slot == draft.slot && gunOf(g.id) == draft.now.gun) return &g;
    return nullptr;
}

static void choose(const Gun& g) {
    bool other = draft.now.gun != gunOf(g.id) || draft.slot != g.slot;
    draft.slot = g.slot, draft.from = g.id, draft.now = read(g.id);
    if (other) draft.pose = {}, draft.idle = 9;
}

static void follow(const View& v) {
    const Gun* g = chosen(v);
    if (!g && !v.guns.empty()) choose(v.guns[0]);
    else if (g && (g->id != draft.from || draft.revision != v.revision)) choose(*g);
    draft.revision = v.revision;
}

static void box(float x, float y, float w, float h, float light) { ImGui::GetWindowDrawList()->AddRectFilled(inside(x, y), inside(x + w, y + h), tone(0xFFFFFF, light)); }

static void right(ImVec2 at, const std::string& text, float px, unsigned rgb) { write({at.x - ui::measure(text.c_str(), px).x, at.y}, text.c_str(), px, tone(rgb)); }

static void gunList(const View& v) {
    write(inside(edge, top - 14), "Your guns", 14, tone(0xBCBCBC));
    ImGui::SetCursorScreenPos(inside(edge, top));
    ImGui::BeginChild("guns", {235 * G, 560 * G});
    ImDrawList* d = ImGui::GetWindowDrawList();
    for (auto& g : v.guns) {
        ImGui::PushID(g.slot);
        ImVec2 p = ImGui::GetCursorScreenPos();
        bool hit = ImGui::InvisibleButton("##gun", {235 * G, 62 * G}), on = g.slot == draft.slot;
        d->AddRectFilled(p, {p.x + 235 * G, p.y + 62 * G}, tone(0xFFFFFF, on ? 0.14f : ImGui::IsItemHovered() ? 0.09f : 0.05f));
        if (ImTextureID t = inv::icons::find(g.icon)) d->AddImage(t, {p.x + 6 * G, p.y + 7 * G}, {p.x + 54 * G, p.y + 55 * G});
        int count = 0;
        for (const Part* part : partsIn(read(g.id))) count += part->slot != Finish;
        write({p.x + 62 * G, p.y + 22 * G}, g.name.c_str(), 14, tone(0xFFFFFF));
        std::string line = std::to_string(g.rounds) + " rounds" + (count ? ", " + std::to_string(count) + (count == 1 ? " part" : " parts") : "");
        write({p.x + 62 * G, p.y + 42 * G}, line.c_str(), 12, tone(0xBCBCBC));
        if (hit) choose(g);
        ImGui::PopID();
    }
    ImGui::EndChild();
    if (v.guns.empty()) write(inside(edge, top + 14), "Carry a gun to work on it", 13, tone(0xFFFFFF));
}

static void scene(const Gun* g) {
    box(midX, top, midW, sceneH, 0.05f);
    if (!g) return;
    ImGui::SetCursorScreenPos(inside(midX, top));
    ImGui::InvisibleButton("##scene", {midW * G, sceneH * G});
    ImGuiIO& io = ImGui::GetIO();
    draft.idle += io.DeltaTime;
    if (ImGui::IsItemActive()) {
        draft.pose.turn -= io.MouseDelta.x / G * 0.45f;
        draft.pose.tilt = std::clamp(draft.pose.tilt - io.MouseDelta.y / G * 0.3f, -60.f, 60.f);
        draft.idle = 0;
    }
    if (ImGui::IsItemHovered() && io.MouseWheel) draft.pose.zoom = std::clamp(draft.pose.zoom * (1 + io.MouseWheel * 0.12f), 0.7f, 3.f);
    if (draft.idle > 2.5f) draft.pose.turn += io.DeltaTime * 14, draft.pose.tilt *= std::exp(-io.DeltaTime * 2);
    look(write(draft.now), draft.pose);
    ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImTextureID t = stage::picture()) d->AddImage(t, inside(midX, top), inside(midX + midW, top + sceneH), {0, 1}, {1, 0});
    else if (ImTextureID still = inv::icons::find(g->icon)) d->AddImage(still, inside(midX + midW / 2 - 170, top + 33), inside(midX + midW / 2 + 170, top + 373));
    write(inside(midX + 14, top + 18), g->name.c_str(), 16, tone(0xFFFFFF));
    write(inside(midX + 14, top + sceneH - 16), "Drag to turn, scroll to zoom", 12, tone(0xBCBCBC));
}

struct Row { const char* name; float before, after, full; const char* format; bool less; };

static void row(const Row& r, float x, float y) {
    ImDrawList* d = ImGui::GetWindowDrawList();
    float w = 280, bar = 100, at = x + 108;
    auto share = [&](float v) { return std::clamp(v / std::max(r.full, 0.001f), 0.f, 1.f) * bar; };
    write(inside(x, y), r.name, 13, tone(0xFFFFFF));
    d->AddRectFilled(inside(at, y - 4), inside(at + bar, y + 4), tone(0, 0.43f));
    float low = std::min(share(r.before), share(r.after)), high = std::max(share(r.before), share(r.after));
    bool changed = std::fabs(r.after - r.before) > std::max(0.001f, std::fabs(r.before) * 0.004f), better = (r.after < r.before) == r.less;
    d->AddRectFilled(inside(at, y - 4), inside(at + low, y + 4), tone(0xC8C8C8));
    unsigned mark = !changed ? 0xFFFFFF : better ? 0x54E717 : 0xFF6161;
    if (changed) d->AddRectFilled(inside(at + low, y - 4), inside(at + high, y + 4), tone(mark));
    char text[32];
    snprintf(text, sizeof text, r.format, r.after);
    right(inside(x + w - 4, y), text, 13, mark);
}

static void stats(const Gun& g) {
    Effect was = sum(read(draft.from)), will = sum(draft.now);
    Numbers a = with(g.bare, was), b = with(g.bare, will);
    auto kick = [](const Effect& e) { return 100 * (e.climb + e.kick) / 2; };
    const Row rows[] = {
        {"Damage", a.damage, b.damage, 150, "%.0f", false},
        {"Range", a.range, b.range, 150, "%.0f m", false},
        {"Magazine", (float)a.magazine, (float)b.magazine, 60, "%.0f", false},
        {"Zoom", was.zoom, will.zoom, 4, "%.0fx", false},
        {"Spread, aimed", a.minSpread, b.minSpread, 8, "%.1f", true},
        {"Spread, hip", a.maxSpread, b.maxSpread, 16, "%.1f", true},
        {"Recoil", kick(was), kick(will), 125, "%.0f%%", true},
        {"Weight", 100 * was.sway, 100 * will.sway, 160, "%.0f%%", true},
        {"Time to aim", 1000 * a.aimTime, 1000 * b.aimTime, 600, "%.0f ms", true},
        {"Reload", 100 * was.reload, 100 * will.reload, 140, "%.0f%%", true},
        {"Noise", 100 * was.noise, 100 * will.noise, 140, "%.0f%%", true},
    };
    box(midX, top + sceneH + 8, midW, 158, 0.05f);
    int i = 0;
    for (auto& r : rows) row(r, midX + 12 + (i / 6) * 295, top + sceneH + 24 + (i % 6) * 25), i++;
}

static std::string hovered;

static bool option(const char* id, const std::string& name, const std::string& side, bool on, bool usable, unsigned swatch = 0) {
    ImGui::PushID(id);
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x - 4 * G, h = 28 * G;
    bool hit = ImGui::InvisibleButton("##o", {w, h});
    ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImGui::IsItemHovered()) hovered = id;
    d->AddRectFilled(p, {p.x + w, p.y + h}, on ? tone(0x2DA23A) : tone(0xFFFFFF, ImGui::IsItemHovered() && usable ? 0.12f : 0.05f), 4 * G);
    float x = p.x + 9 * G;
    if (swatch) {
        d->AddRectFilled({x, p.y + 8 * G}, {x + 12 * G, p.y + 20 * G}, tone(swatch), 2 * G);
        d->AddRect({x, p.y + 8 * G}, {x + 12 * G, p.y + 20 * G}, tone(0xFFFFFF, 0.25f), 2 * G);
        x += 19 * G;
    }
    write({x, p.y + h / 2}, name.c_str(), 13, tone(0xFFFFFF, usable || on ? 1 : 0.4f));
    right({p.x + w - 8 * G, p.y + h / 2}, side, 12, on ? 0xFFFFFF : 0xBCBCBC);
    ImGui::PopID();
    return hit && usable;
}

static unsigned swatchOf(char letter) {
    const Coat* c = coatOf(letter);
    const Layer& l = c->metal.on ? c->metal : c->furniture;
    auto part = [](float v) { return (unsigned)(255 * std::pow(std::clamp(v, 0.f, 1.f), 1 / 1.6f)); };
    return part(l.r) << 16 | part(l.g) << 8 | part(l.b);
}

static void slotRows(const View& v, Slot slot) {
    Build old = read(draft.from);
    char& has = draft.now.has[slot];
    bool any = false;
    for (auto& p : parts()) {
        if (p.slot != slot || !fits(draft.now.gun, p)) continue;
        if (!any) {
            ImVec2 at = ImGui::GetCursorScreenPos();
            write({at.x + 2 * G, at.y + 11 * G}, slotNames[slot], 13, tone(0xBCBCBC));
            ImGui::Dummy({1, 20 * G});
            if (option(slotNames[slot], slot == Finish ? "As made" : "Nothing", "", has == '0', true)) has = '0';
            any = true;
        }
        auto it = v.owned.find(p.id);
        int count = it == v.owned.end() ? 0 : it->second;
        bool mine = old.has[slot] == p.letter, usable = slot == Finish ? mine || v.cash >= p.price : mine || count > 0;
        std::string side = mine ? "On the gun" : slot == Finish ? ui::money(p.price) : count ? std::to_string(count) : "None";
        if (option(p.id, p.name, side, has == p.letter, usable, slot == Finish ? swatchOf(p.letter) : 0)) has = p.letter;
    }
    if (any) ImGui::Dummy({1, 5 * G});
}

static void choices(const View& v) {
    write(inside(sideX, top - 14), "Parts and finish", 14, tone(0xBCBCBC));
    ImGui::SetCursorScreenPos(inside(sideX, top));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {4 * G, 4 * G});
    ImGui::BeginChild("parts", {sideW * G, 572 * G});
    for (int s = 0; s < SlotCount; s++) slotRows(v, (Slot)s);
    ImGui::EndChild();
    ImGui::PopStyleVar();
}

static float priceNow() {
    const Part* p = draft.now.has[Finish] != read(draft.from).has[Finish] ? partOf(Finish, draft.now.has[Finish]) : nullptr;
    return p ? p->price : 0;
}

static void foot(const View& v) {
    bool changed = write(draft.now) != draft.from && !v.guns.empty();
    const Part* p = partOf(hovered);
    std::string text = p ? p->about : changed ? "Nothing changes until you press Fit." : v.note;
    write(inside(midX, height - 34), text.c_str(), 13, tone(p || changed || v.good ? 0xDDDDDD : 0xFF6161));
    auto button = [&](const char* label, float x, float w, bool main, bool usable) {
        ImGui::SetCursorScreenPos(inside(x, height - 52));
        return ui::gameButton(label, {w * G, 36 * G}, !usable ? 0x3A3A3A : main ? 0x278218 : 0x707070, !usable ? 0x3A3A3A : main ? 0x3BB727 : 0x4D4D4D, 15) && usable;
    };
    std::string fit = priceNow() > 0 ? "Fit for " + ui::money(priceNow()) : "Fit";
    if (button(fit.c_str(), sideX, 125, true, changed)) order({draft.slot, draft.from, write(draft.now)});
    if (button("Undo", sideX + 130, 65, false, changed)) draft.now = read(draft.from);
    if (button("Close", sideX + 200, 65, false, true)) close();
}

void screen(const View& v) {
    G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    follow(v);
    const Gun* g = chosen(v);
    if (ui::gamePanel("gun workbench", "Gun workbench", width, height, 1, ui::Look::Red)) {
        hovered.clear();
        right(inside(width - edge, 18), "Cash " + ui::money(v.cash), 15, 0xFFFFFF);
        gunList(v);
        scene(g);
        if (g) stats(*g), choices(v);
        foot(v);
    }
    ui::endGamePanel();
}
}
