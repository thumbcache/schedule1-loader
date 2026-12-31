#include "quality.hpp"
#include "frame.hpp"
#include <algorithm>
#include <cmath>
#include <ostream>

namespace quality {
const std::vector<const char*> presetNames = {"Off", "Low", "Medium", "High", "Ultra", "Extreme", "Custom"};
const std::vector<const char*> presetAbout = {
    "The game's own settings", "Faster than the game, softer picture", "About the game's own cost, cleaner textures", "Sharper shadows, trees and textures further out",
    "Renders above screen size, heavy at 1080p", "Everything high. Expect a large drop in frame rate", "Your own mix"};

static const std::vector<Choice> times = {{"1.25x", 1.25f}, {"1.5x", 1.5f}, {"2x", 2}, {"3x", 3}, {"4x", 4}};
static const std::vector<Choice> yesNo = {{"Off", 1}, {"On", 2}};

const Option& option(int detail) {
    static const Option all[DetailCount] = {
        {"render_scale", "Resolution", "Highest cost of all. 1.5x draws 2.25 times the pixels", {0.85f, 1, 1, 1.25f, 1.5f}, {{"0.5x", 0.5f}, {"0.75x", 0.75f}, {"0.85x", 0.85f}, {"1x", 1}, {"1.25x", 1.25f}, {"1.5x", 1.5f}, {"1.75x", 1.75f}, {"2x", 2}}},
        {"shadows", "Shadow distance", "High cost: more objects are drawn into shadows", {40, 75, 120, 200, 300}, {{"40 m", 40}, {"75 m", 75}, {"120 m", 120}, {"200 m", 200}, {"300 m", 300}, {"400 m", 400}}},
        {"detail", "Object detail", "Medium cost: full models stay further out, people and cars too", {0.8f, 1.5f, 2, 3.5f, 5}, {{"0.8x", 0.8f}, {"1x", 1}, {"1.5x", 1.5f}, {"2x", 2}, {"3.5x", 3.5f}, {"5x", 5}, {"8x", 8}}},
        {"shadow_map", "Sun shadow size", "Medium cost. 8192 uses four times the memory of 4096", {1024, 2048, 4096, 4096, 8192}, {{"1024", 1024}, {"2048", 2048}, {"4096", 4096}, {"8192", 8192}}},
        {"cascades", "Shadow steps", "Medium cost: sharper shadows near you", {2, 4, 4, 4, 4}, {{"1", 1}, {"2", 2}, {"3", 3}, {"4", 4}}},
        {"shadow_soft", "Shadow edges", "Low cost", {1, 2, 3, 3, 3}, {{"Simple", 1}, {"Soft", 2}, {"Smoothest", 3}}},
        {"lamp_map", "Lamp shadow size", "Medium cost at night", {512, 1024, 2048, 4096, 4096}, {{"512", 512}, {"1024", 1024}, {"2048", 2048}, {"4096", 4096}}},
        {"lamp_tier", "Shadow size per lamp", "Medium cost at night", {256, 512, 512, 1024, 1024}, {{"256", 256}, {"512", 512}, {"1024", 1024}, {"2048", 2048}}},
        {"lamp_shadow_range", "Lamp shadow distance", "Medium cost at night", {0, 0, 1.5f, 2, 3}, times},
        {"aniso", "Texture filtering", "Low cost: roads and floors stay sharp at an angle", {2, 4, 8, 16, 16}, {{"2x", 2}, {"4x", 4}, {"8x", 8}, {"16x", 16}}},
        {"mip_limit", "Texture size", "Uses video memory, no cost in speed", {2, 1, 1, 1, 1}, {{"Full", 1}, {"Half", 2}, {"Quarter", 3}}},
        {"stream", "Texture memory", "Only matters where the game streams textures", {512, 1024, 2048, 3072, 3072}, {{"512 MB", 512}, {"1 GB", 1024}, {"2 GB", 2048}, {"3 GB", 3072}, {"4 GB", 4096}}},
        {"color_bits", "Color depth", "Low cost: smoother skies and fog", {1, 1, 1, 2, 2}, {{"Normal", 1}, {"High", 2}}},
        {"pixel_lights", "Lamp shading", "Medium cost at night: exact light from every lamp", {2, 2, 1, 1, 1}, {{"Per corner", 2}, {"Per pixel", 1}}},
        {"light_count", "Lamps per object", "Medium cost at night", {1, 2, 4, 8, 8}, {{"1", 1}, {"2", 2}, {"4", 4}, {"6", 6}, {"8", 8}}},
        {"lamp_range", "Lamp distance", "Medium cost at night: lamps stay lit further out", {0, 0, 1.5f, 2, 3}, times},
        {"reflection", "Reflection quality", "Medium cost, needs Reflections on", {1, 2, 3, 4, 5}, {{"Low", 1}, {"Medium", 2}, {"High", 3}, {"Ultra", 4}, {"Extreme", 5}}},
        {"objects", "People and item distance", "Medium cost in town", {0, 0, 1.5f, 2, 3}, times},
        {"far", "View distance", "Medium cost", {0, 0, 0, 1.25f, 1.5f}, times},
        {"fog", "Fog distance", "No cost: distant fog starts later", {0, 0, 0, 1.25f, 1.5f}, times},
        {"grass_range", "Grass distance", "Medium cost outdoors", {0.6f, 0, 1.5f, 2, 3}, {{"0.6x", 0.6f}, {"1.5x", 1.5f}, {"2x", 2}, {"3x", 3}, {"4x", 4}}},
        {"grass_density", "Grass density", "Medium cost outdoors", {0.5f, 0, 1, 1, 1}, {{"Quarter", 0.25f}, {"Half", 0.5f}, {"Full", 1}}},
        {"trees", "Tree distance", "Medium cost outdoors", {0, 0, 1.5f, 2, 3}, times},
        {"terrain", "Ground detail", "Low cost: smoother hills in the distance", {10, 5, 3, 2, 1}, {{"Rough", 10}, {"Normal", 5}, {"Fine", 3}, {"Finer", 2}, {"Finest", 1}}},
        {"skin", "Character joints", "Low cost: smoother elbows and knees", {2, 2, 4, 4, 255}, {{"2 bones", 2}, {"4 bones", 4}, {"All", 255}}},
        {"fade", "Fade between models", "Low cost: hides models popping in", {1, 0, 2, 2, 2}, yesNo},
        {"edges", "Edge smoothing", "Low cost. SMAA is sharper than FXAA", {2, 2, 3, 3, 3}, {{"Off", 1}, {"FXAA", 2}, {"SMAA", 3}}},
        {"msaa", "MSAA", "Very high cost together with resolution. No preset uses it", {0, 0, 0, 0, 0}, {{"Off", 1}, {"2x", 2}, {"4x", 4}, {"8x", 8}}}};
    return all[std::clamp(detail, 0, DetailCount - 1)];
}

void usePreset(int preset) {
    cfg.preset = std::clamp(preset, 0, (int)PresetCustom);
    if (preset < PresetLow || preset > PresetExtreme) return;
    for (int i = 0; i < DetailCount; i++) cfg.level[i] = option(i).presets[preset - PresetLow];
}

void load(const std::map<std::string, std::string>& values) {
    auto read = [&](const std::string& key, auto& out) {
        auto it = values.find(key);
        if (it != values.end()) out = (std::decay_t<decltype(out.load())>)std::atof(it->second.c_str());
        return it != values.end();
    };
    for (int i = 0; i < DetailCount; i++) read(option(i).id, cfg.level[i]);
    read("contact", cfg.contact), read("lamp_glow", cfg.lampGlow), read("grain", cfg.grain), read("aberration", cfg.aberration), read("shader_quality", cfg.shaderQuality);
    cfg.shaderQuality = std::clamp(cfg.shaderQuality.load(), 0, 4);
    if (!read("quality", cfg.preset)) {
        cfg.preset = cfg.t[HighDetail].on ? PresetCustom : PresetOff;
        if (cfg.pack >= 3) cfg.pack++;
    }
    cfg.preset = std::clamp(cfg.preset.load(), 0, (int)PresetCustom);
}

void save(std::ostream& out) {
    out << "quality=" << cfg.preset << "\nshader_quality=" << cfg.shaderQuality << "\ncontact=" << cfg.contact << "\nlamp_glow=" << cfg.lampGlow << "\ngrain=" << cfg.grain << "\naberration=" << cfg.aberration << '\n';
    for (int i = 0; i < DetailCount; i++) out << option(i).id << '=' << cfg.level[i] << '\n';
}

static bool again;
void reapply() { again = true; }

static float level(int detail) { return cfg.preset == PresetOff ? 0 : cfg.level[detail].load(); }

struct Dial {
    Object* owner = nullptr;
    float original = 0;
    bool overridden = false, held = false;

