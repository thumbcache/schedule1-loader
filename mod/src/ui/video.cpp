#include "style.hpp"
#include "game.hpp"
#include "look.hpp"
#include "quality.hpp"
#include "servers.hpp"
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>

namespace ui {
static void subTabs(const char* const* names, int count, int& value, float width) {
    ImVec2 start = ImGui::GetCursorScreenPos();
    ImDrawList* d = ImGui::GetWindowDrawList();
    float step = std::min(105.f, (width - 15) / count);
    for (int i = 0; i < count; i++) {
        ImVec2 p{start.x + (10 + i * step) * G, start.y + 8 * G}, e{p.x + (step - 5) * G, p.y + 25 * G};
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##t", {e.x - p.x, e.y - p.y})) value = i;
        ImGui::PopID();
        d->AddRectFilled(p, e, value == i ? tone(0x707070) : tone(0, ImGui::IsItemHovered() ? 0.47f : 0.25f), 5 * G);
        write({p.x + (e.x - p.x - measure(names[i], 12.5f).x) / 2, (p.y + e.y) / 2}, names[i], 12.5f, tone(0xFFFFFF, value == i ? 1 : 0.75f));
    }
    ImGui::SetCursorScreenPos({start.x, start.y + 38 * G});
}

static void customPack() { cfg.pack = (int)game::packNames.size() - 1; }

static void effect(const char* label, ToggleId id, std::function<bool()> more = {}) {
    bool on = cfg.t[id].on;
    if (gameTick(label, on)) cfg.t[id].on = on, customPack();
    if (on && more && more()) customPack();
}

static void setDetail(int id, float value) {
    if (cfg.preset == PresetOff)
        for (auto& l : cfg.level) l = 0;
    cfg.level[id] = value;
    cfg.preset = PresetCustom;
}

static void detail(int id) {
    const quality::Option& o = quality::option(id);
    float now = cfg.preset == PresetOff ? 0 : cfg.level[id].load();
    std::vector<std::string> names{"Game setting"};
    int chosen = now > 0 ? -1 : 0;
    for (auto& c : o.choices) {
        if (std::fabs(c.value - now) < 0.01f) chosen = (int)names.size();
        names.push_back(c.name);
    }
    if (chosen < 0) {
        char text[24];
        snprintf(text, sizeof text, "%.2f", now);
        chosen = (int)names.size();
        names.push_back(text);
    }
    if (gameDropdown(o.name, names, chosen, 170) && chosen <= (int)o.choices.size()) setDetail(id, chosen ? o.choices[chosen - 1].value : 0);
    ImGui::SetCursorScreenPos({ImGui::GetCursorScreenPos().x, ImGui::GetCursorScreenPos().y - 8 * G});
    hintText(o.hint);
}

static void shaderQuality() {
    int chosen = cfg.shaderQuality;
    std::vector<std::string> names(std::begin(look::qualityNames), std::end(look::qualityNames));
    if (gameDropdown("Shader quality", names, chosen, 170)) cfg.shaderQuality = chosen;
}

static void shadersTab() {
    shaderQuality();
    for (int i = 0; i < (int)game::packNames.size(); i++) {
        ImGui::PushID(i);
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x, h = 35 * G;
        if (ImGui::InvisibleButton("##p", {w, h})) game::usePack(i);
        bool chosen = cfg.pack == i;
        ImDrawList* d = ImGui::GetWindowDrawList();
        d->AddRectFilled(p, {p.x + w, p.y + h}, chosen ? tone(0x707070) : ImGui::IsItemHovered() ? tone(0, 0.39f) : tone(0xFFFFFF, 0.03f));
        write({p.x + 14 * G, p.y + h / 2}, game::packNames[i], 14, tone(0xFFFFFF));
        write({p.x + 130 * G, p.y + h / 2}, look::packAbout[i], 12, tone(chosen ? 0xFFFFFF : 0xA0A0A0));
        ImGui::PopID();
    }
}

static void lightingTab() {
    effect("Bounced light", Bounce, [] { return gameSlider("Strength", cfg.bounce, 0, 2, "%.2f"); });
    effect("Contact shadows", Contact, [] { return gameSlider("Strength", cfg.contact, 0, 1, "%.2f"); });
    effect("Ambient shadows", Occlusion, [] { return gameSlider("Strength", cfg.occlusion, 0.5f, 4, "%.1fx"); });
    effect("Light shafts", LightShafts, [] { return gameSlider("Lamp strength", cfg.shafts, 0.5f, 6, "%.1fx"); });
    effect("Lamp glow", LampGlow, [] { return gameSlider("Strength", cfg.lampGlow, 0, 2, "%.2f"); });
    effect("Haze", Haze, [] { return gameSlider("Thickness", cfg.haze, 0, 2, "%.2f"); });
    effect("Reflections", Reflections);
    for (int id : {DetailReflection, DetailPixelLights, DetailLightCount, DetailLampRange}) detail(id);
}

static void pictureTab() {
    effect("Color", Grade, [] {
        bool c = gameSlider("Night visibility", cfg.night, 0, 1, "%.2f");
        c |= gameSlider("Filmic", cfg.filmic, 0, 1, "%.2f");
        c |= gameSlider("Brightness", cfg.exposure, 0.6f, 1.6f, "%.2f");
        c |= gameSlider("Contrast", cfg.contrast, 0.7f, 1.8f, "%.2f");
        c |= gameSlider("Saturation", cfg.saturation, 0, 2, "%.2f");
        return c | gameSlider("Warmth", cfg.warmth, -0.25f, 0.25f, "%.2f");
    });
    effect("Color by time of day", TimeGrade);
    effect("Eye adaptation", AutoExposure);
    effect("Bloom", Bloom, [] { return gameSlider("Strength", cfg.bloom, 0, 1.5f, "%.2f"); });
    effect("Sharpen", Sharpen, [] { return gameSlider("Strength", cfg.sharpen, 0, 1, "%.2f"); });
    effect("Smooth edges", SmoothEdges);
    effect("Distance blur", FarBlur, [] { return gameSlider("Strength", cfg.farBlur, 0, 1.5f, "%.2f"); });
    effect("Vignette", Vignette, [] { return gameSlider("Strength", cfg.vignette, 0, 1, "%.2f"); });
    effect("Film grain", Grain, [] { return gameSlider("Strength", cfg.grain, 0, 1, "%.2f"); });
    effect("Lens fringes", Aberration, [] { return gameSlider("Strength", cfg.aberration, 0, 1, "%.2f"); });
}

static void costLines() {
    static const char* names[] = {"Smooth edges", "Bloom and eye adaptation", "Bounced light and contact shadows", "Lamp glow", "Haze and distance blur", "Color, sharpen, grain"};
    float total = 0;
    for (int i = 0; i < glass::CostCount; i++) total += glass::cost(i);
    auto line = [](const char* label, float ms, unsigned color) {
        char text[32];
        snprintf(text, sizeof text, "%.2f ms", ms);
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        write({p.x + 10 * G, p.y + 11 * G}, label, 13, tone(color));
        write({p.x + w - 10 * G - measure(text, 13).x, p.y + 11 * G}, text, 13, tone(color));
        ImGui::Dummy({1, 22 * G});
    };
    line("Shader time per frame on your card", total, 0xFFFFFF);
    for (int i = 0; i < glass::CostCount; i++) line(names[i], glass::cost(i), 0xA0A0A0);
}

static void performanceTab() {
    int chosen = cfg.preset;
    std::vector<std::string> names(quality::presetNames.begin(), quality::presetNames.end());
    if (gameDropdown("Quality preset", names, chosen, 170)) quality::usePreset(chosen);
    hintText(quality::presetAbout[std::clamp(cfg.preset.load(), 0, (int)PresetCustom)]);
    shaderQuality();
    for (int id : {DetailScale, DetailEdges, DetailMsaa}) detail(id);
    costLines();
}

void videoContent(float width, float height) {
    static int tab;
    static const char* tabs[] = {"Performance", "Shaders", "Lighting", "Shadows", "Textures", "World", "Picture"};
    subTabs(tabs, 7, tab, width);
    ImGui::PushID(tab);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10 * G, 4 * G});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {5 * G, 5 * G});
    ImGui::BeginChild("body", {width * G, (height - 38) * G}, ImGuiChildFlags_AlwaysUseWindowPadding);
    if (tab == 0) performanceTab();
    else if (tab == 1) shadersTab();
    else if (tab == 2) lightingTab();
    else if (tab == 6) pictureTab();
    else if (tab == 3) {
        effect("Soft shadows", SoftShadows);
        for (int id : {DetailShadows, DetailShadowMap, DetailCascades, DetailShadowSoft, DetailLampMap, DetailLampTier, DetailLampShadowRange}) detail(id);
    } else {
        std::vector<int> ids = tab == 4 ? std::vector<int>{DetailAniso, DetailMipLimit, DetailStream, DetailColorBits}
                                        : std::vector<int>{DetailBias, DetailObjects, DetailTrees, DetailGrassRange, DetailGrassDensity, DetailTerrain, DetailFar, DetailFog, DetailSkin, DetailFade};
        for (int id : ids) detail(id);
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopID();
}

void videoScreen(float t) {
    G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    if (gamePanel("video", "Video", 700, 400, t)) {
        ImGui::SetCursorScreenPos(inside(580, 17));
        if (gameButton("Done", {100 * G, 26 * G}, 0x707070, 0x4D4D4D, 14)) {
            game::setVideoOpen(false);
            cfg.save();
        }
        ImVec2 a = inside(20, 60);
        ImGui::GetWindowDrawList()->AddRectFilled(a, {a.x + 660 * G, a.y + 320 * G}, tone(0xFFFFFF, 0.05f));
        ImGui::SetCursorScreenPos(a);
        ImGui::BeginChild("content", {660 * G, 320 * G});
        videoContent(660, 320);
        ImGui::EndChild();
    }
    endGamePanel();
}
}
