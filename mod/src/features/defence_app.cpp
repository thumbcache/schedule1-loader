#include "defence.hpp"
#include "defence_view.hpp"
#include "il2cpp.hpp"
#include "market.hpp"
#include "servers.hpp"
#include "style.hpp"
#include <algorithm>
#include <mutex>

namespace defence {
static std::mutex guard;
static Screen now;
static il::Held icon;
static void *button, *homeSeen;
static bool demoOn;

struct Banner { std::string line; bool shown = false; float x = 0, y = 0, away = 0; };
static Banner& banner = *new Banner;

Screen screen() {
    std::lock_guard g(guard);
    return now;
}
static void set(const Screen& s) {
    std::lock_guard g(guard);
    now = s;
}
void appClose() {
    std::lock_guard g(guard);
    now.open = false;
}
void setBanner(const std::string& line, bool shown, float x, float y, float away) {
    std::lock_guard g(guard);
    banner = {line, shown, x, y, away};
}

static Object* phoneOf(const char* name) { return il::singleton(il::cls("ScheduleOne.UI.Phone", name)); }

static bool fit(Object* home, const Frame& f, Screen& s) {
    market::Screen m;
    if (!market::measure(home, f, m)) return false;
    s.known = true, s.x0 = m.x0, s.y0 = m.y0, s.x1 = m.x1, s.y1 = m.y1;
    return true;
}

void appTick(const Frame& f) {
    static float wait;
    Object *home = phoneOf("HomeScreen"), *phone = phoneOf("Phone");
    if (!home || !phone) return;
    if ((wait += f.dt) > 1.3f && !il::alive(icon.object) && il::nativePtr(home) != homeSeen) wait = 0, homeSeen = il::nativePtr(home), button = market::makeIcon(home, "defence/icon.png", "Security", icon);
    bool up = il::value(il::call(phone, "get_IsOpen"), false);
    Screen s = screen();
    if (button && market::iconPressed(button) && up) s = {true}, fit(home, f, s), set(s);
    else if (s.open && !up) appClose();
    else if (s.open && fit(home, f, s)) {
        std::lock_guard g(guard);
        if (now.open) now = s;
    }
}

void appLeave() {
    appClose();
    if (il::alive(icon.object)) il::callStatic(il::cls("UnityEngine", "Object"), "Destroy", {icon.object}, "Object");
    if (button) market::forgetIcon(button);
    icon.set(nullptr), button = homeSeen = nullptr;
}

static constexpr unsigned back = 0x282828, card = 0x202020, faint = 0xA0A0A0, green = 0x2DA23A, greenLit = 0x3F7946, grey = 0x525252, greyLit = 0x434343, red = 0xFF6161, good = 0x54E717, violet = 0x8A82E5;
static int page, watched;
static std::string chosen, sure, watching;
static double sureAt;
static char crewText[32];
static bool crewRead;

static void line(ImVec2 p, float x, float y, const std::string& text, float px, unsigned rgb = 0xFFFFFF) { ui::write({p.x + x * ui::G, p.y + y * ui::G}, text.c_str(), px, ui::tone(rgb)); }

static ImVec2 panel(float height) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + w, p.y + height * ui::G}, ui::tone(card), 10 * ui::G);
    return p;
}
static void after(ImVec2 p, float height) {
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy({ImGui::GetContentRegionAvail().x, height * ui::G});
}
static bool press(const char* id, const std::string& label, ImVec2 at, float w, bool main, bool can = true) {
    ImGui::SetCursorScreenPos(at);
    ImGui::PushID(id);
    unsigned plain = main && can ? green : grey, lit = main && can ? greenLit : can ? greyLit : grey;
    bool hit = ui::gameButton(label.c_str(), {w * ui::G, 30 * ui::G}, plain, lit, 13, can ? 1.f : 0.5f);
    ImGui::PopID();
    return hit && can;
}
static bool confirmed(const char* id, const std::string& key, const std::string& label, ImVec2 at, float w, bool main, bool can = true) {
    bool asking = sure == key && ImGui::GetTime() - sureAt < 3;
    if (!press(id, asking ? "Confirm" : label, at, w, main, can)) return false;
    if (asking) return sure.clear(), true;
    sure = key, sureAt = ImGui::GetTime();
    return false;
}

