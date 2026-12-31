#include "character.hpp"
#include "common.hpp"
#include "outfits.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>

namespace character {
using ui::G;
static bool changed;

static Tint tintOf(unsigned rgb) { return {(rgb >> 16 & 255) / 255.f, (rgb >> 8 & 255) / 255.f, (rgb & 255) / 255.f, 1}; }
static bool alike(const Tint& a, const Tint& b) { return std::fabs(a.r - b.r) + std::fabs(a.g - b.g) + std::fabs(a.b - b.b) < 0.01f; }
static ImU32 paint(const Tint& t) { return ImGui::GetColorU32({t.r, t.g, t.b, 1}); }

static void slide(const char* label, float& value, float lo, float hi, const char* fmt, float scale = 100) {
    static std::map<std::string, std::atomic<float>> store;
    auto& v = store[label];
    v = value * scale;
    if (!ui::gameSlider(label, v, lo * scale, hi * scale, fmt)) return;
    float next = v / scale;
    if (std::fabs(next) < 0.02f && lo < 0) next = 0;
    if (next != value) value = next, changed = true;
}

static void gap(float h) { ImGui::Dummy({1, h * G}); }
static void title(const char* text) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    ui::write({p.x + 10 * G, p.y + 13 * G}, text, 14, ui::tone(0xFFFFFF));
    ImGui::Dummy({1, 24 * G});
}

static bool chip(const char* label, bool on, float width, unsigned chosen = 0x278218) {
    ImGui::PushID(label);
    ImVec2 p = ImGui::GetCursorScreenPos(), size{width, 30 * G};
    bool clicked = ImGui::InvisibleButton("##c", size);
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, {p.x + size.x, p.y + size.y}, ui::tone(on ? chosen : ImGui::IsItemHovered() ? 0x4D4D4D : 0x373737), 4 * G);
    d->PushClipRect(p, {p.x + size.x, p.y + size.y}, true);
    ui::write({p.x + std::max(6 * G, (size.x - ui::measure(label, 12).x) / 2), p.y + size.y / 2}, label, 12, ui::tone(0xFFFFFF));
    d->PopClipRect();
    ImGui::PopID();
    return clicked;
}

template <class On, class Pick> static void grid(const std::vector<Choice>& all, int columns, On on, Pick pick) {
    float left = ImGui::GetCursorPosX() + 10 * G, space = 6 * G;
    float width = std::floor((ImGui::GetContentRegionAvail().x - 20 * G - space * (columns - 1)) / columns);
    for (int i = 0; i < (int)all.size(); i++) {
        if (i % columns) ImGui::SameLine(0, space);
        else ImGui::SetCursorPosX(left);
        if (chip(all[i].name, on(all[i]), width)) pick(all[i]), changed = true;
    }
}

static void choose(const std::vector<Choice>& all, int columns, std::string& value) {
    grid(all, columns, [&](const Choice& c) { return value == c.id; }, [&](const Choice& c) { value = c.id; });
}

static void swatches(const char* id, const std::vector<Tint>& all, int columns, Tint& value) {
    ImGui::PushID(id);
    float left = ImGui::GetCursorPosX() + 10 * G, space = 6 * G, width = std::floor((ImGui::GetContentRegionAvail().x - 20 * G - space * (columns - 1)) / columns);
    for (int i = 0; i < (int)all.size(); i++) {
        if (i % columns) ImGui::SameLine(0, space);
        else ImGui::SetCursorPosX(left);
        ImGui::PushID(i);
        ImVec2 p = ImGui::GetCursorScreenPos(), e{p.x + width, p.y + 28 * G};
        if (ImGui::InvisibleButton("##s", {width, 28 * G})) value = all[i], changed = true;
        ImDrawList* d = ImGui::GetWindowDrawList();
        d->AddRectFilled(p, e, paint(all[i]), 4 * G);
        if (alike(all[i], value)) d->AddRect(p, e, ui::tone(0xFFFFFF), 4 * G, 0, 2 * G);
        else if (ImGui::IsItemHovered()) d->AddRect(p, e, ui::tone(0xFFFFFF, 0.5f), 4 * G, 0, G);
        ImGui::PopID();
    }
    ImGui::PopID();
}

