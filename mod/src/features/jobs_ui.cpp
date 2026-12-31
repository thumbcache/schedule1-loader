#include "hook.hpp"
#include "jobs.hpp"
#include "servers.hpp"
#include "style.hpp"
#include <algorithm>

namespace jobs {
using namespace ui;

static std::string keyName(int vk) {
    if (vk >= 'A' && vk <= 'Z') return std::string(1, (char)vk);
    char name[32] = "?";
    GetKeyNameTextA(MapVirtualKeyA(vk, MAPVK_VK_TO_VSC) << 16, name, sizeof name);
    return name;
}

static void line(ImVec2 p, float x, float y, const std::string& text, float px, unsigned rgb = 0xFFFFFF) { write({p.x + x * G, p.y + y * G}, text.c_str(), px, tone(rgb)); }

static std::string payText(const Offer& o) { return "$" + std::to_string(o.pay) + (o.bonus ? " + $" + std::to_string(o.bonus) : ""); }

static void current(const Job& j) {
    static int asking;
    float w = ImGui::GetContentRegionAvail().x, h = 118;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + w, p.y + h * G}, tone(0xFFFFFF, 0.06f));
    line(p, 14, 21, kindNames[(int)j.kind], 18);
    bool racing = j.kind == Kind::Race && j.stage != Running;
    if (!racing) {
        std::string time = clock(j.left);
        write({p.x + w - 14 * G - measure(time.c_str(), 18).x, p.y + 21 * G}, time.c_str(), 18, tone(j.left < 30 ? 0xFF6B6B : 0xFFFFFF));
    }
    line(p, 14, 48, entryText(j, j.stage), 14);
    line(p, 14, 70, j.kind == Kind::Repo ? "Pays $" + std::to_string(payNow(j)) + " for the car as it is now" : "Pays " + payText(j), 12, 0xA8A8A8);
    int count = stagesOf(j.kind);
    for (int i = 0; i < count; i++) {
        float step = 44 * G, x = p.x + 14 * G + i * (step + 4 * G);
        ImGui::GetWindowDrawList()->AddRectFilled({x, p.y + 94 * G}, {x + step, p.y + 98 * G}, tone(i <= j.stage ? 0xFFFFFF : 0x707070), 2 * G);
    }
    ImGui::SetCursorScreenPos({p.x + w - 124 * G, p.y + 80 * G});
    if (gameButton(asking == j.id ? "Sure?" : "Give up", {110 * G, 28 * G}, 0x707070, 0x4D4D4D, 14)) {
        if (asking == j.id) act("quit " + std::to_string(j.id)), asking = 0;
        else asking = j.id;
    }
    ImGui::SetCursorScreenPos({p.x, p.y + (h + 6) * G});
    ImGui::Dummy({1, 0});
}

static void offerRow(const Offer& o, bool busy) {
    ImGui::PushID(o.id);
    float w = ImGui::GetContentRegionAvail().x, h = 76;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + w, p.y + h * G}, tone(0xFFFFFF, 0.04f));
    line(p, 14, 18, kindNames[(int)o.kind], 16);
    line(p, 14, 40, about(o), 13, 0xDDDDDD);
    line(p, 14, 60, contacts[(int)o.kind].name, 12, 0xA8A8A8);
    line(p, 150, 60, payText(o), 12, 0x7BD66B);
    line(p, 270, 60, std::to_string(o.xp) + " XP", 12, 0xA8A8A8);
    if (!busy) {
        ImGui::SetCursorScreenPos({p.x + w - 94 * G, p.y + 8 * G});
        if (gameButton("Take", {80 * G, 28 * G}, 0x278218, 0x3BB727, 14)) act("take " + std::to_string(o.id));
        ImGui::SetCursorScreenPos({p.x + w - 94 * G, p.y + 41 * G});
        if (gameButton("Skip", {80 * G, 28 * G}, 0x707070, 0x4D4D4D, 14)) act("skip " + std::to_string(o.id));
    }
    ImGui::SetCursorScreenPos({p.x, p.y + (h + 5) * G});
    ImGui::Dummy({1, 0});
    ImGui::PopID();
}

static void jobsPage(const View& v) {
    if (!v.ready) return hintText("Jobs start when the host has this menu and the world has loaded.");
    if (v.board.active()) current(v.board.job);
    for (auto& o : v.board.offers) offerRow(o, v.board.active());
    if (v.board.offers.empty() && !v.board.active()) hintText("Nothing right now. New jobs come in by text message.");
    else if (v.board.active()) hintText("Finish or give up this job before you take another.");
}

static void cell(ImVec2 p, float right, const std::string& text, unsigned rgb = 0xFFFFFF) { write({p.x + right * G - measure(text.c_str(), 14).x, p.y + 17 * G}, text.c_str(), 14, tone(rgb)); }