static void tabs(ImVec2 a, float w) {
    static const char* names[] = {"Places", "Cameras", "Crew"};
    for (int i = 0; i < 3; i++) {
        float wide = (w - 28 * ui::G) / 3;
        ImVec2 at{a.x + 14 * ui::G + i * wide, a.y + 56 * ui::G}, size = ui::measure(names[i], 14);
        ImGui::SetCursorScreenPos(at);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##tab", {wide, 34 * ui::G})) page = i;
        ImGui::PopID();
        ui::write({at.x + (wide - size.x) / 2, at.y + 16 * ui::G}, names[i], 14, ui::tone(page == i ? 0xFFFFFF : faint));
        if (page == i) ImGui::GetWindowDrawList()->AddRectFilled({at.x + wide * 0.2f, at.y + 31 * ui::G}, {at.x + wide * 0.8f, at.y + 33 * ui::G}, ui::tone(0xFFFFFF));
    }
}

static void homeRow(const Seen& h) {
    float w = ImGui::GetContentRegionAvail().x / ui::G;
    ImVec2 p = panel(66);
    line(p, 12, 17, ui::fit(h.name, 15, (w - 100) * ui::G), 15);
    bool weak = h.odds == "Easy target";
    line(p, 12, 36, h.odds, 12, weak ? red : good);
    std::string extra = h.guards ? std::to_string(h.guards - h.down) + (h.guards - h.down == 1 ? " guard" : " guards") : "No guards";
    line(p, 12, 53, extra + (h.safehouse ? ", safehouse" : ""), 11, faint);
    if (press(h.code.c_str(), "Open", {p.x + (w - 80) * ui::G, p.y + 18 * ui::G}, 70, false)) chosen = h.code;
    after(p, 66);
}

static void gearRow(const Seen& h, int g, float balance) {
    static const char* words[gears] = {"alarm", "door", "guard", "camera", "training"};
    bool there[gears] = {h.alarm, h.door, h.guards >= guardsMost, h.camera, h.grade >= gradeMost}, guard = g == (int)Gear::Guard, training = g == (int)Gear::Training;
    Site site;
    site.grade = h.grade;
    float price = priceOf(site, (Gear)g);
    float w = ImGui::GetContentRegionAvail().x / ui::G;
    ImVec2 p = panel(70);
    std::string name = offers[g].name;
    if (guard) name += "s: " + std::to_string(h.guards) + " of " + std::to_string(guardsMost);
    if (training) name += ": " + std::to_string(h.grade) + " of " + std::to_string(gradeMost);
    line(p, 12, 17, name, 14);
    line(p, 12, 42, ui::fit(guard ? aboutGuards(h.grade) : training ? aboutTraining(h.grade) : offers[g].about, 11, (w - 24) * ui::G), 11, faint);
    if (g == (int)Gear::Guard && h.guards && confirmed("fire", "fire" + h.code, "Let one go", {p.x + (w - 188) * ui::G, p.y + 4 * ui::G}, 92, false)) ask("fire " + h.code);
    if (there[g]) ui::hudText(ImGui::GetWindowDrawList(), {p.x + (w - 12) * ui::G, p.y + 17 * ui::G}, guard ? "Full" : training ? "Highest" : "Installed", 12, good, 1);
    else if (confirmed(words[g], words[g] + h.code, ui::money(price), {p.x + (w - 92) * ui::G, p.y + 4 * ui::G}, 80, true, balance >= price && h.doors > 0)) ask(std::string("buy ") + words[g] + " " + h.code);
    if (g == (int)Gear::Guard && h.down) line(p, 12, 58, std::to_string(h.down) + " hurt, back tomorrow", 11, red);
    after(p, 70);
}

static void shelfRow(const View& v) {
    float w = ImGui::GetContentRegionAvail().x / ui::G;
    ImVec2 p = panel(84);
    line(p, 12, 17, "Wall shelf", 14);
    if (v.shelf.empty()) line(p, 12, 36, "Stand next to a wall shelf in here to change it.", 11, faint);
    else {
        line(p, 12, 36, v.wall ? "Guns and tools on it hang on the wall." : v.trophyShelf ? "Shows the trophies you won." : "The shelf next to you.", 11, faint);
        if (press("wall", v.wall ? "Normal shelf" : "Weapon wall", {p.x + 12 * ui::G, p.y + 48 * ui::G}, (w - 34) / 2, false)) ask("wall " + v.shelf);
        if (press("trophy", v.trophyShelf ? "Normal shelf" : "Trophy shelf", {p.x + (22 + (w - 34) / 2) * ui::G, p.y + 48 * ui::G}, (w - 34) / 2, false)) ask("trophy " + v.shelf);
    }
    after(p, 84);
}

