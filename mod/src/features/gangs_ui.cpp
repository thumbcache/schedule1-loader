#include "hud_line.hpp"
#include "camera_options.hpp"
#include "gangs.hpp"
#include "hook.hpp"
#include "style.hpp"
#include <algorithm>

namespace gangs {
using namespace ui;

static constexpr unsigned faint = 0xBCBCBC, mine = 0x54E717, warm = 0xE5882A;

static void line(ImVec2 p, float x, float y, const std::string& text, float px, unsigned rgb = 0xFFFFFF) { write({p.x + x * G, p.y + y * G}, text.c_str(), px, tone(rgb)); }
static void right(ImVec2 p, float x, float y, const std::string& text, float px, unsigned rgb = 0xFFFFFF) { line({p.x - measure(text.c_str(), px).x, p.y}, x, y, text, px, rgb); }
static unsigned colourOf(int side) { return side < 0 ? faint : side == 0 ? mine : crewList[side - 1].colour; }

static void bar(ImVec2 at, float w, float h, const Hold& hold) {
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(at, {at.x + w, at.y + h}, tone(0xFFFFFF, 0.10f));
    float x = at.x;
    for (int i = 0; i < sides; i++) {
        float part = w * hold.share[i] / most;
        if (part >= 1) d->AddRectFilled({x, at.y}, {x + part, at.y + h}, tone(colourOf(i)));
        x += part;
    }
}

static ImVec2 box(float h, float strength) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + w, p.y + h * G}, tone(0xFFFFFF, strength));
    return p;
}
static void below(ImVec2 p, float h) {
    ImGui::SetCursorScreenPos({p.x, p.y + h * G});
    ImGui::Dummy({1, 0});
}

static void incidentRow(const View& v, const Incident& i) {
    ImVec2 p = box(52, 0.08f);
    float w = ImGui::GetContentRegionAvail().x / G;
    ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + 4 * G, p.y + 52 * G}, tone(crewList[i.gang].colour));
    line(p, 16, 17, fit(about(v.board, i), 14, (w - 110) * G), 14);
    line(p, 16, 37, i.kind == Kind::Takeover ? "Go there and beat them, and the street is yours" : i.kind == Kind::Challenge ? "Go there and hold it, or your grip slips" : "Beat them and your dealer gets it back", 12, faint);
    right(p, w - 14, 17, i.busy ? "Now" : std::to_string(i.hours) + (i.hours == 1 ? " hour" : " hours"), 14, i.busy || i.hours < 3 ? 0xFF6161 : warm);
    below(p, 57);
}

static void streetRow(const View& v, int s) {
    const Hold& h = v.board.holds[s];
    ImVec2 p = box(46, s == v.here ? 0.10f : 0.04f);
    float w = ImGui::GetContentRegionAvail().x / G;
    line(p, 14, 15, streets[s].name, 15);
    std::string under = s == v.here ? "You are here" : "";
    if (h.owner == 0 && h.pot >= potLeast) under = ui::money((int)h.pot) + " to pick up";
    if (h.stolen) under = "They took " + ui::money((int)h.pot);
    if (under.empty() && h.owner == 0) under = ui::money(payOf(s)) + " a day";
    line(p, 14, 34, under, 12, h.stolen ? 0xFF6161 : h.owner == 0 ? mine : faint);
    line(p, 200, 15, owned(v.board, s), 14, colourOf(h.owner));
    bar({p.x + 200 * G, p.y + 29 * G}, (w - 290) * G, 7 * G, h);
    if (v.host && !v.waiting && canTake(v.board, v.open, s)) {
        ImGui::PushID(s);
        ImGui::SetCursorScreenPos({p.x + (w - 186) * G, p.y + 4 * G});
        if (press("Take over", {92 * G, 21 * G}, Press::Main, 12)) act("take " + std::to_string(s));
        ImGui::PopID();
    }
    right(p, w - 14, 15, std::to_string((int)(h.share[0] + 0.5f)) + "%", 14);
    right(p, w - 14, 34, "yours", 12, faint);
    below(p, 50);
}

static void streetsPage(const View& v) {
    if (!v.ready) return hintText("The streets show up when the host has this menu and the world has loaded.");
    if (!v.board.begun) return hintText("Quiet for now. Gangs move in after day 5, once you are a Hoodlum.");
    if (v.host && v.waiting) hintText("Paused while somebody in your game does not have this menu.");
    for (auto& i : v.board.incidents) incidentRow(v, i);
    for (int r = 0; r < regionCount; r++) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        line(p, 4, 16, regionNames[r], 14, faint);
        if (!v.open[r]) line(p, 110, 16, "Not open to you yet", 12, 0x707070);
        below(p, 30);
        for (int s = 0; v.open[r] && s < (int)streets.size(); s++)
            if (streets[s].region == r) streetRow(v, s);
    }
}

static const char* moodOf(const Gang& g) {
    if (g.peace > 0) return "At peace with you";
    return g.heat >= 60 ? "Out for you" : g.heat >= hostileHeat ? "Angry" : "Keeping an eye on you";
}

