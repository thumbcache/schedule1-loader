#include "atmos_core.hpp"
#include "camera.hpp"
#include "camera_cast.hpp"
#include "frame.hpp"
#include "module.hpp"
#include "style.hpp"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <memory>

namespace atmos {
using camera::V;
struct Beam { il::Held object; float inside = 0, outside = 0, multiplier = 0, noise = 0; int mode = 0; };
struct Dust { il::Held object; float alpha = 0; };
struct Sheet { il::Held root, fog, profile; float density = 0; };
static std::atomic<int> level{(int)Level::Strong};
static std::atomic<bool> dirty{false}, again{false};
static auto& beams = *new std::vector<std::unique_ptr<Beam>>;
static auto& dusts = *new std::vector<std::unique_ptr<Dust>>;
static auto& waiting = *new std::vector<std::unique_ptr<il::Held>>;
static Sheet sheets[2];
static il::Held source, effects;
static size_t cursor;
static float look = 99, beat, roof = 1, groundAt, lightsBefore = -1;
static bool failed, grounded;

static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-atmosphere.ini"; }
static void load() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);)
        if (line.rfind("level=", 0) == 0) level = std::clamp(std::atoi(line.c_str() + 6), 0, (int)Level::Count - 1);
}
static void save() { std::ofstream(file()) << "level=" << level << '\n'; }
static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Class* beamKind() { return il::cls("VLB", "VolumetricLightBeamSD"); }
static Class* dustKind() { return il::cls("VLB", "VolumetricDustParticles"); }

static void shine(Beam& b) {
    Object* o = b.object.object;
    if (!il::alive(o)) return;
    Level l = (Level)level.load();
    float gain = beamGain(l), swirl = l == Level::Off ? b.noise : 0.55f;
    int mode = l == Level::Off ? b.mode : 1;
    il::write(o, "intensityInside", b.inside * gain), il::write(o, "intensityOutside", b.outside * gain), il::write(o, "intensityMultiplier", b.multiplier * gain);
    il::write(o, "noiseIntensity", swirl), il::write(o, "noiseMode", mode);
    il::call(o, "UpdateAfterManualPropertyChange");
}
static void shine(Dust& d) {
    if (!il::alive(d.object.object)) return;
    il::write(d.object.object, "alpha", std::min(1.f, d.alpha * (level ? 1.f + 0.4f * (float)level : 1.f)));
}

static void search() {
    waiting.clear();
    for (Class* kind : {beamKind(), dustKind()})
        if (kind)
            for (Object* o : frame::findAll(kind)) waiting.emplace_back(std::make_unique<il::Held>())->set(o);
    std::erase_if(beams, [](auto& b) { return !il::alive(b->object.object); });
    std::erase_if(dusts, [](auto& d) { return !il::alive(d->object.object); });
}

static void takeSome() {
    for (int i = 0; i < 8 && !waiting.empty(); i++) {
        Object* o = waiting.back()->object;
        if (il::alive(o) && il::isA(o, beamKind()) && std::none_of(beams.begin(), beams.end(), [&](auto& b) { return b->object.object == o; })) {
            auto& b = beams.emplace_back(std::make_unique<Beam>());
            b->object.set(o), b->inside = il::get(o, "intensityInside", 0.f), b->outside = il::get(o, "intensityOutside", 0.f), b->multiplier = il::get(o, "intensityMultiplier", 1.f);
            b->noise = il::get(o, "noiseIntensity", 0.5f), b->mode = il::get(o, "noiseMode", 0);
            if (level) shine(*b);
        } else if (il::alive(o) && dustKind() && il::isA(o, dustKind()) && std::none_of(dusts.begin(), dusts.end(), [&](auto& d) { return d->object.object == o; })) {
            auto& d = dusts.emplace_back(std::make_unique<Dust>());
            d->object.set(o), d->alpha = il::get(o, "alpha", 0.5f);
            if (level) shine(*d);
        }
        waiting.pop_back();
        if (waiting.empty()) logf("atmosphere: %d light beams, %d dust clouds", (int)beams.size(), (int)dusts.size());
    }
}