static void freeColour(const char* id, Tint& value) {
    static std::string opened;
    ImGui::PushID(id);
    bool on = opened == id;
    if (ui::gameTick("Any colour", on)) opened = on ? id : "";
    if (on) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 10 * G);
        ImGui::SetNextItemWidth(250 * G);
        if (ImGui::ColorPicker3("##p", &value.r, ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_NoSmallPreview | ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel | ImGuiColorEditFlags_NoOptions)) changed = true;
    }
    ImGui::PopID();
}

static std::vector<Tint> skinTones() {
    static const unsigned depth[] = {0xF6E0D0, 0xEBC9B0, 0xDDB394, 0xC99A78, 0xB07F5D, 0x946446, 0x774C33, 0x5A3725, 0x3F261A};
    static const float under[][3] = {{0.99f, 0.965f, 1.04f}, {1, 1, 1}, {1.01f, 0.99f, 0.92f}, {0.965f, 0.985f, 0.89f}};
    std::vector<Tint> out;
    for (auto& u : under)
        for (unsigned rgb : depth) {
            Tint t = tintOf(rgb);
            out.push_back({std::min(1.f, t.r * u[0]), std::min(1.f, t.g * u[1]), std::min(1.f, t.b * u[2]), 1});
        }
    return out;
}

static std::vector<Tint> tints(std::initializer_list<unsigned> all) {
    std::vector<Tint> out;
    for (unsigned rgb : all) out.push_back(tintOf(rgb));
    return out;
}

static void toggle(Marks& marks, const std::string& id, float strength) {
    if (!marks.erase(id)) marks[id] = strength;
}

static void bodyPage(Look& l) {
    static const std::vector<Choice> kinds = {{"1", "Male"}, {"2", "Female"}};
    title("Body type");
    grid(kinds, 2, [&](const Choice& c) { return l.gender == c.id[0] - '0'; }, [&](const Choice& c) { l.gender = c.id[0] - '0'; });
    gap(6);
    float cm = l.extras.height * 180;
    slide("Height", cm, 0.92f * 180, 1.08f * 180, "%.0f cm", 1);
    if (std::fabs(cm - l.extras.height * 180) > 0.01f) l.extras.height = cm / 180;
    slide("Weight", l.weight, 0, 1, "%.0f");
    slide("Slim to muscular", l.extras.build, -1, 1, "%.0f");
    slide("Muscle definition", l.extras.definition, 0, 1, "%.0f");
    gap(6);
    title("Fine tuning");
    slide("Shoulders", l.extras.shoulders, -1, 1, "%.0f");
    slide("Arms", l.extras.arms, -1, 1, "%.0f");
    slide("Chest", l.extras.chest, -1, 1, "%.0f");
    slide("Legs", l.extras.legs, -1, 1, "%.0f");
    gap(4);
    ui::hintText("Height does not change your view or how you move.");
    ui::hintText("Muscles and height are only seen by players who have this mod.");
}

static void skinPage(Look& l, std::string& note) {
    static const auto tones = skinTones();
    title("Skin tone: cool, neutral, warm and olive");
    swatches("skin", tones, 9, l.skin);
    freeColour("skin", l.skin);
    gap(6);
    title("Face");
    for (auto& d : faceDetails) {
        float v = l.marks.count(d.id) ? l.marks[d.id] : 0, was = v;
        slide(d.name, v, 0, 1, "%.0f");
        if (v == was) continue;
        if (v < 0.05f) l.marks.erase(d.id);
        else l.marks[d.id] = v;
    }
    gap(6);
    title("Body");
    auto tick = [&](const char* name, Marks& marks, const char* id) {
        bool on = marks.count(id);
        if (!ui::gameTick(name, on)) return;
        if (on && bodyLayers(l) >= bodyRoom) note = "Three body details fit. Remove one first.";
        else toggle(marks, id, 1), changed = true;
    };
    for (auto& m : bodyMarks) tick(m.name, l.extras.marks, m.id);
    tick("Chest hair", l.marks, "chesthair");
    ui::hintText("Up to three body details and tattoos fit under clothes.");
}