    void set(Object* component, const char* field, bool want, float factor) {
        if (!il::alive(component)) {
            *this = {};
            return;
        }
        if (component != owner) *this = {component};
        if (!want && !held) return;
        Object* param = il::get<Object*>(component, field, nullptr);
        if (!param) return;
        if (!held) {
            original = il::get<float>(param, "m_Value", 0.f);
            overridden = il::get<bool>(param, "m_OverrideState", false);
        }
        float v = want ? original * factor : original;
        if (want && il::isA(param, il::cls("UnityEngine.Rendering", "ClampedFloatParameter")))
            v = std::clamp(v, il::get<float>(param, "min", v), il::get<float>(param, "max", v));
        il::write(param, "m_Value", v);
        il::write(param, "m_OverrideState", want || overridden);
        held = want;
    }

    void enable(Object* component, const char* field, bool want) {
        Object* param = il::alive(component) ? il::get<Object*>(component, field, nullptr) : nullptr;
        if (!param || want == held) return;
        if (want) {
            original = il::get<bool>(param, "m_Value", false);
            overridden = il::get<bool>(param, "m_OverrideState", false);
        }
        il::write(param, "m_Value", want || original != 0);
        il::write(param, "m_OverrideState", want || overridden);
        held = want;
    }
};

static Object* volumePart(Class* type) {
    Object* manager = il::singleton(il::cls("ScheduleOne.FX", "PostProcessingManager"));
    Object* volume = manager ? il::get<Object*>(manager, "GlobalVolume", nullptr) : nullptr;
    if (!il::alive(volume) || !type) return nullptr;
    bool own = il::value(il::call(volume, "HasInstantiatedProfile"), false);
    Object* profile = own ? il::call(volume, "get_profile") : il::get<Object*>(volume, "sharedProfile", nullptr);
    if (!il::alive(profile)) return nullptr;
    for (Object* part : il::list(il::get<Object*>(profile, "components", nullptr)))
        if (il::alive(part) && il::isA(part, type)) return part;
    return nullptr;
}

static void lighting() {
    static bool applied[3];
    static DWORD last;
    bool want[3] = {cfg.t[Occlusion].on, cfg.t[LightShafts].on, cfg.t[Reflections].on};
    bool any = want[0] || want[1] || want[2], had = applied[0] || applied[1] || applied[2], changed = false;
    if (!any && !had) return;
    Object* settings = il::singleton(il::cls("ScheduleOne.DevUtilities", "Settings"));
    Object* saved = settings ? il::get<Object*>(settings, "GraphicsSettings", nullptr) : nullptr;
    if (!saved) return;

    auto off = [&](const char* feature) {
        Object* f = il::get<Object*>(settings, feature, nullptr);
        return il::alive(f) && !il::value(il::call(f, "get_isActive"), true);
    };
    bool lost = (want[0] && off("HTraceAO")) || (want[1] && off("GodRays"));
    if (!std::equal(want, want + 3, applied) || (lost && GetTickCount() - last > 3000) || (any && again)) {
        int mode = il::get<int>(saved, "AOMode", 0);
        bool rays = il::get<bool>(saved, "GodRays", false), mirror = il::get<bool>(saved, "ScreenSpaceReflections", false), ok = false;
        if (want[0]) il::write(saved, "AOMode", 2);
        if (want[1]) il::write(saved, "GodRays", true);
        if (want[2]) il::write(saved, "ScreenSpaceReflections", true);
        il::call(settings, "ApplyGraphicsSettings", {saved}, nullptr, &ok);
        il::write(saved, "AOMode", mode);
        il::write(saved, "GodRays", rays);
        il::write(saved, "ScreenSpaceReflections", mirror);
        std::copy(want, want + 3, applied);
        last = GetTickCount();
        changed = true;
        logf("lighting: occlusion %d, shafts %d, reflections %d, applied %d, active %d %d", want[0], want[1], want[2], ok, !off("HTraceAO"), !off("GodRays"));
    }

    static Dial lamps;
    struct Part { Dial strength, enabled; void* handle; };
    static std::map<Object*, Part> depth;
    static DWORD searched;
    if ((want[0] && GetTickCount() - searched > 5000) || changed) {
        searched = GetTickCount();
        Class* type = il::cls("IPGames.HTraceAO.Runtime.URP.Infrastructure", "HTraceAOVolume");
        std::erase_if(depth, [](auto& d) {
            if (il::alive(d.first)) return false;
            il::unpin(d.second.handle);
            return true;
        });
        for (Object* o : il::array(il::callStatic(il::cls("UnityEngine", "Resources"), "FindObjectsOfTypeAll", {il::typeOf(type)}, "Type")))
            if (il::alive(o) && !depth.count(o)) depth[o] = {{}, {}, il::pin(o)};
        if (changed)
            for (auto& [o, d] : depth)
                logf("occlusion volume: enabled %d, strength %.2f", (int)il::get<bool>(il::get<Object*>(o, "Enable", nullptr), "m_Value", false), il::get<float>(il::get<Object*>(o, "Intensity", nullptr), "m_Value", 0.f));
    }
    Object* rays = volumePart(il::cls("CorgiGodRays", "GodRaysVolume"));
    if (changed) logf("lighting volumes: occlusion %d, shafts %d", (int)depth.size(), rays != nullptr);
    for (auto& [o, d] : depth) {
        d.strength.set(o, "Intensity", want[0], cfg.occlusion);
        d.enabled.enable(o, "Enable", want[0]);
    }
    lamps.set(rays, "AdditionalLightsIntensity", want[1], cfg.shafts);
}


struct Knob {
    il::Held owner;
    float original = 0, written = 0;
    bool active = false;