static void recordPage(const Board& b) {
    float w = ImGui::GetContentRegionAvail().x / G;
    ImVec2 p = gameRow("Job");
    cell(p, w - 130, "Done", 0xA8A8A8), cell(p, w - 14, "Failed", 0xA8A8A8);
    ImGui::Dummy({1, 34 * G});
    for (int k = 0; k < kinds; k++) {
        p = gameRow(kindNames[k]);
        cell(p, w - 130, std::to_string(b.done[k])), cell(p, w - 14, std::to_string(b.missed[k]));
        ImGui::Dummy({1, 30 * G});
    }
    ImGui::Dummy({1, 8 * G});
    p = gameRow("Track");
    cell(p, w - 130, "Limit", 0xA8A8A8), cell(p, w - 14, "Best time", 0xA8A8A8);
    ImGui::Dummy({1, 34 * G});
    for (size_t i = 0; i < tracks.size(); i++) {
        p = gameRow(tracks[i].name);
        int best = i < b.best.size() ? b.best[i] : 0;
        cell(p, w - 130, clock(float(int(tracks[i].length / 10.5f) + 12))), cell(p, w - 14, best ? clock((float)best) : "None");
        ImGui::Dummy({1, 30 * G});
    }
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

void list(const View& v, float shown) {
    static const char* tabs[] = {"Jobs", "Record"};
    static int tab;
    float w = 640, h = 500;
    gamePanel("jobs", "Jobs", w, h, shown);
    gameTabs(tabs, 2, tab);
    gameContent(tabs[tab], w - 40, h - 80 - 64);
    if (tab == 0) jobsPage(v);
    else recordPage(v.board);
    endGameContent();
    ImGui::SetCursorScreenPos(inside(w - 134, h - 50));
    if (gameButton("Close", {114 * G, 34 * G}, 0x707070, 0x4D4D4D, 15)) close();
    endGamePanel();
    hotkey();
}

void raceMark(const Mark& m) {
    ImDrawList* d = ImGui::GetBackgroundDrawList();
    ImVec2 screen = ImGui::GetIO().DisplaySize, p{m.x * screen.x, m.y * screen.y};
    std::string away = std::to_string((int)m.distance) + " m";
    auto centred = [&](const std::string& text, float y, float px) {
        ImVec2 at{p.x - measure(text.c_str(), px).x / 2, y};
        d->AddText(semi, em(px), {at.x + G, at.y + G}, IM_COL32(0, 0, 0, 180), text.c_str());
        d->AddText(semi, em(px), at, IM_COL32(255, 255, 255, 255), text.c_str());
    };
    centred(m.text, p.y - 40 * G, 20);
    d->AddCircleFilled(p, 5 * G, IM_COL32(0, 0, 0, 150));
    d->AddCircleFilled(p, 3.5f * G, IM_COL32(255, 255, 255, 255));
    centred(away, p.y + 9 * G, 13);
}

static bool reserved(int vk) {
    static const std::string letters = "WASDEQRFGHJMTVXZIBN";
    if (vk < 7 || vk == VK_ESCAPE || vk == VK_TAB || vk == VK_SPACE || vk == VK_RETURN || (vk >= VK_SHIFT && vk <= VK_MENU)) return true;
    if ((vk >= '0' && vk <= '9') || (vk >= VK_LEFT && vk <= VK_DOWN) || (vk >= VK_LSHIFT && vk <= VK_RMENU) || vk == VK_OEM_3) return true;
    return vk < 128 && letters.find((char)vk) != std::string::npos;
}

static void pickKey() {
    static bool waiting, down[256];
    bool fresh = !waiting;
    ImVec2 p = gameRow("Open the jobs list");
    float w = ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorScreenPos({p.x + w - 130 * G, p.y + 4 * G});
    std::string label = waiting ? "Press a key" : keyName(options.key);
    if (gameButton(label.c_str(), {120 * G, 26 * G}, waiting ? 0x278218 : 0x707070, waiting ? 0x3BB727 : 0x4D4D4D, 14)) waiting = !waiting;
    ImGui::SetCursorScreenPos({p.x, p.y + 34 * G});
    ImGui::Dummy({1, 0});
    if (!waiting || !hook::focused()) return;
    for (int vk = 7; vk < 256; vk++) {
        bool now = GetAsyncKeyState(vk) & 0x8000, edge = now && !down[vk] && !fresh;
        down[vk] = now;
        if (!edge) continue;
        waiting = false;
        if (!reserved(vk)) options.key = vk;
    }
}

void optionRows() {
    pickKey();
    bool on = options.enabled, all = options.friends;
    if (gameTick("Side jobs", on)) options.enabled = on;
    if (gameTick("Friends can take and drop jobs", all)) options.friends = all;
    hintText("Only the host's choice counts. Pay is shared between everyone who has this menu.");
}
}