static void facePage(Look& l) {
    title("Expression");
    choose(faces, 3, l.face);
    gap(6);
    title("Eyes");
    static const auto eyes = tints({0xFFFFFF, 0xFFE6E6, 0xFFD2D2, 0xFFA7A7, 0xFFF4DF, 0xFFE8BD, 0xE8FFE9, 0xE8FDFF});
    swatches("eyes", eyes, 8, l.eyes);
    freeColour("eyes", l.eyes);
    slide("Pupils", l.pupil, 0, 1, "%.0f");
    slide("Upper eyelids", l.upperLid, 0, 1, "%.0f");
    slide("Lower eyelids", l.lowerLid, 0, 1, "%.0f");
    gap(6);
    title("Eyebrows");
    slide("Size", l.browScale, 0, 1.7f, "%.0f");
    slide("Thickness", l.browThickness, 0.5f, 2.5f, "%.0f");
    slide("Position", l.browHeight, -1, 1, "%.0f");
    slide("Angle", l.browAngle, -10, 10, "%.1f", 1);
}

static void hairPage(Look& l) {
    title("Hair");
    choose(hairs, 4, l.hair);
    gap(6);
    title("Facial hair");
    choose(beards, 4, l.beard);
    gap(6);
    title("Colour");
    static const auto colours = tints({0x131313, 0x303030, 0x525252, 0x848484, 0xCFCFCF, 0x1F130B, 0x331E10, 0x4F3421, 0x654833, 0x8E6A50, 0xE9A73F, 0xB7873A, 0x826029, 0x714A1A, 0xC36F41, 0xA44E20, 0xB74A44, 0x6C2D29, 0xDD793E, 0x95582C, 0x4B91C0, 0x38BC48, 0xD15AA8, 0x8C4DCF});
    swatches("hair", colours, 12, l.hairColor);
    freeColour("hair", l.hairColor);
}

static void marksPage(Look& l, std::string& note) {
    auto pick = [&](Marks& marks, bool face) {
        return [&, face](const Choice& c) {
            bool full = face ? faceLayers(l) >= faceRoom : bodyLayers(l) >= bodyRoom;
            if (!marks.count(c.id) && full) note = face ? "The face is full. Remove a detail first." : "Three body details fit. Remove one first.";
            else toggle(marks, c.id, 1);
        };
    };
    title("Tattoos on the body");
    grid(bodyTattoos, 3, [&](const Choice& c) { return l.marks.count(c.id) > 0; }, pick(l.marks, false));
    gap(6);
    title("Tattoos on the face");
    grid(faceTattoos, 3, [&](const Choice& c) { return l.marks.count(c.id) > 0; }, pick(l.marks, true));
    gap(6);
    title("Scars on the face");
    grid(faceMarks, 3, [&](const Choice& c) { return l.extras.marks.count(c.id) > 0; }, pick(l.extras.marks, true));
    gap(4);
    ui::hintText("Scars are only seen by players who have this mod.");
}

static int renaming = -1;
static void renameLook(const Shown& s, ImVec2 p, Answer& out) {
    static char name[40];
    static int shown = -1;
    if (shown != renaming) snprintf(name, sizeof name, "%s", s.saved[renaming].name.c_str()), shown = renaming;
    ImGui::SetCursorScreenPos({p.x + 72 * G, p.y + 6 * G});
    ui::gameInput("##rename", "Name", name, sizeof name, 300);
    ImGui::SetCursorScreenPos({p.x + 380 * G, p.y + 7 * G});
    if (ui::gameButton("Save name", {96 * G, 28 * G}, 0x278218, 0x3BB727, 13)) out.ask = Ask::Rename, out.index = renaming, out.name = name, renaming = shown = -1;
    ImGui::SetCursorScreenPos({p.x + 482 * G, p.y + 7 * G});
    if (ui::gameButton("Back", {70 * G, 28 * G}, 0x707070, 0x4D4D4D, 13)) renaming = shown = -1;
}