static void gone(il::Held& h) {
    if (il::alive(h.object)) il::callStatic(unity("Object"), "Destroy", {h.object}, "Object");
    h.set(nullptr);
}
static void clear() {
    for (auto& s : sheets) gone(s.root), gone(s.profile), s.fog.set(nullptr), s.density = 0;
}

static Object* main_() {
    if (il::alive(source.object)) return source.object;
    Object* fx = il::singleton(il::cls("ScheduleOne.FX", "EnvironmentFX"));
    effects.set(il::alive(fx) ? fx : nullptr);
    Object* fog = fx ? il::get<Object*>(fx, "VolumetricFog", nullptr) : nullptr;
    source.set(il::alive(fog) ? fog : nullptr);
    return source.object;
}

static bool build(Sheet& s, const char* name) {
    if (il::alive(s.fog.object)) return true;
    Object* from = main_();
    Object *profile = from ? il::get<Object*>(from, "profile", nullptr) : nullptr, *body = from ? il::call(from, "get_gameObject") : nullptr;
    if (!il::alive(profile) || !il::alive(body)) return false;
    failed = true;
    Object *own = il::callStatic(unity("Object"), "Instantiate", {profile}, "Object"), *copy = own ? il::callStatic(unity("Object"), "Instantiate", {body}, "Object") : nullptr;
    if (!il::alive(own) || !il::alive(copy)) return logf("atmosphere: no fog layer"), false;
    bool no = false, yes = true;
    s.root.set(copy), s.profile.set(own);
    il::call(copy, "SetActive", {&no}), il::call(copy, "set_name", {il::str(name)});
    Object* fog = il::call(copy, "GetComponent", {il::typeOf(il::classOf(from))}, "Type");
    if (!il::alive(fog)) return gone(s.root), false;
    s.fog.set(fog);
    il::setRef(fog, "profile", own);
    for (const char* off : {"enableFollow", "enableFade", "enableVoids", "enableFogOfWar", "enableSubVolumes", "enableUpdateModeOptions"}) il::write(fog, off, no);
    il::write(own, "constantDensity", no), il::write(own, "terrainFit", no), il::write(own, "distantFog", no), il::write(own, "receiveShadows", no), il::write(own, "shape", 0);
    il::write(own, "customHeight", no), il::write(own, "raymarchQuality", 4), il::write(own, "raymarchMinStep", 0.35f), il::write(own, "jittering", 0.6f), il::write(own, "dithering", 1.f);
    il::write(own, "distance", 0.f), il::write(own, "maxDistance", 150.f), il::write(own, "maxDistanceFallOff", 0.6f), il::write(own, "border", 0.35f);
    il::call(copy, "SetActive", {&yes});
    failed = false;
    logf("atmosphere: %s ready, the game's own density %.3f quality %d", name, il::get(profile, "density", 0.f), il::get(profile, "raymarchQuality", 0));
    return true;
}

static void lay(Sheet& s, const Layer& l, V eye, float dt, float wide) {
    s.density = ease(s.density, l.density, 0.6f, dt);
    bool on = s.density > 0.004f;
    il::call(s.root.object, "SetActive", {&on});
    if (!on) return;
    Object *t = camera::transformOf(s.root.object), *own = s.profile.object, *from = il::get<Object*>(source.object, "profile", nullptr);
    camera::put(t, "set_position", V{eye.x, groundAt + l.lift + l.height * 0.5f - 0.3f, eye.z});
    camera::put(t, "set_localScale", V{wide, l.height, wide});
    struct Tint { float r, g, b, a; };
    if (il::alive(from)) {
        Tint c = il::get(from, "albedo", Tint{0.6f, 0.65f, 0.7f, 1});
        c.a = std::clamp(c.a, 0.35f, 1.f);
        il::write(own, "albedo", c), il::write(own, "sunColor", il::get(from, "sunColor", Tint{1, 1, 1, 1})), il::write(own, "sunDirection", il::get(from, "sunDirection", Vec3{0, -1, 0}));
    }
    il::write(own, "density", s.density), il::write(own, "noiseStrength", 0.95f), il::write(own, "noiseScale", l.scale), il::write(own, "turbulence", 0.4f);
    il::write(own, "windDirection", Vec3{0.016f * l.drift, 0, 0.011f * l.drift});
    il::call(s.fog.object, "UpdateMaterialProperties", {});
}