static void homePage(const Seen& h, const View& v) {
    float w = ImGui::GetContentRegionAvail().x / ui::G;
    ImVec2 p = panel(72);
    line(p, 12, 17, ui::fit(h.name, 15, (w - 100) * ui::G), 15);
    line(p, 12, 36, h.odds, 12, h.odds == "Easy target" ? red : good);
    line(p, 12, 55, "Product on racks: " + ui::money(h.stock), 11, faint);
    if (press("back", "All places", {p.x + (w - 92) * ui::G, p.y + 8 * ui::G}, 82, false)) chosen.clear();
    after(p, 72);
    for (Gear g : {Gear::Alarm, Gear::Door, Gear::Guard, Gear::Training, Gear::Camera}) gearRow(h, (int)g, v.balance);
    p = panel(48);
    line(p, 12, 24, h.safehouse ? "This is a safehouse" : "Use as a safehouse", 14);
    if (press("house", h.safehouse ? "Undo" : "Use", {p.x + (w - 80) * ui::G, p.y + 9 * ui::G}, 70, !h.safehouse)) ask("house " + h.code);
    after(p, 48);
    if (h.safehouse) shelfRow(v);
}

static void placesPage(const View& v) {
    for (auto& h : v.homes)
        if (h.code == chosen) return homePage(h, v);
    chosen.clear();
    if (v.homes.empty()) line(ImGui::GetCursorScreenPos(), 6, 16, "You do not own a property yet", 13, faint);
    for (auto& h : v.homes) homeRow(h);
}

static void camerasPage(const View& v) {
    float g = ui::G, w = ImGui::GetContentRegionAvail().x / g;
    std::vector<const Seen*> all;
    for (auto& h : v.homes)
        if (h.camera) all.push_back(&h);
    if (all.empty()) return line(ImGui::GetCursorScreenPos(), 6, 16, "No cameras yet. Buy one under Places.", 13, faint);
    auto it = std::find_if(all.begin(), all.end(), [](auto* h) { return h->code == watching; });
    const Seen& h = it == all.end() ? *all[0] : **it;
    if (watching != h.code) watching = h.code, watched = 0;
    ImVec2 p = panel(w * viewHigh / viewWide + 44);
    ImVec2 a{p.x + 6 * g, p.y + 6 * g}, b{p.x + (w - 6) * g, p.y + (6 + (w - 12) * viewHigh / viewWide) * g};
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImTextureID picture = cameraPicture();
    d->AddRectFilled(a, b, ui::tone(0x000000));
    if (picture) d->AddImage(picture, a, b, {0, 1}, {1, 0});
    else line(a, 12, 20, "No signal", 13, faint);
    std::string title = h.name + ", door " + std::to_string(watched + 1);
    line(p, 12, (b.y - p.y) / g + 20, ui::fit(title, 13, (w - 110) * g), 13);
    if (h.doors > 1 && press("next", "Next door", {p.x + (w - 92) * g, b.y + 5 * g}, 84, false)) watched = (watched + 1) % h.doors;
    after(p, w * viewHigh / viewWide + 44);
    for (auto* other : all) {
        if (other->code == h.code) continue;
        ImVec2 q = panel(46);
        line(q, 12, 23, ui::fit(other->name, 14, (w - 100) * g), 14);
        if (press(other->code.c_str(), "Watch", {q.x + (w - 80) * g, q.y + 8 * g}, 70, false)) watching = other->code, watched = 0;
        after(q, 46);
    }
}

