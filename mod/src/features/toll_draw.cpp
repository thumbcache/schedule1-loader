#include "servers.hpp"
#include "style.hpp"
#include "toll_game.hpp"
#include <mutex>

namespace toll {
static std::mutex lock;
static View shown;

void show(View view) {
    std::lock_guard g(lock);
    shown = std::move(view);
}

void draw() {
    View v;
    {
        std::lock_guard g(lock);
        v = shown;
    }
    ui::G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    if (!v.title.empty()) ui::message(v.title, v.under, v.strength, 90);
    if (v.deadly) ui::prompt("toll worry", "", "", "This could kill you", 0, 86, 0xFF6A5E);
    if (v.sick) ui::prompt("toll sick", "", "X", "Throw up", 0, 95);
    if (v.cure) ui::prompt("toll cure", "", "R", v.cureText, 0, 94);
    if (!v.helpTip.empty()) ui::prompt("toll help", v.helpHold ? "Hold" : "", v.helpHold ? "E" : "", v.helpTip, v.progress, 92);
    if (!v.tip.empty()) ui::tip("toll tip", v.tip);
    if (!v.friends.empty()) ui::tip("toll friend", v.friends, 1, 60);
}
}
