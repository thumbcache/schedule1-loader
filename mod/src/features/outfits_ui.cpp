#include "common.hpp"
#include "outfits.hpp"
#include "style.hpp"
#include <cstring>

namespace outfits {
using ui::G;

static void title(const char* text) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    ui::write({p.x + 10 * G, p.y + 13 * G}, text, 14, ui::tone(0xFFFFFF));
    ImGui::Dummy({1, 24 * G});
}

static void keepLine(Answer& out) {
    static char name[40];
    title("Keep what you are wearing");
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 10 * G);
    ui::gameInput("##outfit", "Name", name, sizeof name, 480);
    ImGui::SameLine(0, 8 * G);
    if (ui::gameButton("Keep", {110 * G, 30 * G}, 0x707070, 0x4D4D4D, 14)) out.ask = Ask::Keep, out.name = name, name[0] = 0;
    ImGui::Dummy({1, 6 * G});
}

static void renameLine(Panel& s, ImVec2 p, Answer& out) {
    static char name[40];
    static int shown = -1;
    if (shown != s.renaming || ImGui::IsWindowAppearing()) snprintf(name, sizeof name, "%s", s.rows[s.renaming].name.c_str()), shown = s.renaming;
    ImGui::SetCursorScreenPos({p.x + 6 * G, p.y + 5 * G});
    ui::gameInput("##rename", "Name", name, sizeof name, 300);
    ImGui::SetCursorScreenPos({p.x + 314 * G, p.y + 6 * G});
    if (ui::gameButton("Save name", {96 * G, 28 * G}, 0x278218, 0x3BB727, 13)) out.ask = Ask::Rename, out.index = s.renaming, out.name = name, shown = -1;
    ImGui::SetCursorScreenPos({p.x + 416 * G, p.y + 6 * G});
    if (ui::gameButton("Back", {70 * G, 28 * G}, 0x707070, 0x4D4D4D, 13)) s.renaming = shown = -1;
}

static void buttons(Panel& s, int i, ImVec2 p, float w, Answer& out) {
    const Row& r = s.rows[i];
    float x = p.x + w - 8 * G;
    auto button = [&](const char* label, float width, bool on, unsigned normal, unsigned hovered) {
        x -= width * G;
        ImGui::SetCursorScreenPos({x, p.y + 6 * G});
        x -= 6 * G;
        return ui::gameButton(label, {width * G, 28 * G}, on ? normal : 0x373737, on ? hovered : 0x373737, 13, on ? 1 : 0.6f) && on;
    };
    if (button(r.worn ? "Wearing" : "Put on", 84, r.ready, 0x278218, 0x3BB727)) out.ask = Ask::Wear, out.index = i;
    bool trying = s.trying == i;
    if (button(trying ? "Stop" : "Preview", 80, true, 0x707070, 0x4D4D4D)) out.ask = trying ? Ask::Stop : Ask::Try, out.index = i;
    if (!r.own) return;
    if (button("Delete", 70, true, 0x707070, 0x4D4D4D)) out.ask = Ask::Drop, out.index = i;
    if (button("Rename", 74, true, 0x707070, 0x4D4D4D)) s.renaming = i;
}

static void row(Panel& s, int i, Answer& out) {
    const Row& r = s.rows[i];
    ImGui::PushID(i);
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x, h = 62 * G;
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, {p.x + w, p.y + h}, ui::tone(0xFFFFFF, s.trying == i ? 0.1f : 0.04f));
    if (s.renaming == i) renameLine(s, p, out);
    else {
        ui::write({p.x + 12 * G, p.y + 20 * G}, r.name.c_str(), 15, ui::tone(0xFFFFFF));
        buttons(s, i, p, w, out);
    }
    d->PushClipRect(p, {p.x + w - 8 * G, p.y + h}, true);
    ui::write({p.x + 12 * G, p.y + 47 * G}, s.loading ? "Looking through your clothes." : r.line.c_str(), 12, ui::tone(0xBCBCBC));
    d->PopClipRect();
    ImGui::SetCursorScreenPos({p.x, p.y + h + 5 * G});
    ImGui::Dummy({1, 0});
    ImGui::PopID();
}

Answer drawPanel(Panel& s) {
    Answer out;
    keepLine(out);
    title("Your outfits");
    int count = (int)s.rows.size(), i = 0;
    if (!count || !s.rows[0].own) ui::hintText("Nothing here yet.");
    for (; i < count && s.rows[i].own; i++) row(s, i, out);
    title("Ready-made");
    for (; i < count; i++) row(s, i, out);
    ui::hintText("An outfit uses clothes you own, from your backpack and your hotbar.");
    ui::hintText("What you take off goes into your backpack. Preview only shows it here.");
    return out;
}
}