static void namePanel(const View& v) {
    float g = ui::G, w = ImGui::GetContentRegionAvail().x / g;
    ImVec2 p = panel(v.host ? 128 : 48);
    line(p, 12, 22, v.crew.empty() ? "No crew name yet" : ui::fit(v.crew, 17, (w - 24) * g), 17, v.crew.empty() ? faint : palette[v.colour]);
    if (v.host) {
        if (!crewRead) crewRead = true, snprintf(crewText, sizeof crewText, "%s", v.crew.c_str());
        ImGui::SetCursorScreenPos({p.x + 12 * g, p.y + 42 * g});
        ImGui::PushFont(ui::semi, ui::em(13) / ui::S);
        ui::gameInput("##crew", "Crew name", crewText, sizeof crewText, w - 106);
        ImGui::PopFont();
        if (press("name", "Save", {p.x + (w - 82) * g, p.y + 42 * g}, 70, true)) ask(std::string("crew ") + crewText);
        for (int i = 0; i < colours; i++) {
            ImVec2 at{p.x + (24 + i * (w - 48) / (colours - 1)) * g, p.y + 102 * g};
            ImGui::SetCursorScreenPos({at.x - 12 * g, at.y - 12 * g});
            ImGui::PushID(i);
            if (ImGui::InvisibleButton("##colour", {24 * g, 24 * g})) ask("colour " + std::to_string(i));
            ImGui::PopID();
            if (i == v.colour) ImGui::GetWindowDrawList()->AddCircleFilled(at, 12 * g, ui::tone(0xFFFFFF), 32);
            ImGui::GetWindowDrawList()->AddCircleFilled(at, 10 * g, ui::tone(palette[i]), 32);
        }
    }
    after(p, v.host ? 128 : 48);
}

static void crewPage(const View& v) {
    namePanel(v);
    float w = ImGui::GetContentRegionAvail().x / ui::G, tall = 40 + 18.f * std::max<size_t>(1, v.members.size());
    ImVec2 p = panel(tall);
    line(p, 12, 17, "In the lobby", 14);
    if (v.members.empty()) line(p, 12, 40, "Nobody else with this mod", 12, faint);
    for (size_t i = 0; i < v.members.size(); i++) line(p, 12, 40 + 18.f * i, ui::fit(v.members[i], 12, (w - 24) * ui::G), 12, faint);
    after(p, tall);
    tall = 40 + 18.f * std::max<size_t>(1, v.homes.size());
    p = panel(tall);
    line(p, 12, 17, "Shared territory", 14);
    if (v.homes.empty()) line(p, 12, 40, "None yet", 12, faint);
    for (size_t i = 0; i < v.homes.size(); i++) {
        float y = 40 + 18.f * i;
        ImGui::GetWindowDrawList()->AddCircleFilled({p.x + 17 * ui::G, p.y + y * ui::G}, 4 * ui::G, ui::tone(palette[v.colour]), 20);
        line(p, 28, y, ui::fit(v.homes[i].name + (v.homes[i].safehouse ? ", safehouse" : ""), 12, (w - 40) * ui::G), 12, faint);
    }
    after(p, tall);
    tall = 40 + 34.f * v.trophies.size();
    p = panel(tall);
    line(p, 12, 17, "Raids held: " + std::to_string(v.held) + ", lost: " + std::to_string(v.robbed), 14);
    for (size_t i = 0; i < v.trophies.size(); i++) {
        line(p, 12, 42 + 34.f * i, v.trophies[i].name, 13, v.trophies[i].won ? 0xF0C75E : faint);
        line(p, 12, 57 + 34.f * i, v.trophies[i].how, 11, faint);
    }
    after(p, tall);
}

static void app(const Screen& s, const View& v) {
    ImGuiIO& io = ImGui::GetIO();
    ImVec2 a{(io.DisplaySize.x - 390 * ui::G) / 2, (io.DisplaySize.y - 760 * ui::G) / 2}, b{a.x + 390 * ui::G, a.y + 760 * ui::G};
    if (s.known) a = {s.x0, io.DisplaySize.y - s.y1}, b = {s.x1, io.DisplaySize.y - s.y0}, ui::G = (b.x - a.x) / 390;
    float g = ui::G, w = b.x - a.x, h = b.y - a.y;
    ImGui::SetNextWindowPos(a);
    ImGui::SetNextWindowSize({w, h});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 5 * g);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 7 * g});
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6 * g);
    ImGui::Begin("##security", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground);
    ImGui::GetWindowDrawList()->AddRectFilled(a, b, ui::tone(back));
    ui::hudText(ImGui::GetWindowDrawList(), {(a.x + b.x) / 2, a.y + 30 * g}, "Security", 21, violet, 0.5f);
    std::string money = ui::money(v.balance);
    ui::write({b.x - 16 * g - ui::measure(money.c_str(), 14).x, a.y + 30 * g}, money.c_str(), 14, ui::tone(0x19BEF0));
    tabs(a, w);
    ImGui::SetCursorScreenPos({a.x + 12 * g, a.y + 100 * g});
    ImGui::BeginChild("rows", {w - 24 * g, h - 172 * g}, 0, ImGuiWindowFlags_NoBackground);
    page == 0 ? placesPage(v) : page == 1 ? camerasPage(v) : crewPage(v);
    ImGui::EndChild();
    std::string foot = !v.ready ? "Closed right now" : v.raid ? "Raid on " + v.raidName : v.note;
    ui::write({a.x + 16 * g, b.y - 54 * g}, ui::fit(foot, 12, w - 32 * g).c_str(), 12, ui::tone(v.raid || !v.good || !v.ready ? red : faint));
    ImGui::SetCursorScreenPos({a.x + w / 2 - 50 * g, b.y - 38 * g});
    if (ui::gameButton("Back", {100 * g, 26 * g}, grey, greyLit, 13)) appClose();
    ImGui::End();
    ImGui::PopStyleVar(5);
}

