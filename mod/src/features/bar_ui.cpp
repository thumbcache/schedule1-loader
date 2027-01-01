#include "bar.hpp"
#include "drinks.hpp"
#include "drinks_art.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>

namespace bar {
using namespace ui;
static std::atomic<bool> open{false};
static double askedAt = -9;
static constexpr unsigned faint = 0xBCBCBC, good = 0x54E717, warm = 0xE5882A;

bool pageOpen() { return open; }
void openPage() { open = true; }
void closePage() { open = false; }

static void line(ImVec2 p, float x, float y, const std::string& text, float px, unsigned rgb = 0xFFFFFF) { write({p.x + x * G, p.y + y * G}, text.c_str(), px, tone(rgb)); }

static std::string clockText(float seconds) {
    int s = std::max(0, (int)seconds);
    char out[16];
    snprintf(out, sizeof out, "%d:%02d", s / 60, s % 60);
    return out;
}

static void fact(float x, const char* name, const std::string& value) {
    write(inside(x, 74), name, 12, tone(faint));
    write(inside(x, 95), value.c_str(), 17, tone(0xFFFFFF));
}

static void guestRow(const Seen& s, float width) {
    auto* card = drinks::cocktailOf(s.drink);
    if (!card) return;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* d = ImGui::GetWindowDrawList();
    float h = 66 * G;
    d->AddRectFilled(p, {p.x + width, p.y + h}, tone(0x313131), 9 * G);
    if (ImTextureID art = drinks::art::find(std::string("icon_") + card->model)) d->AddImage(art, {p.x + 8 * G, p.y + 4 * G}, {p.x + 66 * G, p.y + 62 * G}, {0, 1}, {1, 0}, tone(0xFFFFFF));
    line(p, 80, 22, fit(card->name, 16, width - 160 * G), 16);
    line(p, 80, 45, fit(s.state, 13, width - 160 * G), 13, s.have && s.waiting ? good : faint);
    if (s.waiting) {
        std::string left = clockText(s.left);
        line({p.x + width - measure(left.c_str(), 16).x, p.y}, -16, 33, left, 16, s.left < 60 ? warm : 0xFFFFFF);
    }
    ImGui::Dummy({width, h});
}

static void guests(const View& v) {
    if (!v.guests.empty()) {
        for (auto& g : v.guests) guestRow(g, ImGui::GetContentRegionAvail().x);
        return hintText("Talk to a guest with the drink in your hotbar to serve it.");
    }
    const char* why = !v.people ? "Guests stay away while people cannot be shown, for example when a friend has no mod."
        : !v.open ? "The bar is closed. Nobody comes in."
        : !v.hours ? "Guests come from 2 pm to 2 am."
        : v.today >= guestsADay ? "That was the last guest for today."
                                : "Nobody here yet. Stay close and somebody will walk in.";
    hintText(why);
}

static bool button(const char* label, float x, float y, float w, bool main = false) {
    ImGui::SetCursorScreenPos(inside(x, y));
    return press(label, {w * G, 36 * G}, main ? Press::Main : Press::Plain);
}

static void buttons(const View& v, float w, float y) {
    if (button("Mix drinks", 20, y, 130, true)) act(Act::Mix);
    if (button(v.open ? "Close the bar" : "Open the bar", 160, y, 140)) act(Act::Toggle);
    if (button("Move", 310, y, 90)) act(Act::Move);
    bool sure = ImGui::GetTime() - askedAt < 3;
    std::string back = sure ? "Really?" : "Give back, " + ui::money(refund);
    if (button(back.c_str(), 410, y, 150)) {
        if (sure) act(Act::GiveBack), askedAt = -9;
        else askedAt = ImGui::GetTime();
    }
    if (button("Done", w - 110, y, 90)) closePage();
}

void drawPage() {
    static float shown;
    shown += ((open ? 1.f : 0.f) - shown) * std::min(1.f, ImGui::GetIO().DeltaTime * 13);
    if (!open && shown < 0.02f) return void(shown = 0);
    if (!open && shown < 0.05f) shown = 0;
    if (shown <= 0) return;
    auto v = view();
    constexpr float w = 700, h = 470;
    if (gamePanel("##bar", ("Bar, " + v->place).c_str(), w, h, shown, Look::Red)) {
        fact(30, "Today", money(v->takenToday));
        fact(170, "Guests today", std::to_string(v->today) + " of " + std::to_string(guestsADay));
        fact(320, "Served", std::to_string(v->served));
        fact(430, "Left without a drink", std::to_string(v->walked));
        fact(590, "In total", money(v->taken));
        ImGui::SetCursorScreenPos(inside(20, 122));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {5 * G, 6 * G});
        ImGui::BeginChild("guests", {(w - 40) * G, 280 * G});
        guests(*v);
        ImGui::EndChild();
        ImGui::PopStyleVar();
        if (!v->note.empty()) write(inside(30, 408), fit(v->note, 12, (w - 60) * G).c_str(), 12, tone(warm));
        buttons(*v, w, h - 52);
    }
    endGamePanel();
}

void drawHint(const Hint& h) {
    float most = ImGui::GetIO().DisplaySize.x * 0.7f;
    std::string first = fit(h.line, 17, most), second = fit(h.keys, 14, most);
    float w = std::max(measure(first.c_str(), 17).x, measure(second.c_str(), 14).x) + 110 * G;
    Slot s = slot("bar hint", ui::Place::Lower, {w, 66 * G}, 20);
    if (!s) return;
    ImDrawList* d = hudShade(s, 0.72f);
    float x = s.at.x + s.size.x / 2;
    hudText(d, {x, s.at.y + 23 * G}, first, 17, h.good ? 0xFFFFFF : 0xFF6161, 0.5f);
    hudText(d, {x, s.at.y + 46 * G}, second, 14, 0xC8C8C8, 0.5f);
    endHudBox();
}
}