static void gangRow(const View& v, int i) {
    static int asking = -1;
    static double askedAt;
    const Crew& c = crewList[i];
    const Gang& g = v.board.gangs[i];
    ImGui::PushID(i);
    ImVec2 p = box(84, 0.04f);
    float w = ImGui::GetContentRegionAvail().x / G;
    int held = heldBy(v.board, i + 1), price = priceOfPeace(v.board, i);
    ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + 4 * G, p.y + 84 * G}, tone(c.colour));
    line(p, 16, 18, c.name, 17);
    line(p, 16, 42, moodOf(g), 13, g.peace > 0 ? mine : g.heat >= hostileHeat ? 0xFF6161 : 0xDDDDDD);
    line(p, 16, 64, std::to_string(held) + (held == 1 ? " street" : " streets") + ", from " + streets[c.home].name, 12, faint);
    if (g.peace > 0) right(p, w - 14, 42, std::to_string(g.peace) + " hours left", 13, faint);
    else if (v.host) {
        bool sure = asking == i && ImGui::GetTime() - askedAt < 3, can = v.cash >= price;
        std::string label = sure ? "Pay?" : "Peace " + ui::money(price);
        ImGui::SetCursorScreenPos({p.x + (w - 134) * G, p.y + 18 * G});
        if (press(label.c_str(), {120 * G, 30 * G}, can ? Press::Main : Press::Off, 14)) {
            if (sure) act("peace " + std::to_string(i) + " " + std::to_string(price)), asking = -1;
            else asking = i, askedAt = ImGui::GetTime();
        }
        right(p, w - 14, 64, can ? "Two days, cash" : "Not enough cash", 12, faint);
    }
    below(p, 89);
    ImGui::PopID();
}

static void gangsPage(const View& v) {
    if (!v.ready || !v.board.begun) return hintText("Nothing to tell yet.");
    for (int i = 0; i < crews; i++) gangRow(v, i);
    hintText("Dealing on a gang's street makes them angry. Angry gangs hit first. They calm down when left alone.");
    hintText("Deals alone win a street that nobody holds. Use Take over in the Streets list to fight a gang for theirs: you need 15% there, or a street of yours next to it.");
    ImVec2 p = gameRow("Fights won and lost");
    right(p, ImGui::GetContentRegionAvail().x / G - 14, 17, std::to_string(v.board.won) + " / " + std::to_string(v.board.lost), 14);
    ImGui::Dummy({1, 30 * G});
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
    static const char* tabs[] = {"Streets", "Gangs"};
    static int tab;
    float w = 660, h = 560;
    gamePanel("gangs", "Streets", w, h, shown, Look::Red);
    gameTabs(tabs, 2, tab);
    gameContent(tabs[tab], w - 40, h - 80 - 64);
    if (tab == 0) streetsPage(v);
    else gangsPage(v);
    endGameContent();
    std::string total = "You hold " + std::to_string(heldBy(v.board, 0)) + ", worth " + ui::money(dailyPay(v.board)) + " a day";
    ImVec2 p = inside(20, h - 34);
    write(p, fit(total, 13, (w - 170) * G).c_str(), 13, tone(faint));
    ImGui::SetCursorScreenPos(inside(w - 134, h - 50));
    if (press("Close", {114 * G, 34 * G}, Press::Plain)) close();
    endGamePanel();
    hotkey();
}

static void crewLine(const char* id, const std::string& line, int rank) {
    if (hudline::want(id, line)) return;
    Slot s = slot(id, ui::Place::Top, {measure(line.c_str(), 16.6f).x + 40 * G, 25 * G}, rank);
    if (!s) return;
    hudText(hudShade(s, 0.34f), {s.at.x + s.size.x / 2, s.at.y + s.size.y / 2}, line, 16.6f, 0xFF6161, 0.5f);
    endHudBox();
}

void battleBar(const Battle& b) {
    crewLine("battle", std::string("Street fight, ") + streets[b.street].name + ": " + std::to_string(b.standing) + " of " + std::to_string(b.total) + " left", 45);
}

void scareBar(const Scare& s) {
    bool ask = s.kind == 1;
    std::string price = ui::money(s.value);
    crewLine("scare", ask ? "Hold-up: they want " + price : std::string(crewList[s.gang].name) + (s.value ? " are after you on foot" : " are chasing your car"), 48);
    if (ask) prompt("hold-up", "Hold", "E", "Hand over " + price, s.held, 82);
}

void optionRows() {
    static const std::vector<std::string> rates = {"Rare", "Normal", "Often"};
    bool on = options.on, map = options.map;
    int rate = options.rate;
    if (gameTick("Gang wars", on)) options.on = on;
    if (gameDropdown("Trouble", rates, rate)) options.rate = std::clamp(rate, 0, 2);
    bool holdups = options.holdups, chases = options.chases;
    if (gameTick("Hold-ups on the street", holdups)) options.holdups = holdups;
    if (gameTick("Car chases", chases)) options.chases = chases;
    if (gameTick("Show who holds a street on the map", map)) options.map = map;
    camera::keyRow("Open the streets list", options.key);
    hintText("Gangs hold streets, rob dealers and fight over territory. They leave new worlds alone until day 5 and the rank Hoodlum. The host decides.");
}
}
