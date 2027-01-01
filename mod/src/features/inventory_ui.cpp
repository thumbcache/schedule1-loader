#include "game.hpp"
#include "hook.hpp"
#include "imgui_internal.h"
#include "inventory.hpp"
#include "servers.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>

namespace inv {
using namespace ui;
static constexpr float width = 1030, height = 450, cell = 54, gap = 4, top = 55, bottom = 412;
static const unsigned grades[] = {0x7D3232, 0x509132, 0x64BEFF, 0xE14BFF, 0xFFC832};
static const char* gradeNames[] = {"Trash", "Poor", "Standard", "Premium", "Heavenly"};
static const char* clothes[] = {"Feet", "Legs", "Waist", "Top", "Jacket", "Hands", "Neck", "Eyes", "Head", "Wrist"};
static const int clothOrder[] = {8, 7, 6, 4, 3, 5, 1, 9, 0, 2};

struct Drag { Ref from; std::string key; int amount = 0, button = 0; };
static Drag drag;
static bool outside;
static Ref over;
static char search[48];

static std::string shortNumber(float v) {
    char text[32];
    snprintf(text, sizeof text, v == std::floor(v) ? "%.0f" : "%.2f", v);
    return std::string("$") + text;
}

static std::string keyName(int vk) {
    char text[32] = {};
    UINT scan = MapVirtualKeyA(vk, MAPVK_VK_TO_VSC);
    if (vk >= 'A' && vk <= 'Z') return std::string(1, (char)vk);
    return GetKeyNameTextA((LONG)(scan << 16), text, sizeof text) > 0 ? text : "Key " + std::to_string(vk);
}

static void fit(ImVec2 at, const std::string& text, float px, float wide, ImU32 color) {
    std::string s = text;
    while (s.size() > 3 && measure(s.c_str(), px).x > wide * G) {
        size_t cut = s.size() - (s.ends_with("...") ? 4 : 1);
        while (cut > 0 && ((unsigned char)s[cut] & 0xC0) == 0x80) cut--;
        s = s.substr(0, cut) + "...";
    }
    write(at, s.c_str(), px, color);
}

static void star(ImVec2 c, float r, ImU32 color) {
    ImDrawList* d = ImGui::GetWindowDrawList();
    for (int i = 0; i < 10; i++) {
        float a = -1.5708f + i * 0.62832f, b = a + 0.62832f, p = i % 2 ? r * 0.45f : r, q = i % 2 ? r : r * 0.45f;
        d->AddTriangleFilled(c, {c.x + std::cos(a) * p, c.y + std::sin(a) * p}, {c.x + std::cos(b) * q, c.y + std::sin(b) * q}, color);
    }
}

static void picture(ImVec2 p, float side, const std::string& icon, const std::string& name, float alpha) {
    ImDrawList* d = ImGui::GetWindowDrawList();
    if (ImTextureID image = icons::find(icon)) {
        d->AddImage(image, p, {p.x + side, p.y + side}, {0, 0}, {1, 1}, tone(0xFFFFFF, alpha));
        return;
    }
    d->PushClipRect(p, {p.x + side, p.y + side}, true);
    d->AddText(semi, em(9), p, tone(0xFFFFFF, alpha), name.c_str(), nullptr, side);
    d->PopClipRect();
}

static bool dim(const Cell& c) { return *search && !contains(c.name, search) && !contains(c.category, search); }

static void content(ImVec2 p, const Cell& c, float side, int count, float alpha) {
    float pad = 6 * G, s = side - pad * 2;
    if (c.lost) fit({p.x + 4 * G, p.y + side / 2}, c.name, 9, 46, tone(0xBCBCBC, alpha));
    else picture({p.x + pad, p.y + pad}, s, c.icon, c.name, alpha);
    std::string n = c.cash > 0 ? money(c.cash) : count > 1 ? std::to_string(count) : "";
    if (!n.empty()) {
        ImVec2 m = measure(n.c_str(), 12), a{p.x + side - m.x - 4 * G, p.y + side - 9 * G};
        write({a.x + G, a.y + G}, n.c_str(), 12, tone(0, 0.8f * alpha));
        write(a, n.c_str(), 12, tone(0xFFFFFF, alpha));
    }
    if (c.grade >= 0) star({p.x + 9 * G, p.y + side - 9 * G}, 5.5f * G, tone(grades[c.grade], alpha));
}

static void begin(const Ref& ref, const Cell& c, int button) {
    ImGuiIO& io = ImGui::GetIO();
    int amount = io.KeyCtrl ? 1 : button == 1 ? (c.count + 1) / 2 : c.count;
    if (io.KeyShift) act({Verb::Quick, ref, {}, amount, c.key});
    else drag = {ref, c.key, amount, button};
}

static void slot(ImVec2 p, const Ref& ref, const Cell& c, const char* hint, bool usable) {
    ImDrawList* d = ImGui::GetWindowDrawList();
    float side = cell * G;
    ImVec2 e{p.x + side, p.y + side};
    bool hovered = usable && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(p, e);
    bool source = drag.amount > 0 && drag.from == ref;
    d->AddRectFilled(p, e, tone(0xFFFFFF, 0.07f), 4 * G);
    if (hovered) d->AddRectFilled(p, e, tone(0xFFFFFF, drag.amount ? 0.18f : 0.09f), 4 * G), over = ref;
    if (hint && !c.has()) write({p.x + (side - measure(hint, 10).x) / 2, p.y + side / 2}, hint, 10, tone(0xFFFFFF, 0.3f));
    int left = source ? c.count - drag.amount : c.count;
    if (c.has()) content(p, c, side, std::max(left, 1), source && left <= 0 ? 0.25f : dim(c) ? 0.2f : c.frozen && !c.cash ? 0.6f : 1);
    if (hovered && c.cash > 0 && ref.area == Box && !drag.amount)
        for (int button : {0, 1})
            if (ImGui::IsMouseClicked(button)) return act({Verb::TakeCash, ref, {}, button, c.key});
    if (!hovered || !c.has() || c.frozen || drag.amount) return;
    for (int button : {0, 1})
        if (ImGui::IsMouseClicked(button)) return begin(ref, c, button);
}

static void grid(float x, float y, const View& v, int area, int columns) {
    auto& cells = v.area[area];
    for (int i = 0; i < (int)cells.size(); i++)
        slot(inside(x + (i % columns) * (cell + gap), y + (i / columns) * (cell + gap)), {area, i}, cells[i], nullptr, v.ready);
}

static void box(float x, float y, float w, float h) {
    ImVec2 a = inside(x, y);
    ImGui::GetWindowDrawList()->AddRectFilled(a, {a.x + w * G, a.y + h * G}, tone(0xFFFFFF, 0.05f));
}

static void character(const View& v) {
    Status s = game::status();
    box(20, top, 180, bottom - top);
    fit(inside(32, 70), v.player.empty() ? "You" : v.player, 14, 156, tone(0xFFFFFF));
    write(inside(32, 89), "Cash", 12, tone(0xBCBCBC));
    write(inside(80, 89), money(s.cash).c_str(), 12, tone(0x54E717));
    write(inside(32, 104), "Bank", 12, tone(0xBCBCBC));
    write(inside(80, 104), money(s.bank).c_str(), 12, tone(0x19BEF0));
    auto& worn = v.area[Wear];
    for (int i = 0; i < 10; i++) {
        int k = clothOrder[i];
        static const Cell none;
        slot(inside(53 + (i % 2) * (cell + gap), 118 + (i / 2) * (cell + gap)), {Wear, k}, k < (int)worn.size() ? worn[k] : none, clothes[k], k < (int)worn.size());
    }
}

static void backpack(const View& v) {
    int used = 0;
    for (auto& c : v.area[Back]) used += c.has();
    box(212, top, 480, bottom - top);
    std::string label = "Backpack   " + std::to_string(used) + "/" + std::to_string(v.area[Back].size());
    write(inside(222, 74), label.c_str(), 14, tone(0xFFFFFF));
    ImGui::SetCursorScreenPos(inside(446, 60));
    gameInput("##search", "Search...", search, sizeof search, 160);
    ImGui::SetCursorScreenPos(inside(612, 61));
    if (gameButton("Sort", {70 * G, 27 * G}, 0x707070, 0x4D4D4D, 14)) act({Verb::Sort, {Back, 0}, {}, 0, ""});
    grid(222, 98, v, Back, 8);
    write(inside(222, 286), "Hotbar", 14, tone(0xFFFFFF));
    grid(222, 300, v, Bar, 8);
    if (!v.ready) write(inside(222, 372), "The backpack is still loading.", 12, tone(0xBCBCBC));
    else if (!v.notice.empty()) fit(inside(222, 372), v.notice, 12, 460, tone(0xFFC832));
    write(inside(222, 396), "Right drag: half     Ctrl drag: one     Shift click: quick move     Drag out: drop", 12, tone(0xBCBCBC));
}

static void container(const View& v) {
    fit(inside(714, 98), v.boxTitle.empty() ? "Storage" : v.boxTitle, 14, 190, tone(0xFFFFFF));
    ImGui::SetCursorScreenPos(inside(910, 86));
    if (gameButton("Take All", {90 * G, 24 * G}, 0x278218, 0x3BB727, 12)) act({Verb::TakeAll, {}, {}, 0, ""});
    grid(714, 118, v, Box, 5);
    write(inside(714, 370), "Put in cash", 12, tone(0xFFFFFF));
    for (int i = 0; i < 4; i++) {
        static const int amounts[] = {10, 100, 500, 1000};
        ImGui::SetCursorScreenPos(inside(790 + i * 53.f, 359));
        if (gameButton(money((float)amounts[i]).c_str(), {49 * G, 22 * G}, 0x707070, 0x4D4D4D, 12)) act({Verb::PutCash, {Box, 0}, {}, amounts[i], ""});
    }
    write(inside(714, 396), "Shift click in the backpack to store", 12, tone(0xBCBCBC));
}

using Lines = std::vector<std::pair<std::string, unsigned>>;

static void bubble(const std::string& title, const Lines& lines) {
    float w = measure(title.c_str(), 14).x;
    for (auto& l : lines) w = std::max(w, measure(l.first.c_str(), 12).x);
    ImVec2 size{w + 20 * G, (30 + 16.f * lines.size()) * G}, screen = ImGui::GetIO().DisplaySize, m = ImGui::GetIO().MousePos;
    ImVec2 p{std::min(m.x + 16 * G, screen.x - size.x - 4), std::min(m.y + 16 * G, screen.y - size.y - 4)};
    ImDrawList* d = ImGui::GetForegroundDrawList();
    d->AddRectFilled(p, {p.x + size.x, p.y + size.y}, tone(0x141414, 0.96f), 4 * G);
    auto line = [&](const std::string& t, float px, float y, unsigned color) { d->AddText(semi, em(px), {std::floor(p.x + 10 * G), std::floor(p.y + y * G - em(px) / 2)}, tone(color), t.c_str()); };
    line(title, 14, 15, 0xFFFFFF);
    for (int i = 0; i < (int)lines.size(); i++) line(lines[i].first, 12, 33 + 16.f * i, lines[i].second);
}

static void tooltip(const Cell& c) {
    Lines lines = {{c.category, 0xBCBCBC}};
    if (c.grade >= 0) lines.push_back({gradeNames[c.grade], grades[c.grade]});
    if (!c.detail.empty()) lines.push_back({c.detail, 0xFFFFFF});
    if (c.cash > 0) lines.push_back({money(c.cash), 0x54E717}), lines.push_back({"Click to take, right click for half", 0xBCBCBC});
    else if (!c.lost) lines.push_back({"Amount " + std::to_string(c.count) + " of " + std::to_string(std::max(c.limit, c.count)), 0xFFFFFF});
    if (c.value > 0 && !c.cash) lines.push_back({"Resale value " + shortNumber(c.value), 0x54E717});
    bubble(c.name, lines);
}

static bool matches(const RecipeView& r) { return !*search || contains(r.name, search) || contains(r.category, search); }

static void recipeRow(const RecipeView& r) {
    ImGui::PushID(r.id.c_str());
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x, h = 46 * G;
    bool can = r.possible > 0 && !r.locked;
    d->AddRectFilled(p, {p.x + w, p.y + h}, tone(0xFFFFFF, 0.04f));
    picture({p.x + 5 * G, p.y + 6 * G}, 34 * G, r.icon, r.name, can ? 1 : 0.5f);
    std::string title = r.amount > 1 ? r.name + " x" + std::to_string(r.amount) : r.name;
    fit({p.x + 46 * G, p.y + 13 * G}, title, 12, 160, tone(0xFFFFFF, can ? 1 : 0.6f));
    float x = p.x + 46 * G, stop = p.x + w - 66 * G;
    float y = p.y + 32 * G;
    for (size_t i = 0; i < r.parts.size(); i++) {
        auto& part = r.parts[i];
        std::string t = std::to_string(part.have) + "/" + std::to_string(part.need) + " " + part.name;
        if (i && x + measure(t.c_str(), 10).x > stop - (i + 1 < r.parts.size() ? 26 * G : 0)) {
            write({x, y}, ("+" + std::to_string(r.parts.size() - i)).c_str(), 10, tone(0xBCBCBC));
            break;
        }
        t = ui::fit(t, 10, stop - x - (r.parts.size() > 1 && !i ? 26 * G : 0));
        write({x, y}, t.c_str(), 10, tone(part.have >= part.need ? 0xBCBCBC : 0xFF6B5E));
        x += measure(t.c_str(), 10).x + 8 * G;
    }
    if (ImGui::IsMouseHoveringRect(p, {stop, p.y + h}) && ImGui::IsWindowHovered()) {
        Lines lines = {{std::to_string((int)r.seconds) + " seconds", 0xBCBCBC}};
        for (auto& part : r.parts) lines.push_back({part.name + "  " + std::to_string(part.have) + "/" + std::to_string(part.need), part.have >= part.need ? 0xFFFFFFu : 0xFF6B5Eu});
        if (r.locked) lines.push_back({"Your rank is too low for this item", 0xFFC832});
        bubble(title, lines);
    }
    ImGui::SetCursorScreenPos({p.x + w - 62 * G, p.y + 11 * G});
    if (r.locked) write({p.x + w - 58 * G, p.y + h / 2}, "Locked", 12, tone(0xBCBCBC));
    else if (gameButton("Craft", {56 * G, 24 * G}, can ? 0x278218 : 0x4D4D4D, can ? 0x3BB727 : 0x4D4D4D, 12, can ? 1 : 0.5f) && can)
        craftMore(r.id, ImGui::GetIO().KeyShift ? std::min(5, r.possible) : 1);
    ImGui::SetCursorScreenPos({p.x, p.y + h + 3 * G});
    ImGui::Dummy({1, 0});
    ImGui::PopID();
}

static void jobs(const View& v) {
    box(704, 344, 306, bottom - 344);
    if (v.queue.empty()) {
        write(inside(714, 366), "Nothing in the queue", 12, tone(0xBCBCBC));
        write(inside(714, 386), "Ingredients are used when an item is finished.", 10, tone(0xBCBCBC));
        return;
    }
    ImDrawList* d = ImGui::GetWindowDrawList();
    const JobView& first = v.queue[0];
    fit(inside(714, 356), first.waiting.empty() ? "Making " + first.name : first.waiting, 12, 286, tone(first.waiting.empty() ? 0xFFFFFF : 0xFFC832));
    for (int i = 0; i < (int)v.queue.size() && i < 8; i++) {
        auto& job = v.queue[i];
        ImVec2 p = inside(714 + i * 36, 371), e{p.x + 33 * G, p.y + 33 * G};
        d->AddRectFilled(p, e, tone(0, 0.45f), 4 * G);
        if (i == 0) d->AddRectFilled({p.x, e.y - 33 * G * job.part}, e, tone(0x278218, 0.7f), 4 * G);
        picture({p.x + 4 * G, p.y + 4 * G}, 25 * G, job.icon, job.name, 1);
        if (job.left > 1) write({p.x + 20 * G, p.y + 27 * G}, std::to_string(job.left).c_str(), 10, tone(0xFFFFFF));
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##job", {33 * G, 33 * G})) dropJob(i);
        if (ImGui::IsItemHovered()) bubble(job.name, {{"Click to cancel", 0xBCBCBC}});
        ImGui::PopID();
    }
}

static void listArea(const char* id, float h, void (*rows)(const View&), const View& v) {
    ImGui::SetCursorScreenPos(inside(709, 86));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 0});
    ImGui::BeginChild(id, {298 * G, h * G});
    rows(v);
    ImGui::EndChild();
    ImGui::PopStyleVar();
}