static void looksPage(Shown& s, Answer& out) {
    static char name[40];
    ui::hintText("A look is your body, skin, face and hair. Clothes are under Outfits.");
    title("Keep this look");
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 10 * G);
    ui::gameInput("##name", "Name", name, sizeof name, 400);
    ImGui::SameLine(0, 8 * G);
    if (ui::gameButton("Keep", {110 * G, 30 * G}, 0x707070, 0x4D4D4D, 14) && *name) out.ask = Ask::Keep, out.name = name, name[0] = 0;
    gap(8);
    title("Kept looks");
    if (s.saved.empty()) ui::hintText("Nothing here yet.");
    for (int i = 0; i < (int)s.saved.size(); i++) {
        ImGui::PushID(i);
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        ImDrawList* d = ImGui::GetWindowDrawList();
        d->AddRectFilled(p, {p.x + w, p.y + 42 * G}, ui::tone(0xFFFFFF, 0.04f));
        d->AddRectFilled({p.x + 10 * G, p.y + 9 * G}, {p.x + 34 * G, p.y + 33 * G}, paint(s.saved[i].look.skin), 4 * G);
        d->AddRectFilled({p.x + 38 * G, p.y + 9 * G}, {p.x + 62 * G, p.y + 33 * G}, paint(s.saved[i].look.hairColor), 4 * G);
        if (renaming == i) renameLook(s, p, out);
        else {
            ui::write({p.x + 74 * G, p.y + 21 * G}, s.saved[i].name.c_str(), 14, ui::tone(0xFFFFFF));
            ImGui::SetCursorScreenPos({p.x + w - 264 * G, p.y + 7 * G});
            if (ui::gameButton("Use", {80 * G, 28 * G}, 0x278218, 0x3BB727, 14)) out.ask = Ask::Load, out.index = i;
            ImGui::SetCursorScreenPos({p.x + w - 176 * G, p.y + 7 * G});
            if (ui::gameButton("Rename", {80 * G, 28 * G}, 0x707070, 0x4D4D4D, 14)) renaming = i;
            ImGui::SetCursorScreenPos({p.x + w - 88 * G, p.y + 7 * G});
            if (ui::gameButton("Delete", {80 * G, 28 * G}, 0x707070, 0x4D4D4D, 14)) out.ask = Ask::Drop, out.index = i, renaming = -1;
        }
        ImGui::SetCursorScreenPos({p.x, p.y + 47 * G});
        ImGui::Dummy({1, 0});
        ImGui::PopID();
    }
}

static void turnAvatar(Shown& s, float edge) {
    ImGuiIO& io = ImGui::GetIO();
    static bool turning;
    bool free = io.MousePos.x < edge && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup);
    if (ImGui::IsMouseClicked(0)) turning = free;
    if (!ImGui::IsMouseDown(0)) turning = false;
    if (turning) s.view.turn = std::remainder(s.view.turn - io.MouseDelta.x * 0.4f, 360.f);
    if (free && io.MouseWheel) s.view.zoom = std::clamp(s.view.zoom + io.MouseWheel * 0.12f, 0.f, 1.f);
}

static void placeholder(ImVec2 screen, float edge) {
    ImDrawList* d = ImGui::GetBackgroundDrawList();
    float w = 300 * G, h = 820 * G, x = (edge - w) / 2, y = (screen.y - h) / 2;
    d->AddRectFilled({x, y}, {x + w, y + h}, IM_COL32(0, 0, 0, 90), 4 * G);
    const char* text = "Your character stands here";
    ImVec2 size = ui::measure(text, 14);
    d->AddText(ui::semi, ui::em(14), {x + (w - size.x) / 2, screen.y / 2}, IM_COL32(200, 200, 200, 255), text);
}