    template <class Get, class Set, class Want> bool update(Object* object, bool on, Get get, Set set, Want want) {
        if (active && object != owner.object) {
            if (il::alive(owner.object) && get(owner.object) == written) set(owner.object, original);
            active = false;
        }
        if (!on && !active) return false;
        float now = get(object);
        if (!active || now != written) original = now;
        float next = on ? want(original) : original;
        if (next != now) set(object, next);
        written = get(object);
        active = on;
        owner.set(on ? object : nullptr);
        return next != now;
    }
};
static Knob knobs[DetailCount], extra[8];

static auto fixed(float v) { return [v](float) { return v; }; }
static auto scaled(float v) { return [v](float o) { return o * v; }; }

static bool number(Knob& k, Object* owner, const char* name, float v) {
    std::string get = std::string("get_") + name, set = std::string("set_") + name;
    return k.update(owner, v > 0, [&](Object* o) { return il::value(il::call(o, get.c_str()), 0.f); }, [&](Object* o, float x) { il::call(o, set.c_str(), {&x}); }, fixed(v));
}
static bool whole(Knob& k, Object* owner, const char* name, float v, int shift = 0) {
    std::string get = std::string("get_") + name, set = std::string("set_") + name;
    return k.update(owner, v > 0, [&](Object* o) { return (float)il::value(il::call(o, get.c_str()), 0); }, [&](Object* o, float x) { int n = (int)x; il::call(o, set.c_str(), {&n}); }, fixed(v - shift));
}
template <class T> static bool engine(Knob& k, const char* name, float v, int shift = 0) {
    static std::map<std::string, std::pair<void*, void*>> known;
    auto [it, fresh] = known.try_emplace(name);
    std::string base = "UnityEngine.QualitySettings::";
    if (fresh) it->second = {il::engine((base + "get_" + name).c_str()), il::engine((base + "set_" + name).c_str())};
    auto get = (T(*)())it->second.first;
    auto set = (void (*)(T))it->second.second;
    if (!get || !set) return false;
    return k.update(nullptr, v > 0, [&](Object*) { return (float)get(); }, [&](Object*, float x) { set((T)x); }, fixed(v - shift));
}

static bool shadows(Object* asset) {
    bool soft = cfg.t[SoftShadows].on, changed = false;
    auto least = [&](int detail, float best) { return soft ? std::max(level(detail), best) : level(detail); };
    changed |= number(knobs[DetailShadows], asset, "shadowDistance", level(DetailShadows));
    changed |= whole(knobs[DetailShadowMap], asset, "mainLightShadowmapResolution", least(DetailShadowMap, 4096));
    changed |= whole(knobs[DetailCascades], asset, "shadowCascadeCount", std::min(least(DetailCascades, 4), 4.f));
    changed |= whole(knobs[DetailShadowSoft], asset, "softShadowQuality", least(DetailShadowSoft, 3));
    changed |= whole(knobs[DetailLampMap], asset, "additionalLightsShadowmapResolution", least(DetailLampMap, 2048));
    float tier = level(DetailLampTier);
    changed |= whole(knobs[DetailLampTier], asset, "additionalLightsShadowResolutionTierHigh", tier);
    changed |= whole(extra[0], asset, "additionalLightsShadowResolutionTierMedium", tier / 2);
    changed |= whole(extra[1], asset, "additionalLightsShadowResolutionTierLow", tier / 4);
    changed |= extra[2].update(asset, soft || level(DetailShadowSoft) > 0, [](Object* o) { return (float)il::value(il::call(o, "get_supportsSoftShadows"), true); },
                               [](Object* o, float x) { bool b = x != 0; il::call(o, "set_supportsSoftShadows", {&b}); }, fixed(1));
    return changed;
}

static bool pipeline() {
    Object* asset = il::callStatic(il::cls("UnityEngine.Rendering", "GraphicsSettings"), "get_currentRenderPipeline");
    if (!il::alive(asset)) return false;
    bool changed = shadows(asset);
    float scale = level(DetailScale);
    changed |= number(knobs[DetailScale], asset, "renderScale", scale > 0 ? std::clamp(scale, 0.5f, 2.f) : 0);
    changed |= whole(knobs[DetailColorBits], asset, "hdrColorBufferPrecision", level(DetailColorBits), 1);
    changed |= whole(knobs[DetailPixelLights], asset, "additionalLightsRenderingMode", level(DetailPixelLights));
    changed |= whole(knobs[DetailLightCount], asset, "maxAdditionalLightsCount", level(DetailLightCount));
    changed |= whole(knobs[DetailMsaa], asset, "msaaSampleCount", level(DetailMsaa));
    return changed;
}

static bool textures() {
    static auto limits = (void (*)(int, int))il::engine("UnityEngine.Texture::SetGlobalAnisotropicFilteringLimits");
    static int applied;
    int want = (int)level(DetailAniso);
    bool changed = engine<int>(knobs[DetailAniso], "anisotropicFiltering", want ? 2 : 0);
    if (limits && want != applied) {
        limits(want ? want : -1, want ? want : -1);
        applied = want;
        changed = true;
    }
    changed |= engine<int>(knobs[DetailMipLimit], "globalTextureMipmapLimit", level(DetailMipLimit), 1);
    changed |= engine<float>(knobs[DetailStream], "streamingMipmapsMemoryBudget", level(DetailStream));
    changed |= engine<float>(knobs[DetailBias], "lodBias", level(DetailBias));
    changed |= engine<int>(knobs[DetailSkin], "skinWeights", level(DetailSkin));
    changed |= engine<bool>(knobs[DetailFade], "enableLODCrossFade", level(DetailFade), 1);
    return changed;
}

static bool cameraPart(Object* camera) {
    if (!il::alive(camera)) return false;
    float reach = level(DetailFar);
    bool changed = knobs[DetailFar].update(camera, reach > 0, [](Object* o) { return il::value(il::call(o, "get_farClipPlane"), 1000.f); }, [](Object* o, float x) { il::call(o, "set_farClipPlane", {&x}); }, scaled(reach));
    Object* type = il::typeOf(il::cls("UnityEngine.Rendering.Universal", "UniversalAdditionalCameraData"));
    Object* data = type ? il::call(camera, "GetComponent", {type}, "Type") : nullptr;
    if (!il::alive(data)) return changed;
    float edges = level(DetailEdges);
    changed |= whole(knobs[DetailEdges], data, "antialiasing", edges, 1);
    changed |= whole(extra[3], data, "antialiasingQuality", edges > 1 ? 2 : 0);
    return changed;
}

static bool layers(Object* camera) {
    static il::Held owner;
    static float original[32], written[32];
    static bool active;
    float v = level(DetailObjects);
    if (!il::alive(camera) || (v <= 0 && !active)) return false;
    Object* array = il::call(camera, "get_layerCullDistances");
    if (!array || *(size_t*)((char*)array + 0x18) != 32) return false;
    float* now = (float*)((char*)array + 0x20);
    if (camera != owner.object) active = false;
    if (!active || !std::equal(now, now + 32, written)) std::copy(now, now + 32, original);
    float next[32];
    for (int i = 0; i < 32; i++) next[i] = v > 0 ? original[i] * v : original[i];
    active = v > 0;
    owner.set(active ? camera : nullptr);
    std::copy(next, next + 32, written);
    if (std::equal(now, now + 32, next)) return false;
    std::copy(next, next + 32, now);
    il::call(camera, "set_layerCullDistances", {array});
    return true;
}

static bool fog() {
    Object* sky = il::singleton(il::cls("ScheduleOne.FX", "EnvironmentFX"));
    float v = level(DetailFog);
    return sky && knobs[DetailFog].update(sky, v > 0, [](Object* o) { return il::get<float>(o, "fogEndDistanceMultiplier", 1.f); }, [](Object* o, float x) { il::write(o, "fogEndDistanceMultiplier", x); }, scaled(v));
}

template <class T> static bool reflectionPart(Knob& k, const char* field, float v) {
    Class* type = il::cls("", "ReflectionQuality");
    T probe{};
    if (!type || !il::getStatic(type, field, &probe)) return false;
    return k.update(nullptr, v > 0, [&](Object*) { T x{}; il::getStatic(type, field, &x); return (float)x; }, [&](Object*, float x) { T n = (T)x; il::setStatic(type, field, &n); }, fixed(v));
}
static bool reflections() {
    static const float size[] = {2, 2, 2, 1, 1}, steps[] = {24, 32, 48, 64, 96}, reach[] = {20, 30, 50, 80, 120}, probes[] = {2, 4, 6, 8, 8};
    int q = std::clamp((int)level(DetailReflection), 0, 5) - 1;
    auto pick = [q](const float* v) { return q < 0 ? 0 : v[q]; };
    bool changed = reflectionPart<int>(knobs[DetailReflection], "SSRResolution", pick(size));
    changed |= reflectionPart<int>(extra[4], "MaxSteps", pick(steps));
    changed |= reflectionPart<float>(extra[5], "MaxDistance", pick(reach));
    return changed | reflectionPart<int>(extra[6], "MaxProbeCandidates", pick(probes));
}

struct Crowd {
    struct Part {
        float original[4], written[4];
        void* handle;
    };
    std::map<Object*, Part> parts;
    DWORD searched = 0;