static void recipes(const View& v) {
    int shown = 0;
    for (int pass = 0; pass < 2; pass++)
        for (auto& r : v.recipes)
            if (matches(r) && (r.possible > 0 && !r.locked) == (pass == 0)) recipeRow(r), shown++;
    if (!shown) hintText(v.recipes.empty() ? "No recipes. See leet-assets/recipes.txt." : "No recipe matches the search.");
}

static void mixes(const View& v) {
    if (v.mixes.empty()) hintText("Mixes you discover are listed here.");
    for (auto& m : v.mixes) {
        if (*search && !contains(m.base, search) && !contains(m.mixer, search) && !contains(m.result, search)) continue;
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + w, p.y + 38 * G}, tone(0xFFFFFF, 0.04f));
        fit({p.x + 10 * G, p.y + 12 * G}, m.result, 12, 270, tone(0xFFFFFF));
        fit({p.x + 10 * G, p.y + 27 * G}, m.base + " + " + m.mixer, 10, 270, tone(0xBCBCBC));
        ImGui::Dummy({1, 41 * G});
    }
}

static void sideTabs(const std::vector<const char*>& names, int& value) {
    ImDrawList* d = ImGui::GetWindowDrawList();
    for (int i = 0; i < (int)names.size(); i++) {
        ImVec2 p = inside(704 + i * 102.f, top - 1), e{p.x + 100 * G, p.y + 25 * G};
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(names[i]);
        if (ImGui::InvisibleButton("##tab", {100 * G, 25 * G})) value = i;
        ImGui::PopID();
        if (value == i) d->AddRectFilled(p, e, tone(0xFFFFFF, 0.05f), 5 * G, ImDrawFlags_RoundCornersTop);
        else if (ImGui::IsItemHovered()) d->AddRectFilled(p, e, tone(0, 0.47f), 5 * G, ImDrawFlags_RoundCornersTop);
        write({p.x + (100 * G - measure(names[i], 14).x) / 2, (p.y + e.y) / 2}, names[i], 14, tone(0xFFFFFF, value == i ? 1 : 0.75f));
    }
}

