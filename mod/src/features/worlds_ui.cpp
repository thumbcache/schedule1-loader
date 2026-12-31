#include "worlds.hpp"
#include "game.hpp"
#include "moves.hpp"
#include "servers.hpp"
#include "style.hpp"
#include "imgui_internal.h"
#include <algorithm>
#include <atomic>

namespace worlds {
using namespace ui;
static std::atomic<bool> stepping{false};

void back() { stepping = true; }

struct Amount { float value; const char* name; };
template <size_t N> static bool amountRow(const char* label, const Amount (&list)[N], float& value) {
    std::vector<std::string> names;
    int at = -1;
    for (size_t i = 0; i < N; i++) {
        names.push_back(list[i].name);
        if (list[i].value == value) at = (int)i;
    }
    if (at < 0) names.push_back(money(value)), at = (int)N;
    if (!gameDropdown(label, names, at) || at >= (int)N) return false;
    value = list[at].value;
    return true;
}

static bool ruleRows(Setup& s) {
    static const Amount speeds[] = {{0.5f, "0.5x"}, {1, "1x"}, {2, "2x"}, {4, "4x"}};
    static const Amount spends[] = {{0.5f, "Half"}, {0.75f, "Less"}, {1, "Normal"}, {1.5f, "More"}, {2, "Double"}};
    bool changed = gameDropdown("Police", {"Quiet", "Normal", "Strict"}, s.police);
    changed |= amountRow("Time speed", speeds, s.time);
    changed |= amountRow("Customer spending", spends, s.spending);
    static const Amount fines[] = {{0, "Off"}, {0.5f, "Half"}, {1, "Normal"}, {2, "Double"}, {4, "Four times"}};
    changed |= amountRow("Fines for drinking in public", fines, s.fines);
    int arrest = (int)s.arrest, death = (int)s.death;
    if (gameDropdown("When you are arrested", {"Normal", "Lose what you carry", "Lose everything on you"}, arrest)) s.arrest = (rules::Arrest)arrest, changed = true;
    if (gameDropdown("When you die", {"Normal", "Respawn", "Respawn, lose what you carry"}, death)) s.death = (rules::Death)death, changed = true;
    changed |= gameTick("Players can hurt each other", s.hurt);
    return changed;
}

static void startRows(Setup& s, const std::vector<std::string>& outfits) {
    static const Amount cash[] = {{0, "None"}, {500, "$500"}, {1000, "$1,000"}, {5000, "$5,000"}, {10000, "$10,000"}, {50000, "$50,000"}};
    static const Amount bank[] = {{0, "None"}, {1000, "$1,000"}, {10000, "$10,000"}, {50000, "$50,000"}, {100000, "$100,000"}, {250000, "$250,000"}, {1000000, "$1,000,000"}};
    amountRow("Cash", cash, s.cash);
    amountRow("Bank balance", bank, s.bank);
    std::vector<std::string> names(ranks().begin(), ranks().end());
    gameDropdown("Rank", names, s.rank);
    names.clear();
    for (auto& e : estates()) names.push_back(e.name);
    gameDropdown("Property", names, s.estate);
    names.clear();
    for (auto& k : kits()) names.push_back(k.name);
    gameDropdown("Items", names, s.kit);
    if (outfits.empty()) return;
    names = {"None"};
    names.insert(names.end(), outfits.begin(), outfits.end());
    int at = 0;
    for (int i = 1; i < (int)names.size(); i++)
        if (names[i] == s.outfit) at = i;
    if (gameDropdown("Outfit", names, at)) s.outfit = at ? names[at] : "";
}

static bool runCell(const Preset& p, bool on, float width) {
    ImGui::PushID(p.name.c_str());
    ImVec2 at = ImGui::GetCursorScreenPos(), size{width, 50 * G};
    bool pressed = ImGui::InvisibleButton("##run", size);
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImVec2 end{at.x + size.x, at.y + size.y};
    d->AddRectFilled(at, end, on ? tone(0x278218) : tone(0xFFFFFF, 0.04f), 4 * G);
    if (ImGui::IsItemHovered() && !on) d->AddRectFilled(at, end, tone(0, 0.39f), 4 * G);
    write({at.x + 12 * G, at.y + 17 * G}, p.name.c_str(), 14, tone(0xFFFFFF));
    write({at.x + 12 * G, at.y + 35 * G}, p.about.empty() ? "Your preset" : p.about.c_str(), 12, tone(on ? 0xFFFFFF : 0xA8A8A8));
    ImGui::PopID();
    return pressed;
}

struct Draft {
    int opened = 0, tab = 0;
    Setup setup;
    std::string run = "Normal";
    char name[25] = {};
};
static Draft draft;

static void runRows(const View& v) {
    float half = (ImGui::GetContentRegionAvail().x - 8 * G) / 2;
    int i = 0;
    for (auto* list : {&runs(), &v.mine})
        for (auto& p : *list) {
            if (i++ % 2) ImGui::SameLine(0, 8 * G);
            if (!runCell(p, draft.run == p.name, half)) continue;
            draft.setup = p.setup;
            draft.run = p.name;
            snprintf(draft.name, sizeof draft.name, "%s", list == &v.mine ? p.name.c_str() : "");
        }
}

static bool deleteButton() {
    static double asked = -10;
    bool sure = ImGui::GetTime() - asked < 3;
    if (!gameButton(sure ? "Sure?" : "Delete", {70 * G, 30 * G}, 0xD13628, 0x9F2E2E, 12, 1, semiItalic)) return false;
    asked = sure ? -10 : ImGui::GetTime();
    return sure;
}

static void presetTools(const View& v) {
    ImGui::SetCursorScreenPos(inside(20, 394));
    gameInput("##preset", "Name for your preset...", draft.name, sizeof draft.name, 200);
    std::string typed = clean(draft.name, 24);
    bool known = findPreset(v.mine, typed) >= 0, saved = findPreset(v.mine, draft.run) >= 0;
    ImGui::SetCursorScreenPos(inside(228, 394));
    if (gameButton(known ? "Update" : "Save", {70 * G, 30 * G}, 0x707070, 0x4D4D4D, 14)) {
        savePreset(typed, draft.setup);
        if (!typed.empty() && findPreset(runs(), typed) < 0) draft.run = typed;
    }
    if (!saved) return;
    bool other = typed != draft.run && !known;
    if (other) {
        ImGui::SetCursorScreenPos(inside(306, 394));
        if (gameButton("Rename", {70 * G, 30 * G}, 0x707070, 0x4D4D4D, 14) && !typed.empty() && findPreset(runs(), typed) < 0) rename(draft.run, typed), draft.run = typed;
    }
    ImGui::SetCursorScreenPos(inside(other ? 384 : 306, 394));
    if (deleteButton()) removeSaved(draft.run), draft.run.clear(), draft.name[0] = 0;
}

static void content(const View& v) {
    static const char* tabs[] = {"Run", "Start", "Rules"};
    gameTabs(tabs, 3, draft.tab);
    ImGui::PushID(draft.tab);
    gameContent("setup", 760, 300);
    if (draft.tab == 0) runRows(v);
    else if (draft.tab == 1) {
        startRows(draft.setup, v.outfits);
        hintText("You get these once, a few seconds after you can move.");
    } else {
        ruleRows(draft.setup);
        hintText("You can change these later, in Settings under Mods.");
    }
    endGameContent();
    ImGui::PopID();
}

static std::string summary(const View& v) {
    if (!v.note.empty()) return v.note;
    const std::vector<Preset>* lists[] = {&runs(), &v.mine};
    for (auto* list : lists)
        if (int i = findPreset(*list, draft.run); i >= 0) return draft.run + ((*list)[i].setup == draft.setup ? "" : ", changed");
    return "Your own mix";
}

static void screen(const View& v, float t) {
    if (draft.opened != v.opened) {
        draft = {};
        draft.opened = v.opened, draft.setup = v.setup;
    }
    if (stepping.exchange(false)) {
        if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup)) ImGui::ClosePopupToLevel(0, true);
        else cancel();
    }
    G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    std::string heading = "New world: " + (v.name.empty() ? "Slot " + std::to_string(v.slot + 1) : v.name);
    if (gamePanel("worlds", heading.c_str(), 800, 450, t)) {
        ImGui::BeginDisabled(!v.open);
        ImGui::SetCursorScreenPos(inside(680, 17));
        if (gameButton("Back", {100 * G, 26 * G}, 0x707070, 0x4D4D4D, 14)) cancel();
        content(v);
        presetTools(v);
        ImGui::SetCursorScreenPos(inside(580, 389));
        if (gameButton("Create World", {200 * G, 40 * G}, 0x278218, 0x3BB727, 18)) create(draft.setup);
        write(inside(20, 436), summary(v).c_str(), 12, tone(0xA8A8A8));
        ImGui::EndDisabled();
    }
    endGamePanel();
}

void draw() {
    static float t;
    if (!open() && t == 0) return;
    View v = view();
    t += ((v.open ? 1.f : 0.f) - t) * std::min(1.f, ImGui::GetIO().DeltaTime * 13);
    if (!v.open && t < 0.01f) t = 0;
    if (t > 0) screen(v, t);
}

void settings() {
    View v = view();
    if (!v.playing) {
        if (gameTick("Choose rules and a start when a new world is made", v.asks)) setAsks(v.asks);
        hintText("Open a world to change its rules.");
        return;
    }
    if (!v.host) {
        ImGui::BeginDisabled();
        if (v.shared) ruleRows(v.setup);
        ImGui::EndDisabled();
        moves::drawRules();
        hintText(v.shared ? "The host decides these rules." : "This world has the normal rules. Only the host can change them.");
        return;
    }
    if (ruleRows(v.setup)) change(v.setup);
    moves::drawRules();
    hintText(v.known ? "These rules belong to this world only." : "This world has the normal rules until you change something here.");
    if (v.waiting & (PartItem - 1)) hintText("Part of your start is still on its way.");
    if (v.waiting >= PartItem) hintText("Some starting items wait until there is room in your inventory.");
}
}