static View example(const std::string& way) {
    View v;
    v.ready = v.host = true, v.balance = 18400, v.crew = "East Side", v.colour = 5, v.held = 6, v.robbed = 1, v.members = {"Friend one", "Friend two"};
    Site barn{"barn", true, true, true, true, 2, 1}, docks{"dockswarehouse", false, false, false, false, 0, 0};
    v.homes = {{"barn", "Barn", odds(barn), "", true, true, true, true, 2, 1, 2, 12650, 12, 2}, {"dockswarehouse", "Docks Warehouse", odds(docks), "", false, false, false, false, 0, 0, 2, 4100, 220}};
    State s;
    s.held = 6, s.streak = 3;
    v.trophies = trophies(s);
    v.shelf = std::string(32, 'a'), v.shelfSite = "Barn", v.wall = true;
    v.raid = way == "raid", v.raidName = "Barn";
    return v;
}

static const View* sampled() {
    static bool asked;
    static View sample;
    if (!asked) {
        asked = true;
        char way[16] = "";
        GetEnvironmentVariableA("LEET_DEFENCE", way, sizeof way);
        demoOn = *way;
        sample = example(way);
        if (std::string(way) == "raid") setBanner("Raid on Barn   1:32", true, 0.62f, 0.44f, 86);
        else if (demoOn) set({true});
    }
    return demoOn ? &sample : nullptr;
}

void bannerDraw() {
    sampled();
    Banner b;
    {
        std::lock_guard g(guard);
        b = banner;
    }
    if (b.line.empty() || screen().open) return;
    float g = ui::G;
    std::string text = ui::fit(b.line, 18, 520 * g);
    if (ui::Slot s = ui::slot("raid", ui::Place::Top, {ui::measure(text.c_str(), 18).x + 40 * g, 40 * g}, 55)) {
        ui::hudText(ui::hudBox(s), {s.at.x + s.size.x / 2, s.at.y + s.size.y / 2}, text, 18, red, 0.5f);
        ui::endHudBox();
    }
    if (!b.shown) return;
    ImVec2 wide = ImGui::GetIO().DisplaySize, at{b.x * wide.x, b.y * wide.y};
    std::string away = std::to_string((int)b.away) + " m";
    float half = ui::measure(away.c_str(), 14).x / 2 + 20 * g;
    if (!ui::clear({at.x - half, at.y - 8 * g}, {half * 2, 34 * g})) return;
    ImDrawList* d = ImGui::GetBackgroundDrawList();
    ui::shade(d, {at.x - half, at.y - 6 * g}, {at.x + half, at.y + 32 * g}, 0.5f, 20);
    d->AddCircleFilled(at, 6 * g, ui::tone(0x000000, 0.6f), 24);
    d->AddCircleFilled(at, 4 * g, ui::tone(red), 24);
    ui::hudText(d, {at.x, at.y + 18 * g}, away, 14, 0xFFFFFF, 0.5f);
}

void appDraw() {
    const View* sample = sampled();
    Screen s = screen();
    if (!s.open) return lookAt("", 0), void(crewRead = false);
    auto live = view();
    app(s, sample ? *sample : *live);
    lookAt(page == 1 ? watching : "", watched);
}
}
