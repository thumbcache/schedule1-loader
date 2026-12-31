#include "gunplay.hpp"
#include "ballistics.hpp"
#include "game.hpp"
#include "style.hpp"
#include "servers.hpp"
#include "common.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>

namespace gunplay {
Options opt;

static std::mutex lock;
static std::map<std::string, GunProfile> profiles = {
    {"m1911", {false, 1.9f, 0.45f, 0.65f, 0.05f, 5, 0.22f, 1, 1}},
    {"goldenm1911", {false, 1.7f, 0.4f, 0.7f, 0.045f, 4.5f, 0.22f, 1, 1}},
    {"revolver", {false, 3.2f, 0.6f, 0.6f, 0.07f, 9, 0.4f, 1.1f, 1.1f}},
    {"pumpshotgun", {false, 4.4f, 0.9f, 0.55f, 0.11f, 7, 0.65f, 1.3f, 0.7f}},
};
static std::map<std::string, feel::V> tweaks;
static View wanted;
static Mark markKind;
static DWORD markAt, wantedAt;
static int demoMode;

void setProfile(const std::string& itemId, const GunProfile& profile) {
    std::lock_guard g(lock);
    profiles[itemId] = profile;
}

GunProfile profileOf(const std::string& itemId) {
    std::lock_guard g(lock);
    auto it = profiles.find(itemId);
    return it == profiles.end() ? GunProfile{} : it->second;
}

feel::V tweakOf(const std::string& itemId) {
    std::lock_guard g(lock);
    auto it = tweaks.find(itemId);
    return it == tweaks.end() ? feel::V{} : it->second;
}

void show(const View& view) {
    std::lock_guard g(lock);
    wanted = view;
    wantedAt = GetTickCount();
}

void mark(Mark kind) {
    std::lock_guard g(lock);
    DWORD t = GetTickCount();
    if (markAt && t - markAt < 120 && kind < markKind) return;
    markKind = kind;
    markAt = t ? t : 1;
}

static std::filesystem::path file() { return gameDir() + L"leet-gunplay.ini"; }

template <class F> static void entries(F&& each) {
    each("on", opt.on), each("strength", opt.strength), each("recoil", opt.recoil), each("sway", opt.sway), each("bob", opt.bob);
    each("aim_zoom", opt.zoom), each("shake", opt.shake), each("hit_markers", opt.marks);
    each("crosshair_style", opt.crossStyle), each("crosshair_size", opt.crossSize);
    each("automatic", opt.automatic), each("hip_fire", opt.hip), each("inspect_key", opt.inspect);
    each("flip_recoil_up", opt.flipUp), each("flip_recoil_side", opt.flipSide), each("bullet_drop", opt.drop);
}

void loadOptions() {
    std::ifstream f(file());
    std::map<std::string, std::string> found;
    for (std::string line; std::getline(f, line);)
        if (auto eq = line.find('='); eq != std::string::npos) found[line.substr(0, eq)] = line.substr(eq + 1);
    entries([&](const char* key, auto& value) {
        if (auto it = found.find(key); it != found.end()) value = (std::decay_t<decltype(value.load())>)std::atof(it->second.c_str());
    });
    opt.strength = std::clamp(opt.strength.load(), 0.f, 2.f), opt.recoil = std::clamp(opt.recoil.load(), 0.f, 2.f);
    opt.sway = std::clamp(opt.sway.load(), 0.f, 2.f), opt.bob = std::clamp(opt.bob.load(), 0.f, 2.f);
    opt.zoom = std::clamp(opt.zoom.load(), 0.f, 35.f), opt.shake = std::clamp(opt.shake.load(), 0.f, 2.f);
    opt.crossStyle = std::clamp(opt.crossStyle.load(), (int)CrossDot, (int)CrossOff);
    opt.crossSize = std::clamp(opt.crossSize.load(), 0.5f, 2.f);
    std::lock_guard g(lock);
    for (auto& [key, value] : found) {
        if (key.rfind("sight.", 0)) continue;
        feel::V v;
        std::istringstream(value) >> v.x >> v.y >> v.z;
        tweaks[key.substr(6)] = v;
    }
}

void saveOptions() {
    std::lock_guard g(lock);
    std::ofstream f(file());
    entries([&](const char* key, auto& value) { f << key << '=' << value.load() << '\n'; });
    for (auto& [id, v] : tweaks) f << "sight." << id << '=' << v.x << ' ' << v.y << ' ' << v.z << '\n';
}

static void stroke(ImDrawList* d, ImVec2 a, ImVec2 b, float thick, unsigned color, float alpha) {
    d->AddLine(a, b, IM_COL32(0, 0, 0, int(130 * alpha)), thick + 2);
    d->AddLine(a, b, IM_COL32(color >> 16 & 255, color >> 8 & 255, color & 255, int(255 * alpha)), thick);
}

static void block(ImDrawList* d, ImVec2 a, ImVec2 b, float alpha) {
    d->AddRectFilled({a.x - 1, a.y - 1}, {b.x + 1, b.y + 1}, IM_COL32(0, 0, 0, int(150 * alpha)));
    d->AddRectFilled(a, b, IM_COL32(255, 255, 255, int(255 * alpha)));
}

struct Reticle {
    float gap = 0, alpha = 0;
};

static void drawCross(ImDrawList* d, Reticle& r, const View& v, int style, ImVec2 c, float unit, float dt, float height) {
    if (!v.cross || style >= CrossGame) {
        r = {};
        return;
    }
    r.gap = feel::toward(r.gap, std::min(feel::gapOf(v.spread, game::status().verticalFov, height), height * 0.3f), 30, dt);
    r.alpha = feel::toward(r.alpha, 0.9f * v.fade, 16, dt);
    if (r.alpha < 0.02f) return;
    if (style == CrossDot) {
        float radius = std::max(1.5f, 2.2f * unit);
        if (r.gap > radius * 3) d->AddCircle(c, r.gap, IM_COL32(255, 255, 255, int(90 * r.alpha)), 0, std::max(1.f, unit));
        d->AddCircleFilled(c, radius + 1, IM_COL32(0, 0, 0, int(150 * r.alpha)));
        d->AddCircleFilled(c, radius, IM_COL32(255, 255, 255, int(255 * r.alpha)));
        return;
    }
    float half = std::max(1.f, std::round(unit)), length = std::max(3.f, std::round(5 * unit)), gap = std::round(std::max(3 * unit, r.gap));
    for (float side : {-1.f, 1.f}) {
        float from = side * gap, to = side * (gap + length);
        block(d, {c.x + std::min(from, to), c.y - half}, {c.x + std::max(from, to), c.y + half}, r.alpha);
        block(d, {c.x - half, c.y + std::min(from, to)}, {c.x + half, c.y + std::max(from, to)}, r.alpha);
    }
}

static void drawMark(ImDrawList* d, Mark kind, float age, ImVec2 c, float scale) {
    static const float lasts[] = {0.24f, 0.32f, 0.5f};
    static const unsigned colors[] = {0xFFFFFF, 0xFFC23D, 0xD13628};
    if (age >= lasts[kind]) return;
    float t = age / lasts[kind], alpha = 1 - feel::smooth((t - 0.45f) / 0.55f), open = 1 + 0.35f * (1 - feel::smooth(t * 4));
    float from = (kind == MarkKill ? 7 : 6) * scale * open, to = from + (kind == MarkKill ? 11 : kind == MarkHead ? 9 : 7) * scale;
    for (auto [x, y] : {ImVec2{1, 1}, ImVec2{-1, 1}, ImVec2{1, -1}, ImVec2{-1, -1}})
        stroke(d, {c.x + x * from, c.y + y * from}, {c.x + x * to, c.y + y * to}, std::max(1.5f, (kind == MarkKill ? 2.6f : 2) * scale), colors[kind], alpha);
}

static std::string keyName(int vk) {
    char name[32] = "";
    if (vk) GetKeyNameTextA(MapVirtualKeyA(vk, MAPVK_VK_TO_VSC) << 16, name, sizeof name);
    return vk ? *name ? name : "Key " + std::to_string(vk) : "None";
}

static bool keyRow(const char* label, std::atomic<int>& key) {
    using ui::G;
    static bool waiting;
    ImGui::PushID(label);
    ImVec2 p = ui::gameRow(label);
    ImGui::SetCursorScreenPos({p.x + ImGui::GetContentRegionAvail().x - 130 * G, p.y + 4 * G});
    std::string text = waiting ? "Press a key" : keyName(key);
    if (ui::gameButton(text.c_str(), {120 * G, 26 * G}, 0x707070, 0x4D4D4D, 14)) waiting = !waiting;
    ImGui::SetCursorScreenPos({p.x, p.y + 34 * G});
    ImGui::Dummy({1, 0});
    ImGui::PopID();
    if (!waiting) return false;
    if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) waiting = false;
    for (int vk = 8; vk < 0xDF; vk++) {
        bool usable = vk == VK_BACK || vk == VK_TAB || (vk >= VK_SPACE && vk != VK_LWIN && vk != VK_RWIN && (vk < VK_LSHIFT || vk > VK_RMENU));
        if (!usable || !(GetAsyncKeyState(vk) & 0x8000)) continue;
        key = vk == VK_BACK ? 0 : vk;
        waiting = false;
        return true;
    }
    return false;
}