static void side(const View& v) {
    static int tab;
    static bool had;
    std::vector<const char*> names = {"Crafting", "Mixes"};
    if (v.box) names.insert(names.begin(), "Container");
    if (v.box != had) tab = 0;
    had = v.box;
    tab = std::min(tab, (int)names.size() - 1);
    sideTabs(names, tab);
    int page = tab + (v.box ? 0 : 1);
    box(704, top + 24, 306, (page == 1 ? 338 : bottom) - top - 24);
    if (page == 0) container(v);
    if (page == 1) listArea("recipes", 248, recipes, v), jobs(v);
    if (page == 2) listArea("mixes", 320, mixes, v);
}

static const Cell* cellAt(const View& v, const Ref& r) {
    if (r.area < 0 || r.area >= AreaCount || r.index < 0 || r.index >= (int)v.area[r.area].size()) return nullptr;
    return &v.area[r.area][r.index];
}

static void dropHint(ImVec2 m, float side) {
    ImDrawList* d = ImGui::GetForegroundDrawList();
    ImVec2 text = measure("Drop", 14), size{text.x + 20 * G, 24 * G}, p{std::floor(m.x - size.x / 2), std::floor(m.y + side / 2 + 6 * G)};
    d->AddRectFilled(p, {p.x + size.x, p.y + size.y}, tone(0x141414, 0.96f), 4 * G);
    d->AddText(semi, em(14), {p.x + 10 * G, std::floor(p.y + size.y / 2 - em(14) / 2)}, tone(0xFFFFFF), "Drop");
}