static float hourNow() {
    Object* time = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    return time ? il::value(il::call(time, "get_NormalizedTimeOfDay"), 0.5f) * 24 : 12;
}
static float dampNow() {
    Object* m = il::singleton(il::cls("ScheduleOne.Weather", "EnvironmentManager"));
    std::string id = m ? il::text(il::call(il::get<Object*>(m, "_currentWeatherSequence", nullptr), "get_Id")) : "";
    return id.find("storm") != id.npos ? 0.9f : id.find("fog") != id.npos ? 1.f : id.find("rain") != id.npos ? 0.7f : 0.15f;
}

static void rays() {
    Object* volume = effects.object ? il::get<Object*>(effects.object, "GodRays", nullptr) : nullptr;
    Object* value = volume ? il::get<Object*>(volume, "AdditionalLightsIntensity", nullptr) : nullptr;
    if (!value) return;
    if (lightsBefore < 0) lightsBefore = il::get(value, "m_Value", 0.f), logf("atmosphere: light shafts %.3f", lightsBefore);
    if (lightsBefore > 0) il::write(value, "m_Value", lightsBefore * (level ? 1 + 0.5f * (float)level : 1.f));
}

static void tick(const Frame& f) {
    if (dirty.exchange(false)) save();
    if (!il::alive(f.player) || !il::alive(f.camera) || f.paused) return;
    if ((look += f.dt) > 25) look = 0, search();
    takeSome();
    if (again.exchange(false)) {
        for (auto& b : beams) shine(*b);
        for (auto& d : dusts) shine(*d);
        rays();
        if (!level) clear();
    }
    if (!level || failed || (beat += f.dt) < 0.1f) return;
    float dt = beat;
    beat = 0;
    V eye = camera::vec(camera::transformOf(f.camera), "get_position"), feet = camera::vec(camera::transformOf(f.player), "get_position");
    bool covered = camera::ray(eye + V{0, 0.2f, 0}, {0, 1, 0}, 40, camera::SolidView).any;
    roof = ease(roof, covered ? 0.f : 1.f, 1.6f, dt);
    camera::Hit under = camera::ray(feet + V{0, 0.5f, 0}, {0, -1, 0}, 30, camera::SolidView);
    if (under.any && (!covered || !grounded)) groundAt = grounded ? ease(groundAt, under.point.y, 0.8f, dt) : under.point.y, grounded = true;
    if (!grounded || !build(sheets[0], "leet ground mist") || !build(sheets[1], "leet haze bank")) return;
    static float hour = 12, damp = 0;
    static DWORD asked;
    if (GetTickCount() - asked > 2000) asked = GetTickCount(), hour = hourNow(), damp = dampNow(), rays();
    lay(sheets[0], ground((Level)level.load(), hour, damp, roof), eye, dt, 220), lay(sheets[1], bank((Level)level.load(), hour, damp, roof), eye, dt, 420);
}

static void leave() {
    clear();
    for (auto& b : beams) b->object.set(nullptr);
    for (auto& d : dusts) d->object.set(nullptr);
    for (auto& w : waiting) w->set(nullptr);
    beams.clear(), dusts.clear(), waiting.clear();
    source.set(nullptr), effects.set(nullptr), look = 99, lightsBefore = -1, failed = grounded = false, roof = 1;
}

static void settings() {
    int now = level;
    if (ui::gameDropdown("Light and fog", levelNames(), now)) level = std::clamp(now, 0, (int)Level::Count - 1), dirty = true, again = true;
    ui::hintText("Visible light under lamps and headlights, mist on the ground at night and haze above the roofs. Soft costs less speed than Strong.");
}
}

extern const Module atmosModule;
const Module atmosModule{.name = "Light and fog", .load = atmos::load, .save = atmos::save, .tick = atmos::tick, .leave = atmos::leave, .settings = atmos::settings};
