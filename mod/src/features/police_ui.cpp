#include "hook.hpp"
#include "police.hpp"
#include "style.hpp"
#include <algorithm>

namespace crime {
using namespace ui;

static void line(ImVec2 p, float x, float y, const std::string& text, float px, unsigned rgb = 0xFFFFFF) { write({p.x + x * G, p.y + y * G}, text.c_str(), px, tone(rgb)); }

static void paragraph(const char* heading, const std::vector<const char*>& lines) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    line(p, 2, 12, heading, 15);
    for (size_t i = 0; i < lines.size(); i++) line(p, 2, 34 + i * 19.f, lines[i], 12.5f, 0xBDBDBD);
    ImGui::Dummy({1, (34 + lines.size() * 19.f) * G});
}

static void payButtons(const Look& look, ImVec2 p, float w) {
    bool can = look.bounty > 0 && !look.level && !look.paying;
    int part = std::min(200, look.bounty);
    auto button = [&](float right, int amount, bool main) {
        bool open = can && look.balance >= (float)amount;
        std::string label = "Pay " + ui::money(amount);
        ImGui::PushID(main);
        ImGui::SetCursorScreenPos({p.x + w - right * G, p.y + 84 * G});
        if (gameButton(label.c_str(), {120 * G, 30 * G}, main ? 0x278218 : 0x707070, main ? 0x3BB727 : 0x4D4D4D, 14, open ? 1 : 0.35f) && open) pay(amount);
        ImGui::PopID();
    };
    if (look.bounty > part) button(264, part, false);
    button(134, look.bounty, true);
}

static void head(const Look& look) {
    static const char* const levels[] = {"Not wanted", "Being looked for", "Wanted for arrest", "Wanted, resisting", "Wanted, dangerous"};
    float w = ImGui::GetContentRegionAvail().x;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + w, p.y + 126 * G}, tone(0xFFFFFF, 0.06f));
    line(p, 14, 20, "Price on your head", 13, 0xBCBCBC);
    line(p, 14, 48, ui::money(look.bounty), 28, look.bounty ? 0xFFFFFF : 0x54E717);
    line(p, 14, 77, standing(look.bounty), 13, 0xDDDDDD);
    const char* level = levels[std::clamp(look.level, 0, 4)];
    write({p.x + w - 14 * G - measure(level, 14).x, p.y + 20 * G}, level, 14, tone(look.level ? 0xFF6161 : 0xBCBCBC));
    line(p, 14, 100, look.paying ? "Payment on its way" : look.level ? "Lose the police first" : "Paid from the bank", 12, 0xBCBCBC);
    if (look.bounty) payButtons(look, p, w);
    ImGui::SetCursorScreenPos({p.x, p.y + 140 * G});
    ImGui::Dummy({1, 0});
}

static void hotkey() {
    static int last;
    static bool armed;
    bool held = hook::focused() && (GetAsyncKeyState(options.key) & 0x8000);
    if (ImGui::GetFrameCount() - last > 2) armed = false;
    last = ImGui::GetFrameCount();
    if (!held) armed = true;
    else if (armed) armed = false, close();
}

void panel(const Look& look, float shown) {
    float w = 620, h = 516;
    gamePanel("police", "Police", w, h, shown, ui::Look::Blue);
    gameContent("police page", w - 40, h - 56 - 64, 56);
    if (look.ready) head(look);
    else hintText("Bounties are off, or the host does not have them.");
    paragraph("How it goes away", {"A tenth falls away every day you stay out of trouble, at least $25.", "An arrest takes half of it."});
    paragraph("Detectives", {"After a crime nobody saw, a detective may look at the place.", "Stay out of sight there until it is over."});
    paragraph("Undercover buyers", {"They pay too much, ask for your source, talk to a radio or speak oddly.", "One odd thing can be chance. Two mean police. Ask before you sell."});
    endGameContent();
    ImGui::SetCursorScreenPos(inside(w - 134, h - 50));
    if (press("Close", {114 * G, 34 * G}, Press::Plain)) close();
    endGamePanel();
    hotkey();
}

void optionRows() {
    static const std::vector<std::string> keys = {"L", "P", "Y"};
    auto tick = [](const char* label, std::atomic<bool>& value) {
        bool on = value;
        if (gameTick(label, on)) value = on;
    };
    tick("Police answer robberies and other crimes", options.enabled);
    tick("Roadblocks after serious crimes", options.roadblocks);
    tick("Price on your head", options.bounties);
    tick("Detectives and undercover buyers", options.plain);
    tick("SWAT at four stars", options.swat);
    tick("Police helicopter", options.heli);
    int index = 0;
    for (size_t i = 0; i < keys.size(); i++)
        if (keys[i][0] == options.key) index = (int)i;
    if (gameDropdown("Open the police page", keys, index)) options.key = keys[index][0];
    hintText("In a shared game only the host's choice counts.");
}
}
