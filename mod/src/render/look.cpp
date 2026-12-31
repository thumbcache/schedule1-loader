#include "look.hpp"
#include <algorithm>
#include <cmath>

namespace look {
const char* const qualityNames[5] = {"Low", "Medium", "High", "Ultra", "Extreme"};
const std::vector<const char*> packAbout = {
    "The game's normal picture", "Small lighting fixes, lowest cost", "Bounced light and contact shadows, close to the game's look",
    "Everything that is true to life, neutral colors", "Filmic contrast, bloom and distance blur", "Bright, saturated colors", "Dark nights with thick haze", "Your own mix"};

static float around(float hour, float middle, float width) {
    float d = std::fabs(hour - middle);
    d = std::min(d, 24 - d) / width;
    return d < 1 ? (1 - d * d) * (1 - d * d) : 0;
}

static void timeOfDay(glass::Look& l, float hour) {
    float gold = std::max(around(hour, 6.7f, 2), around(hour, 18.3f, 2.2f)), dark = std::min(1.f, around(hour, 0, 6.5f) * 1.6f);
    const float warm[3] = {1.09f, 1.0f, 0.86f}, cold[3] = {0.93f, 0.99f, 1.1f}, shade[3] = {0.72f, 0.95f, 1.45f};
    for (int i = 0; i < 3; i++) {
        l.tint[i] = (1 + (warm[i] - 1) * gold) * (1 + (cold[i] - 1) * dark);
        l.shade[i] = shade[i];
    }
    l.tint[3] = 0.4f * dark;
}

glass::Look build(const Settings& s, float hour, bool deep) {
    auto lit = [&](ToggleId id, float v, float off = 0) { return s.t[id].on ? v : off; };
    glass::Look l;
    l.bloom = lit(Bloom, s.bloom), l.sharpen = lit(Sharpen, s.sharpen), l.vignette = lit(Vignette, s.vignette);
    l.night = lit(Grade, s.night), l.filmic = lit(Grade, s.filmic), l.contrast = lit(Grade, s.contrast, 1), l.saturation = lit(Grade, s.saturation, 1);
    l.warmth = lit(Grade, s.warmth), l.exposure = lit(Grade, s.exposure, 1);
    l.adapt = lit(AutoExposure, 1), l.smooth = lit(SmoothEdges, 1), l.grain = lit(Grain, s.grain), l.aberration = lit(Aberration, s.aberration);
    if (deep) {
        l.haze = lit(Haze, s.haze), l.bounce = lit(Bounce, s.bounce), l.farBlur = lit(FarBlur, s.farBlur);
        l.contact = lit(Contact, s.contact), l.occlude = l.contact, l.glow = lit(LampGlow, s.lampGlow);
    }
    l.shade[3] = 0.25f + 0.75f * std::min(1.f, around(hour, 0, 7.5f) * 2);
    if (s.t[TimeGrade].on) timeOfDay(l, hour);
    l.quality = s.shaderQuality;
    return l;
}

bool any(const Settings& s, bool deep) {
    for (int id : {Bloom, Sharpen, Grade, Vignette, AutoExposure, TimeGrade, Grain, Aberration, SmoothEdges})
        if (s.t[id].on) return true;
    return deep && look::deep(s);
}

bool deep(const Settings& s) {
    for (int id : {Haze, Bounce, FarBlur, Contact, LampGlow})
        if (s.t[id].on) return true;
    return false;
}
}

namespace game {
const std::vector<const char*> packNames = {"Off", "Light", "Natural", "Realistic", "Cinematic", "Vivid", "Moody", "Custom"};

void usePack(int index) {
    struct Pack {
        std::vector<int> on;
        float bloom, sharpen, contrast, saturation, warmth, exposure, vignette, night, filmic, haze, bounce, farBlur, contact, lampGlow, grain;
    };
    static const std::vector<Pack> packs = {
        {{}, 0.45f, 0.5f, 1, 1, 0, 1, 0.3f, 0, 0, 0.4f, 0.8f, 0.5f, 0.6f, 0.5f, 0.25f},
        {{Occlusion, Sharpen, Grade}, 0.3f, 0.4f, 1.04f, 1.06f, 0.01f, 1.02f, 0.2f, 0.12f, 0.15f, 0.3f, 0.6f, 0.3f, 0.5f, 0.4f, 0.2f},
        {{Occlusion, LightShafts, Reflections, SoftShadows, Bloom, Sharpen, Grade, Haze, Bounce, Contact, LampGlow}, 0.35f, 0.4f, 1.04f, 1.06f, 0.02f, 1.02f, 0.2f, 0.15f, 0.2f, 0.25f, 0.8f, 0.3f, 0.5f, 0.4f, 0.2f},
        {{Occlusion, LightShafts, Reflections, SoftShadows, Bloom, Sharpen, Grade, Haze, Bounce, Contact, LampGlow, AutoExposure, TimeGrade}, 0.45f, 0.35f, 1.05f, 0.96f, 0, 1.02f, 0.2f, 0.35f, 0.3f, 0.35f, 1, 0.25f, 0.75f, 0.6f, 0.15f},
        {{Occlusion, LightShafts, Reflections, SoftShadows, Bloom, Sharpen, Grade, Vignette, Haze, Bounce, FarBlur, Contact, LampGlow, AutoExposure, TimeGrade, Grain}, 0.7f, 0.3f, 1.1f, 1.04f, 0.03f, 1.04f, 0.3f, 0.35f, 0.45f, 0.5f, 1.2f, 0.45f, 0.7f, 0.8f, 0.25f},
        {{Occlusion, LightShafts, Reflections, SoftShadows, Bloom, Sharpen, Grade, Bounce, Contact, LampGlow}, 0.5f, 0.5f, 1.1f, 1.3f, 0.02f, 1.05f, 0.2f, 0.25f, 0.25f, 0.2f, 1.2f, 0.3f, 0.5f, 0.5f, 0.2f},
        {{Occlusion, LightShafts, Reflections, SoftShadows, Bloom, Sharpen, Grade, Vignette, Haze, Bounce, Contact, LampGlow, TimeGrade}, 0.6f, 0.35f, 1.14f, 0.78f, -0.03f, 0.96f, 0.45f, 0.1f, 0.4f, 0.9f, 0.7f, 0.3f, 0.8f, 1, 0.3f}};
    cfg.pack = index;
    if (index < 0 || index >= (int)packs.size()) return;
    const Pack& p = packs[index];
    for (int i = Bloom; i <= SmoothEdges; i++)
        if (i != HighDetail) cfg.t[i].on = std::find(p.on.begin(), p.on.end(), i) != p.on.end();
    cfg.bloom = p.bloom, cfg.sharpen = p.sharpen, cfg.contrast = p.contrast, cfg.saturation = p.saturation, cfg.warmth = p.warmth;
    cfg.exposure = p.exposure, cfg.vignette = p.vignette, cfg.night = p.night, cfg.filmic = p.filmic;
    cfg.haze = p.haze, cfg.bounce = p.bounce, cfg.farBlur = p.farBlur, cfg.contact = p.contact, cfg.lampGlow = p.lampGlow, cfg.grain = p.grain;
}
}
