#include "work_lines.hpp"
#include "hud_line.hpp"
#include "hook.hpp"
#include "robbery.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>

namespace robbery {
using namespace ui;

static std::string keyName(int vk) {
    if (vk >= 'A' && vk <= 'Z') return std::string(1, (char)vk);
    char name[32] = "?";
    GetKeyNameTextA(MapVirtualKeyA(vk, MAPVK_VK_TO_VSC) << 16, name, sizeof name);
    return name;
}

static void middle(ImDrawList* d, ImVec2 at, const std::string& text, float px, unsigned rgb) {
    ImVec2 size = measure(text.c_str(), px);
    d->AddText(semi, em(px), {at.x - size.x / 2, at.y - size.y / 2}, tone(rgb), text.c_str());
}

static void bar(ImDrawList* d, ImVec2 p, float w, float h, float part, unsigned rgb) {
    d->AddRectFilled(p, {p.x + w, p.y + h}, tone(0xFFFFFF, 0.16f));
    d->AddRectFilled(p, {p.x + w * std::clamp(part, 0.f, 1.f), p.y + h}, tone(rgb));
}

static void showPrompt(const Prompt& p) {
    if (p.text.empty() || nativePrompt) return;
    if (p.verb.empty()) return prompt("robbery prompt", "", "", p.text, p.held, 80, 0xBCBCBC);
    prompt("robbery prompt", p.verb == "lock" ? "" : "Hold", "E", p.text, p.held);
}

void hud(const Hud& s, const Prompt& p) {
    showPrompt(p);
    if (s.title.empty()) return;
    std::string line = s.title + (s.line.empty() ? "" : ": " + s.line) + (s.called ? ", police called" : s.alarm < 0 ? "" : ", alarm in " + std::to_string((int)std::ceil(s.alarm)) + " s");
    if (hudline::want("robbery", line)) return;
    Slot box = slot("robbery", ui::Place::Top, {measure(line.c_str(), 16.6f).x + 40 * G, 25 * G}, 50);
    if (!box) return;
    hudText(hudShade(box, 0.34f), {box.at.x + box.size.x / 2, box.at.y + box.size.y / 2}, line, 16.6f, 0xFF6161, 0.5f);
    endHudBox();
}

static bool struck() {
    static bool armed = true;
    bool down = hook::focused() && (GetAsyncKeyState(VK_SPACE) & 0x8000);
    bool edge = down && armed;
    armed = !down;
    return edge;
}

static float zoneOf(int pin, int misses) { return std::fmod(1.1f + pin * 2.4f + misses * 1.7f, 6.2831853f); }

void lockGame(const View& v, float shown) {
    static float angle, rest;
    static int seenPin = -1, seenMiss = -1;
    float dt = ImGui::GetIO().DeltaTime, w = 420, h = 430;
    gamePanel("lock", "Lock", w, h, shown, Look::Red);
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImVec2 centre = inside(w / 2, 212);
    float speed = 2.1f + 0.45f * v.pin, half = 0.36f - 0.035f * v.pin, zone = zoneOf(v.pin, v.misses), reach = 104 * G;
    if (seenPin != v.pin || seenMiss != v.misses) seenPin = v.pin, seenMiss = v.misses, rest = 0;
    if (v.lock) angle = std::fmod(angle + speed * dt * (v.pin % 2 ? 1 : -1) + 6.2831853f, 6.2831853f);
    rest = std::max(0.f, rest - dt);
    d->AddCircleFilled(centre, reach, tone(0x1A1A1A, shown), 64);
    d->AddCircle(centre, reach, tone(0x707070, shown), 64, 2 * G);
    d->PathArcTo(centre, reach - 10 * G, zone - half, zone + half, 24);
    d->PathStroke(tone(0x3BB727, shown), 0, 12 * G);
    ImVec2 way{std::cos(angle), std::sin(angle)};
    d->AddLine({centre.x + way.x * 18 * G, centre.y + way.y * 18 * G}, {centre.x + way.x * (reach - 4 * G), centre.y + way.y * (reach - 4 * G)}, tone(0xFFFFFF, shown), 3 * G);
    d->AddCircleFilled(centre, 14 * G, tone(0x4D4D4D, shown), 32);
    for (int i = 0; i < pins; i++) {
        ImVec2 at = inside(w / 2 - (pins - 1) * 13 + i * 26, 344);
        d->AddCircleFilled(at, 7 * G, tone(i < v.pin ? 0x3BB727 : 0x4D4D4D, shown), 24);
    }
    middle(d, inside(w / 2, 374), v.lock ? "Press Space when the pointer is in the green" : "Listening", 14, 0xDDDDDD);
    if (v.misses) middle(d, inside(w / 2, 396), v.misses < 3 ? std::to_string(v.misses) + " of 3 mistakes before the alarm" : "The alarm is running", 13, v.misses < 3 ? 0xBCBCBC : 0xFF6161);
    bool hit = struck() || (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(0));
    if (hit && v.lock && rest <= 0 && shown > 0.9f) {
        float off = std::fabs(std::remainder(angle - zone, 6.2831853f));
        send(off <= half + 0.04f ? "pin 0" : "miss 0");
        rest = 1.5f;
    }
    endGamePanel();
}

static float steer() {
    if (!hook::focused()) return 0;
    auto down = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
    return (down('D') || down(VK_RIGHT) ? 1.f : 0.f) - (down('A') || down(VK_LEFT) ? 1.f : 0.f);
}

static void drawPins(ImDrawList* d, const locks::Play& p, float w, float shown) {
    int n = p.steps();
    float wide = 34, gap = 14, left = w / 2 - (n * wide + (n - 1) * gap) / 2, low = 318, high = 120, tall = low - high;
    d->AddRectFilled(inside(left - 26, high - 16), inside(w - left + 26, low + 44), tone(0x1A1A1A, shown), 8 * G);
    for (int i = 0; i < n; i++) {
        float x = left + i * (wide + gap), at = i < p.set ? p.target(i) : i == p.set ? p.lift : 0;
        d->AddRectFilled(inside(x, high), inside(x + wide, low), tone(0x2C2C2C, shown), 3 * G);
        if (i == p.set) {
            float from = low - 30 - (p.target(i) + p.slack()) * (tall - 42), to = low - 30 - (p.target(i) - p.slack()) * (tall - 42);
            d->AddRectFilled(inside(x - 5, from), inside(x + wide + 5, to), tone(0x3BB727, shown * 0.55f), 2 * G);
        }
        float y = low - 30 - at * (tall - 42);
        for (int k = 0; k < 5; k++) {
            float a = high + 4 + (y - 14 - high - 4) * k / 5, b = high + 4 + (y - 14 - high - 4) * (k + 0.5f) / 5, c = high + 4 + (y - 14 - high - 4) * (k + 1) / 5;
            d->AddLine(inside(x + 7, a), inside(x + wide - 7, b), tone(0x7A7A7A, shown), 1.5f * G);
            d->AddLine(inside(x + wide - 7, b), inside(x + 7, c), tone(0x7A7A7A, shown), 1.5f * G);
        }
        d->AddRectFilled(inside(x + 4, y - 14), inside(x + wide - 4, y), tone(i < p.set ? 0x3BB727 : 0xB9975B, shown), 2 * G);
        d->AddRectFilled(inside(x + 4, y + 2), inside(x + wide - 4, y + 28), tone(0xD0B070, shown), 4 * G);
    }
    float tip = left + std::min(p.set, n - 1) * (wide + gap) + wide / 2, y = low + 4 - p.lift * (tall - 42);
    d->AddLine(inside(left - 60, low + 30), inside(tip - 10, low + 22 - p.lift * 60), tone(0xC8CCD0, shown), 5 * G);
    d->AddLine(inside(tip - 10, low + 22 - p.lift * 60), inside(tip, y), tone(0xC8CCD0, shown), 4 * G);
}

static void drawDial(ImDrawList* d, const locks::Play& p, float w, float shown) {
    ImVec2 c = inside(w / 2, 222);
    float big = 104 * G;
    d->AddCircleFilled(c, big + 10 * G, tone(0x1A1A1A, shown), 72);
    d->AddCircleFilled(c, big, tone(0x34383C, shown), 72);
    for (int i = 0; i < 100; i++) {
        float a = (i - p.at) * 0.0628319f - 1.5707963f;
        bool ten = i % 10 == 0;
        ImVec2 way{std::cos(a), std::sin(a)};
        float from = big - (ten ? 16 : i % 5 ? 7 : 11) * G;
        d->AddLine({c.x + way.x * from, c.y + way.y * from}, {c.x + way.x * (big - 3 * G), c.y + way.y * (big - 3 * G)}, tone(0xE0E0E0, shown), (ten ? 2.f : 1.f) * G);
        if (ten) middle(d, {c.x + way.x * (big - 28 * G), c.y + way.y * (big - 28 * G)}, std::to_string(i), 12, 0xDDDDDD);
    }
    d->AddCircleFilled(c, 40 * G, tone(0x4D4D4D, shown), 48);
    d->AddCircleFilled(c, 32 * G, tone(0x5E6266, shown), 48);
    d->AddTriangleFilled({c.x, c.y - big + 2 * G}, {c.x - 8 * G, c.y - big - 14 * G}, {c.x + 8 * G, c.y - big - 14 * G}, tone(0xFF6161, shown));
    bar(d, inside(w / 2 - 90, 344), 180 * G, 8 * G, p.heat(), p.heat() > 0.86f ? 0x3BB727 : 0xBCBCBC);
    for (int i = 0; i < p.steps(); i++) d->AddCircleFilled(inside(w / 2 - (p.steps() - 1) * 13 + i * 26, 368), 7 * G, tone(i < p.set ? 0x3BB727 : 0x4D4D4D, shown), 24);
}

static std::atomic<float> dialled{0};
float dialNow() { return dialled; }

void pickGame(const Job& job, float shown) {
    static locks::Play play;
    static int id = 0;
    static float done;
    float dt = std::min(ImGui::GetIO().DeltaTime, 0.05f), w = 460, h = 470;
    bool dial = job.game == locks::Game::Dial;
    if (id != job.id) id = job.id, done = 0, play = {}, play.game = job.game, play.strong = job.strong, play.seed = (unsigned)(GetTickCount() ^ (job.n * 977u + job.id)) | 1u;
    gamePanel("lock picking", dial ? "Safe" : job.strong ? "Strong lock" : "Lock", w, h, shown, Look::Red);
    ImDrawList* d = ImGui::GetWindowDrawList();
    int before = play.set, wrong = play.misses;
    bool press = struck(), hold = hook::focused() && ((GetAsyncKeyState(VK_SPACE) & 0x8000) || (ImGui::IsWindowHovered() && ImGui::IsMouseDown(0)));
    if (shown > 0.9f && !play.over()) dial ? play.dial(dt, steer(), press) : play.pins(dt, hold);
    if (dial) dialled = play.at;
    dial ? drawDial(d, play, w, shown) : drawPins(d, play, w, shown);
    if (play.set != before) gameSound(1);
    if (play.misses != wrong) gameSound(2);
    std::string help = play.open() ? "It is open" : play.broken() ? dial ? "You lost count" : "The pick snapped" : dial ? worklines::dial(play.heat()) : worklines::pins(hold, play.strong);
    middle(d, inside(w / 2, 396), help, 14, play.broken() ? 0xFF6161 : play.open() ? 0x54E717 : 0xDDDDDD);
    middle(d, inside(w / 2, 418), std::to_string(play.misses) + " of " + std::to_string(locks::mistakes) + " mistakes", 13, play.misses ? 0xFF6161 : 0xBCBCBC);
    ImGui::SetCursorScreenPos(inside(w - 114, h - 42));
    if (ui::press("Leave", {96 * G, 30 * G}, Press::Plain)) gameOver();
    if (play.over() && done >= 0 && (done += dt) > 0.7f) {
        done = -1;
        send(play.open() ? job.verb + " " + std::to_string(job.n) : "botch 0");
        gameOver();
    }
    endGamePanel();
}

static void places(const View& v) {
    if (!v.known) return hintText("Robberies start when the host has this menu and the world has loaded.");
    for (auto& r : v.rows) {
        float w = ImGui::GetContentRegionAvail().x;
        ImVec2 p = gameRow(fit(r.name, 14, w - 40 * G - measure(r.state.c_str(), 13).x).c_str());
        write({p.x + w - 14 * G - measure(r.state.c_str(), 13).x, p.y + 17 * G}, r.state.c_str(), 13, tone(r.good ? 0xDDDDDD : 0xBCBCBC));
        ImGui::Dummy({1, 34 * G});
    }
}

static void money(const View& v) {
    if (v.bags.empty()) return hintText("Money from a big job lands here once you got away. It stays hot for four days.");
    for (auto& b : v.bags) {
        ImGui::PushID(b.id);
        float w = ImGui::GetContentRegionAvail().x, h = 58;
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + w, p.y + h * G}, tone(0xFFFFFF, 0.04f));
        write({p.x + 14 * G, p.y + 20 * G}, (ui::money(b.amount)).c_str(), 18, tone(0x54E717));
        std::string state = b.days ? "Hot for " + std::to_string(b.days) + (b.days == 1 ? " more day" : " more days") : "Safe to spend";
        write({p.x + 14 * G, p.y + 42 * G}, state.c_str(), 13, tone(0xBCBCBC));
        ImGui::SetCursorScreenPos({p.x + w - 194 * G, p.y + 13 * G});
        std::string label = b.days ? "Fence for " + ui::money(b.amount * fencePart / 100) : "Open the bag";
        if (press(label.c_str(), {180 * G, 32 * G}, b.days ? Press::Plain : Press::Main, 14)) send((b.days ? "fence " : "open ") + std::to_string(b.id));
        ImGui::SetCursorScreenPos({p.x, p.y + (h + 5) * G});
        ImGui::Dummy({1, 0});
        ImGui::PopID();
    }
    hintText("The cash goes straight into your wallet.");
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