    template <class Find, class Get, class Set> void update(bool on, DWORD every, int count, Find find, Get get, Set set, float (*want)(int, float)) {
        if (!on && parts.empty()) return;
        if (on && (!searched || GetTickCount() - searched > every)) {
            searched = GetTickCount();
            for (Object* o : find())
                if (il::alive(o) && !parts.count(o)) {
                    Part p{};
                    p.handle = il::pin(o);
                    for (int i = 0; i < count; i++) p.original[i] = p.written[i] = get(o, i);
                    parts[o] = p;
                }
        }
        for (auto it = parts.begin(); it != parts.end();) {
            Object* o = it->first;
            Part& p = it->second;
            bool alive = il::alive(o);
            for (int i = 0; i < count && alive; i++) {
                float now = get(o, i);
                if (now != p.written[i]) p.original[i] = now;
                float next = on ? want(i, p.original[i]) : p.original[i];
                if (next != now) set(o, i, next);
                p.written[i] = next != now ? get(o, i) : now;
            }
            if (alive && on) {
                ++it;
                continue;
            }
            il::unpin(p.handle);
            it = parts.erase(it);
        }
        if (!on) searched = 0;
    }
};

static void lampDistances() {
    static Crowd lights, casters;
    lights.update(level(DetailLampRange) > 0, 10000, 1, [] { return frame::findAll(il::cls("ScheduleOne.DevUtilities", "OptimizedLight")); }, [](Object* o, int) { return il::get<float>(o, "MaxDistance", 0.f); },
                  [](Object* o, int, float v) { il::write(o, "MaxDistance", v), il::call(o, "RecalculateRanges"); }, [](int, float o) { return o * level(DetailLampRange); });
    casters.update(level(DetailLampShadowRange) > 0, 10000, 1, [] { return frame::findAll(il::cls("ScheduleOne.Lighting", "LightShadowLOD")); }, [](Object* o, int) { return il::get<float>(o, "_shadowRange", 0.f); },
                   [](Object* o, int, float v) { il::call(o, "SetShadowRange", {&v}); }, [](int, float o) { return o * level(DetailLampShadowRange); });
}

static void ground() {
    static const char* const names[4] = {"detailObjectDistance", "detailObjectDensity", "treeDistance", "heightmapPixelError"};
    static float (*get[4])(Object*);
    static void (*set[4])(Object*, float);
    static bool found, ok = true;
    if (!found)
        for (int i = 0; i < 4; i++) {
            std::string base = "UnityEngine.Terrain::";
            get[i] = (float (*)(Object*))il::engine((base + "get_" + names[i]).c_str());
            set[i] = (void (*)(Object*, float))il::engine((base + "set_" + names[i]).c_str());
            ok = ok && get[i] && set[i];
        }
    found = true;
    if (!ok) return;
    static Crowd fields;
    bool on = level(DetailGrassRange) > 0 || level(DetailGrassDensity) > 0 || level(DetailTrees) > 0 || level(DetailTerrain) > 0;
    fields.update(on, 5000, 4, [] { return il::array(il::callStatic(il::cls("UnityEngine", "Terrain"), "get_activeTerrains")); }, [](Object* o, int i) { return get[i](o); }, [](Object* o, int i, float v) { set[i](o, v); },
                  [](int i, float o) {
                      float v = level(i == 0 ? DetailGrassRange : i == 1 ? DetailGrassDensity : i == 2 ? DetailTrees : DetailTerrain);
                      return v <= 0 ? o : i == 0 || i == 2 ? o * v : v;
                  });
}

static void report() {
    static int told, last = -1;
    if (cfg.preset == last || told++ > 12) return;
    last = cfg.preset;
    logf("quality: %s, resolution %.2f (game %.2f), shadows %.0f m (game %.0f), object detail %.1f (game %.1f)", presetNames[last], knobs[DetailScale].written, knobs[DetailScale].original,
         knobs[DetailShadows].written, knobs[DetailShadows].original, knobs[DetailBias].written, knobs[DetailBias].original);
}

void tick(bool inWorld) {
    static DWORD last, slow;
    if (GetTickCount() - last < 150) return;
    last = GetTickCount();
    if (inWorld) lighting();
    again = false;
    pipeline();
    textures();
    reflections();
    Object* camera = il::callStatic(il::cls("UnityEngine", "Camera"), "get_main");
    cameraPart(camera);
    report();
    if (!inWorld) return;
    layers(camera);
    fog();
    if (GetTickCount() - slow < 1000) return;
    slow = GetTickCount();
    lampDistances();
    ground();
}
}