static void footer(Shown& s, Answer& out, float h) {
    auto button = [&](float x, float w, const char* label, bool on, unsigned normal, unsigned hovered, Ask ask) {
        ImGui::SetCursorScreenPos(ui::inside(x, h - 52));
        if (ui::gameButton(label, {w * G, 34 * G}, on ? normal : 0x373737, on ? hovered : 0x373737, 15, on ? 1 : 0.6f) && on) out.ask = ask;
    };
    button(20, 84, "Undo", s.canUndo, 0x707070, 0x4D4D4D, Ask::Undo);
    button(110, 84, "Redo", s.canRedo, 0x707070, 0x4D4D4D, Ask::Redo);
    button(200, 84, "Reset", s.canUndo, 0x707070, 0x4D4D4D, Ask::Reset);
    button(526, 104, "Cancel", true, 0x707070, 0x4D4D4D, Ask::Cancel);
    button(636, 114, "Save", true, 0x278218, 0x3BB727, Ask::Save);
}

static void viewBar(Shown& s) {
    static const char* names[] = {"Whole body", "Face"};
    for (int i = 0; i < 2; i++) {
        ImGui::SetCursorScreenPos(ui::inside(490 + i * 128.f, 14));
        if (chip(names[i], (s.view.zoom > 0.5f) == (i == 1), 122 * G, 0x707070)) s.view.zoom = (float)i;
    }
    ImGui::SetCursorScreenPos(ui::inside(362, 14));
    if (chip(s.view.clothes ? "Clothes on" : "Clothes off", false, 122 * G)) s.view.clothes = !s.view.clothes;
}

static void page(Shown& s, int tab, Answer& out) {
    Look& l = s.look;
    if (tab == 0) bodyPage(l);
    if (tab == 1) skinPage(l, s.note);
    if (tab == 2) facePage(l);
    if (tab == 3) hairPage(l);
    if (tab == 4) marksPage(l, s.note);
    if (tab == 5) looksPage(s, out);
    if (tab == 6) outfits::page(s.note);
}

Answer drawEditor(Shown& s) {
    static const char* tabs[] = {"Body", "Skin", "Face", "Hair", "Marks", "Looks", "Outfits"};
    static int tab;
    Answer out;
    changed = false;
    std::string before = s.note;
    ImVec2 screen = ImGui::GetIO().DisplaySize;
    float w = 770, h = 1000;
    G = std::min(screen.y / 1080, screen.x * 0.42f / w);
    ImVec2 size{w * G, h * G}, at{std::floor(screen.x - size.x - 30 * G), std::floor((screen.y - size.y) / 2)};
    turnAvatar(s, at.x);
    if (s.placeholder) placeholder(screen, at.x);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 1);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 8 * G);
    ImGui::PushFont(ui::semi, ui::em(14) / ui::S);
    ImGui::SetNextWindowPos(at);
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("character", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::GetWindowDrawList()->AddRectFilled(at, {at.x + size.x, at.y + size.y}, ui::tone(0, 0.784f));
    ui::write({at.x + 30 * G, at.y + 30 * G}, "Character", 18, ui::tone(0xFFFFFF));
    viewBar(s);
    ui::gameTabs(tabs, 7, tab);
    ui::gameContent(tabs[tab], w - 40, h - 80 - 88);
    page(s, tab, out);
    ui::endGameContent();
    const char* line = s.note.empty() ? "Drag the character to turn it. Scroll to zoom." : s.note.c_str();
    ui::write(ui::inside(30, h - 70), line, 12, ui::tone(s.note.empty() ? 0xA8A8A8 : 0xFFFFFF));
    footer(s, out, h);
    ImGui::End();
    ImGui::PopFont();
    ImGui::PopStyleVar(4);
    if (changed && s.note == before) s.note.clear();
    if (changed) clamp(s.look);
    out.changed = changed;
    out.settled = !ImGui::IsMouseDown(0);
    return out;
}
}