static void carry(const View& v) {
    const Cell* c = cellAt(v, drag.from);
    if (!c || !c->has() || c->key != drag.key) {
        drag = {};
        return;
    }
    drag.amount = std::min(drag.amount, c->count);
    outside = !ImGui::IsMouseHoveringRect(inside(0, 0), inside(width, height), false) && ImGui::IsMousePosValid();
    if (ImGui::IsMouseDown(drag.button)) {
        ImDrawList* d = ImGui::GetForegroundDrawList();
        ImVec2 m = ImGui::GetIO().MousePos;
        float s = 44 * G;
        ImVec2 p{m.x - s / 2, m.y - s / 2};
        if (ImTextureID image = icons::find(c->icon)) d->AddImage(image, p, {p.x + s, p.y + s}, {0, 0}, {1, 1}, tone(0xFFFFFF, 0.95f));
        else d->AddText(semi, em(10), p, tone(0xFFFFFF), c->name.c_str());
        std::string n = std::to_string(drag.amount);
        if (c->count > 1) {
            ImVec2 a{p.x + s - 8 * G, p.y + s - 14 * G};
            d->AddText(semi, em(13), {a.x + G, a.y + G}, tone(0, 0.8f), n.c_str());
            d->AddText(semi, em(13), a, tone(0xFFFFFF), n.c_str());
        }
        if (outside) dropHint(m, s);
        return;
    }
    if (outside) act({Verb::Drop, drag.from, {}, drag.amount, drag.key});
    else if (over.area >= 0 && !(over == drag.from)) act({Verb::Move, drag.from, over, drag.amount, drag.key});
    drag = {};
}