void drawSettings() {
    static bool dirty;
    auto tick = [&](const char* label, std::atomic<bool>& value) {
        bool on = value;
        if (ui::gameTick(label, on)) value = on, dirty = true;
    };
    auto slide = [&](const char* label, std::atomic<float>& value, float most, const char* fmt) { dirty |= ui::gameSlider(label, value, 0, most, fmt); };
    tick("Gun feel", opt.on);
    if (opt.on) {
        slide("Overall strength", opt.strength, 2, "%.2f");
        slide("Recoil", opt.recoil, 2, "%.2f");
        slide("Weapon sway", opt.sway, 2, "%.2f");
        slide("Walk bob", opt.bob, 2, "%.2f");
        slide("Camera shake", opt.shake, 2, "%.2f");
        slide("Aim zoom", opt.zoom, 35, "%.0f\xC2\xB0");
        tick("Hip fire", opt.hip);
        tick("Bullets drop over distance", opt.drop);
        tick("Automatic fire", opt.automatic);
        int style = opt.crossStyle;
        if (ui::gameDropdown("Crosshair", {"Dot", "Small cross", "Game's own", "Off"}, style)) opt.crossStyle = style, dirty = true;
        if (style < CrossGame) dirty |= ui::gameSlider("Crosshair size", opt.crossSize, 0.5f, 2, "%.2f");
        tick("Hit markers", opt.marks);
        dirty |= keyRow("Inspect weapon", opt.inspect);
    }
    if (dirty && !ImGui::IsMouseDown(0)) saveOptions(), dirty = false;
}