void panel(const View& v, float shown) {
    static const char* tabs[] = {"Places", "Hot money"};
    static int tab;
    float w = 640, h = 520;
    gamePanel("robberies", "Robberies", w, h, shown, Look::Red);
    gameTabs(tabs, 2, tab);
    gameContent(tabs[tab], w - 40, h - 80 - 64);
    if (tab == 0) places(v);
    else money(v);
    endGameContent();
    ImGui::SetCursorScreenPos(inside(w - 134, h - 50));
    if (press("Close", {114 * G, 34 * G}, Press::Plain)) close();
    endGamePanel();
    hotkey();
}

static bool reserved(int vk) {
    static const std::string letters = "WASDEQRFGHJKMTVXZIBNCLO";
    if (vk < 7 || vk == VK_ESCAPE || vk == VK_TAB || vk == VK_SPACE || vk == VK_RETURN || (vk >= VK_SHIFT && vk <= VK_MENU)) return true;
    if ((vk >= '0' && vk <= '9') || (vk >= VK_LEFT && vk <= VK_DOWN) || (vk >= VK_LSHIFT && vk <= VK_RMENU) || vk == VK_OEM_3) return true;
    return vk < 128 && letters.find((char)vk) != std::string::npos;
}

static void pickKey() {
    static bool waiting, down[256];
    bool fresh = !waiting;
    ImVec2 p = gameRow("Open the list of robberies");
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
    bool a = options.tills, b = options.breaks, c = options.heists;
    if (gameTick("Shops can be robbed", a)) options.tills = a;
    if (gameTick("Closed shops can be broken into", b)) options.breaks = b;
    if (gameTick("Heists", c)) options.heists = c;
    hintText("Only the host's choice counts. The list shows every place and your hot money.");
}
}