static void hotkey() {
    static bool armed;
    static int frames;
    int vk = options.key;
    bool letter = vk >= 'A' && vk <= 'Z', held = hook::focused() && (GetAsyncKeyState(vk) & 0x8000);
    if (ImGui::GetFrameCount() - frames > 2) armed = false;
    frames = ImGui::GetFrameCount();
    if (!armed) {
        armed = !held;
        return;
    }
    if (ImGui::GetIO().WantTextInput) return;
    if (letter ? ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_A + vk - 'A'), false) : held) requestClose();
}

void screen(float shown) {
    if (demo) demoIcons();
    auto v = view();
    G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    over = {};
    if (gamePanel("inventory", "Inventory", width, height, shown, Look::Blue)) {
        ImGui::SetCursorScreenPos(inside(910, 5));
        if (gameButton("Close", {100 * G, 26 * G}, 0x707070, 0x4D4D4D, 14)) requestClose();
        character(*v);
        backpack(*v);
        side(*v);
        if (isOpen()) {
            hotkey();
            if (drag.amount) carry(*v);
            else if (const Cell* c = cellAt(*v, over); c && c->has()) tooltip(*c);
        } else drag = {};
    }
    endGamePanel();
}

static bool reserved(int vk) {
    static const std::string letters = "WASDEQRFGHJMTVXZ";
    if (vk < 7 || vk == VK_ESCAPE || vk == VK_TAB || vk == VK_SPACE || vk == VK_RETURN || (vk >= VK_SHIFT && vk <= VK_MENU)) return true;
    if ((vk >= '0' && vk <= '9') || (vk >= VK_LEFT && vk <= VK_DOWN) || (vk >= VK_LSHIFT && vk <= VK_RMENU) || vk == VK_OEM_3) return true;
    return vk < 128 && letters.find((char)vk) != std::string::npos;
}