static void demoSheet(ImDrawList* d, ImVec2 screen) {
    static const float heights[] = {720, 1080, 2160};
    static const View states[] = {{true, 1, 0.4f}, {true, 1, 1.5f}, {true, 1, 3}, {true, 0.5f, 0.2f}};
    static const char* names[] = {"rest", "moving", "firing", "aiming", "720p", "1080p", "4K"};
    d->AddRectFilled({0, 0}, screen, IM_COL32(96, 104, 112, 255));
    d->AddRectFilled({screen.x / 2, 0}, screen, IM_COL32(200, 205, 210, 255));
    for (int x = 0; x < 4; x++) d->AddText({240 + x * 420.f, 40}, IM_COL32_WHITE, names[x]);
    for (int y = 0; y < 6; y++) {
        d->AddText({30, 130 + y * 160.f}, IM_COL32_WHITE, names[4 + y / 2]);
        for (int x = 0; x < 4; x++) {
            Reticle r;
            drawCross(d, r, states[x], y % 2 ? CrossSmall : CrossDot, {260 + x * 420.f, 140 + y * 160.f}, servers::uiScale(heights[y / 2]) * opt.crossSize, 10, heights[y / 2]);
        }
    }
}

static void demoPanel() {
    using ui::G;
    G = 1.5f;
    if (ui::gamePanel("gunplay", "Settings", 700, 560, 1)) {
        static const char* tabs[] = {"Guns"};
        static int tab;
        ui::gameTabs(tabs, 1, tab);
        ui::gameContent("guns", 660, 460);
        drawSettings();
        ui::endGameContent();
    }
    ui::endGamePanel();
}

void drawView() {
    View v;
    Mark kind;
    DWORD at;
    {
        std::lock_guard g(lock);
        v = wanted, kind = markKind, at = markAt;
        if (GetTickCount() - wantedAt > 250) v = {};
    }
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* d = ImGui::GetBackgroundDrawList();
    ImVec2 c{std::floor(io.DisplaySize.x / 2), std::floor(io.DisplaySize.y / 2)};
    float scale = std::max(io.DisplaySize.y / 1080, 0.6f);
    if (demoMode == 2) {
        for (int i = 0; i < 3; i++) drawMark(d, (Mark)i, 0.09f, {c.x + (i - 1) * 260 * scale, c.y - 220 * scale}, scale);
    }
    ImVec2 middle{io.DisplaySize.x / 2, io.DisplaySize.y / 2};
    static Reticle reticle;
    drawCross(d, reticle, v, opt.crossStyle, middle, servers::uiScale(io.DisplaySize.y) * opt.crossSize, io.DeltaTime, io.DisplaySize.y);
    if (opt.on && opt.marks && at) drawMark(d, kind, (GetTickCount() - at) / 1000.f, c, scale);
    if (demoMode == 1) demoPanel();
    if (demoMode == 3) demoSheet(d, io.DisplaySize);
}

bool demoOpen() { return demoMode == 1; }
void closeDemo() { demoMode = 0; }

void demoView() {
    static bool asked;
    static DWORD start;
    if (!asked) {
        asked = true;
        start = GetTickCount();
        char text[16] = "";
        GetEnvironmentVariableA("LEET_GUNPLAY", text, sizeof text);
        demoMode = !strcmp(text, "settings") ? 1 : !strcmp(text, "markers") ? 2 : !strcmp(text, "crosshair") ? 3 : 0;
    }
    if (demoMode != 2) return;
    DWORD beat = (GetTickCount() - start) / 640;
    View v;
    v.cross = true, v.spread = 0.3f + beat % 3 * 1.2f;
    show(v);
    static DWORD last;
    if (beat != last) last = beat, mark((Mark)(beat % 3));
}
}