static bool pickKey(bool& waiting, const char* row, std::atomic<int>& key, int other) {
    static bool down[256];
    static std::string refused;
    bool fresh = !waiting;
    ImGui::PushID(row);
    ImVec2 p = gameRow(row);
    float w = ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorScreenPos({p.x + w - 130 * G, p.y + 4 * G});
    std::string label = waiting ? "Press a key" : keyName(key);
    if (gameButton(label.c_str(), {120 * G, 26 * G}, waiting ? 0x278218 : 0x707070, waiting ? 0x3BB727 : 0x4D4D4D, 14)) waiting = !waiting, refused = "";
    ImGui::SetCursorScreenPos({p.x, p.y + 34 * G});
    ImGui::Dummy({1, 0});
    ImGui::PopID();
    if (waiting && !refused.empty()) hintText(refused.c_str());
    if (!waiting || !hook::focused()) return false;
    for (int vk = 7; vk < 256; vk++) {
        bool now = GetAsyncKeyState(vk) & 0x8000, edge = now && !down[vk] && !fresh;
        down[vk] = now;
        if (!edge) continue;
        waiting = false;
        if (vk != VK_ESCAPE && (reserved(vk) || vk == other)) refused = "The game or another feature uses " + keyName(vk) + ".", waiting = true;
        else if (vk != VK_ESCAPE) return key = vk, true;
    }
    return false;
}

void optionRows() {
    static bool waiting, waitingDrop;
    bool changed = pickKey(waiting, "Open the inventory", options.key, options.dropKey);
    changed |= pickKey(waitingDrop, "Drop the held item (Ctrl: the stack)", options.dropKey, options.key);
    auto tick = [&](const char* label, std::atomic<bool>& value) {
        bool on = value;
        if (gameTick(label, on)) value = on, changed = true;
    };
    tick("Use this screen for containers", options.containers);
    tick("Pick up into the backpack when the hotbar is full", options.pickup);
    tick("Reload from the backpack", options.reload);
    if (changed) saveOptions();
}
}
