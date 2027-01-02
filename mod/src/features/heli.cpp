#include "heli.hpp"
#include "heli_core.hpp"
#include "module.hpp"
#include "models.hpp"
#include "places_build.hpp"
#include "police.hpp"
#include "raid_road.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <utility>

namespace heli {
static constexpr const char* key = "leet.heli";
struct Body { il::Held root, rotor, tail, lamp, light, beam, voice, beacons[2]; bool failed = false, playing = false; int blink = -1; float haze = -1; };
static auto& body = *new Body;
static il::Held loop;
static Flight now;
static Told told;
static std::string who, sent;
static std::map<std::string, Alarm> alarms;
static P focus;
static float clockNow, angle, tick_, look, roof, age, spot_, shareWait, watcher_;
static bool seen, dismissed;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Vec3 vec(P p) { return {p.x, p.y, p.z}; }
static P point(Vec3 v) { return {v.x, v.y, v.z}; }
static Object* spotOf(Object* o) { return places::transformOf(o); }
static void destroy(il::Held& h) {
    if (il::alive(h.object)) il::callStatic(unity("Object"), "Destroy", {h.object}, "Object");
    h.set(nullptr);
}

static Quat times(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
static Quat about(int axis, float turn) {
    Quat q{0, 0, 0, std::cos(turn / 2)};
    (axis == 0 ? q.x : axis == 1 ? q.y : q.z) = std::sin(turn / 2);
    return q;
}

static Object* recording() {
    if (il::alive(loop.object)) return loop.object;
    static auto construct = (Object * (*)()) il::engine("UnityEngine.AudioClip::Construct_Internal");
    static auto shape = (void (*)(Object*, Object*, int, int, int, bool))il::engine("UnityEngine.AudioClip::CreateUserSound");
    static auto write = (bool (*)(Object*, Object*, int, int))il::engine("UnityEngine.AudioClip::SetData");
    std::ifstream in(std::filesystem::path(gameDir()) / L"leet-assets" / L"heli" / L"rotor.snd", std::ios::binary);
    char mark[4] = {};
    uint32_t rate = 0, count = 0;
    in.read(mark, 4), in.read((char*)&rate, 4), in.read((char*)&count, 4);
    if (!in || memcmp(mark, "LSND", 4) || rate < 8000 || rate > 48000 || count < 1000 || count > 600000) return nullptr;
    std::vector<int16_t> data(count);
    in.read((char*)data.data(), (std::streamsize)count * 2);
    Object* clip = in && construct && shape && write ? construct() : nullptr;
    if (!il::alive(clip)) return nullptr;
    shape(clip, il::str("leet helicopter"), (int)count, 1, (int)rate, false);
    Object* wave = il::newArray(il::cls("System", "Single"), count);
    if (!wave) return nullptr;
    float* to = (float*)((char*)wave + 0x20);
    for (uint32_t i = 0; i < count; i++) to[i] = data[i] / 32768.f;
    if (!write(clip, wave, (int)count, 0)) return nullptr;
    int keep = 32;
    il::call(clip, "set_hideFlags", {&keep});
    loop.set(clip);
    return clip;
}

static Object* paint(const char* name, float smooth) {
    Object* m = places::paint(name);
    if (m) il::call(m, "SetFloat", {il::str("_Smoothness"), &smooth}, "String,Single");
    return m;
}

static Object* part(il::Held& held, const char* name, const char* file, const std::vector<Object*>& looks, Vec3 at) {
    Object* mesh = models::mesh(file);
    if (!mesh || std::find(looks.begin(), looks.end(), nullptr) != looks.end()) return nullptr;
    held.set(models::attach(spotOf(body.root.object), name, mesh, looks, 0));
    if (held.object) il::call(spotOf(held.object), "set_localPosition", {&at});
    return held.object;
}

static bool lampLight() {
    Object* light = il::call(body.lamp.object, "AddComponent", {il::typeOf(unity("Light"))}, "Type");
    static auto setType = (void (*)(Object*, int))il::engine("UnityEngine.Light::set_type");
    static auto setAngle = (void (*)(Object*, float))il::engine("UnityEngine.Light::set_spotAngle");
    if (!il::alive(light) || !setType || !setAngle) return false;
    setType(light, 0), setAngle(light, 15);
    float color[4] = {0.93f, 0.97f, 1, 1}, range = 120, dark = 0;
    int soft = 2;
    il::call(light, "set_color", {color}), il::call(light, "set_range", {&range}), il::call(light, "set_intensity", {&dark}), il::call(light, "set_shadows", {&soft});
    body.light.set(light);
    Object* beam = il::call(body.lamp.object, "AddComponent", {il::typeOf(il::cls("VLB", "VolumetricLightBeamSD"))}, "Type");
    if (il::alive(beam)) {
        il::write(beam, "intensityFromLight", false), il::write(beam, "intensityModeAdvanced", false), il::write(beam, "fallOffEndFromLight", false);
        il::write(beam, "fallOffStart", 2.f), il::write(beam, "fallOffEnd", 95.f), il::write(beam, "coneRadiusStart", 0.16f);
        body.beam.set(beam);
    }
    logf("heli: light beam %s", il::alive(beam) ? "ok" : "missing");
    return true;
}

static void speak() {
    Object *manager = il::singleton(il::cls("ScheduleOne.Audio", "AudioManager")), *clip = recording();
    int kind = 2;
    float loud = 1, flat = 1;
    bool on = true;
    Object* fresh = manager && clip ? il::call(manager, "CreateAudioSourceController", {&kind, clip, &loud, &on}) : nullptr;
    if (!il::alive(fresh)) return logf("heli: no sound");
    if (Object* source = il::get<Object*>(fresh, "_audioSource", nullptr); il::alive(source)) {
        il::call(source, "set_spatialBlend", {&flat});
        static auto closest = (void (*)(Object*, float))il::engine("UnityEngine.AudioSource::set_minDistance");
        static auto widest = (void (*)(Object*, float))il::engine("UnityEngine.AudioSource::set_maxDistance");
        if (closest && widest) closest(source, 22), widest(source, 320);
    }
    il::call(fresh, "SetBaseVolume", {&flat}), il::call(fresh, "SetLoop", {&on});
    body.voice.set(fresh);
}

static void strike() {
    destroy(body.root);
    for (il::Held* h : {&body.rotor, &body.tail, &body.lamp, &body.light, &body.beam, &body.beacons[0], &body.beacons[1]}) h->set(nullptr);
    if (il::alive(body.voice.object)) il::call(body.voice.object, "Stop"), il::callStatic(unity("Object"), "Destroy", {il::call(body.voice.object, "get_gameObject")}, "Object");
    body.voice.set(nullptr);
    body.playing = false, body.blink = -1, body.haze = -1;
}

static bool stand() {
    if (il::alive(body.root.object)) return true;
    if (body.failed) return false;
    strike();
    Object* made = il::create(unity("GameObject"));
    bool ok = false;
    il::call(made, ".ctor", {il::str("leet helicopter")}, "String", &ok);
    if (!ok) return body.failed = true, false;
    body.root.set(made);
    Object *skin = places::paint("heli_hull"), *navy = places::paint("heli_navy"), *white = places::paint("heli_white"), *black = places::paint("heli_black"), *metal = places::paint("farm_steel"), *bulb = paint("neon-fff6dc", 0.9f);
    Object *red = paint("paint-5a0808", 0.8f), *blue = paint("paint-0a1a66", 0.8f);
    il::Held hull;
    bool all = part(hull, "hull", "heli/body.mesh", {skin, navy, white, paint("paint-07090b", 0.95f), black, metal, red, blue}, {}) && part(body.rotor, "rotor", "heli/rotor.mesh", {black, metal, white}, {0, 3, 0}) && part(body.tail, "tail", "heli/tail.mesh", {black, metal, white}, {0.28f, 2.22f, -6.12f}) && part(body.lamp, "lamp", "heli/lamp.mesh", {black, bulb}, {0, 0.42f, 1.55f}) && lampLight();
    hull.set(nullptr);
    for (int i = 0; i < 2 && all; i++) {
        Object* o = il::create(unity("GameObject"));
        il::call(o, ".ctor", {il::str("beacon")}, "String", &ok);
        Object* light = ok ? il::call(o, "AddComponent", {il::typeOf(unity("Light"))}, "Type") : nullptr;
        if (!il::alive(light)) continue;
        bool world = false;
        il::call(spotOf(o), "SetParent", {spotOf(made), &world}, "Transform,Boolean");
        Vec3 at{i ? -0.36f : 0.36f, 0.2f, 0.27f};
        float color[4] = {i ? 0.1f : 1, i ? 0.25f : 0.08f, i ? 1 : 0.06f, 1}, range = 30, dark = 0;
        il::call(spotOf(o), "set_localPosition", {&at});
        il::call(light, "set_color", {color}), il::call(light, "set_range", {&range}), il::call(light, "set_intensity", {&dark});
        body.beacons[i].set(light);
    }
    logf("heli: helicopter %s", all ? "ok" : "could not be made");
    if (!all) return strike(), body.failed = true, false;
    speak();
    return true;
}

static float night() {
    Object* time = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    return places::nightAt(il::value(il::call(time, "get_CurrentTime"), 1200));
}

static float topAt(float x, float z) {
    struct Hit { Vec3 at, normal; unsigned face; float distance; float uv[2]; int collider; } hit{};
    Vec3 from{x, 190, z}, down{0, -1, 0};
    float reach = 220;
    int mask = 1 | 1 << std::max(0, il::value(il::callStatic(unity("LayerMask"), "NameToLayer", {il::str("Terrain")}), 0)), ignore = 1;
    return il::value(il::callStatic(unity("Physics"), "Raycast", {&from, &down, &hit, &reach, &mask, &ignore}, "Vector3"), false) ? hit.at.y : -99;
}

static void scan() {
    roof = -99;
    float size = std::hypot(now.speed.x, now.speed.z), x = size > 1 ? now.speed.x / size : 0, z = size > 1 ? now.speed.z / size : 0;
    for (float ahead : {0.f, 12.f, 25.f, 45.f}) roof = std::max(roof, topAt(now.at.x + x * ahead, now.at.z + z * ahead));
    for (float side : {-9.f, 9.f}) roof = std::max(roof, topAt(now.at.x + z * side, now.at.z - x * side));
}

static void pose(float dark) {
    Object* t = spotOf(body.root.object);
    Vec3 at = vec(now.at);
    Quat turn = times(times(about(1, now.yaw), about(0, now.pitch)), about(2, -now.roll));
    il::call(t, "set_position", {&at}), il::call(t, "set_rotation", {&turn});
    Quat blades = about(1, angle), back = about(0, angle * 3.1f);
    il::call(spotOf(body.rotor.object), "set_localRotation", {&blades}), il::call(spotOf(body.tail.object), "set_localRotation", {&back});
    P goal = lampAt(focus, seen, clockNow);
    Vec3 from = places::vec(spotOf(body.lamp.object), "get_position"), way = vec(goal) - from;
    Quat aim = times(about(1, std::atan2(way.x, way.z)), about(0, std::atan2(-way.y, std::hypot(way.x, way.z))));
    il::call(spotOf(body.lamp.object), "set_rotation", {&aim});
    float away = std::clamp(std::hypot(std::hypot(way.x, way.z), way.y), 12.f, 95.f);
    float bright = now.stage == Stage::Leaving ? 0 : away * away * (seen ? 2.2f : 1.5f), off = 0, flash = 6 * (0.3f + dark);
    il::call(body.light.object, "set_intensity", {&bright});
    if (float haze = now.stage == Stage::Leaving ? 0 : 0.05f + 0.13f * dark; il::alive(body.beam.object) && std::fabs(haze - body.haze) > 0.01f) {
        body.haze = haze;
        il::write(body.beam.object, "intensityInside", haze), il::write(body.beam.object, "intensityOutside", haze);
        il::call(body.beam.object, "UpdateAfterManualPropertyChange");
    }
    int blink = int(clockNow * 2.6f) % 2;
    if (std::exchange(body.blink, blink) != blink)
        for (int i = 0; i < 2; i++)
            if (il::alive(body.beacons[i].object)) il::call(body.beacons[i].object, "set_intensity", {i == blink ? &flash : &off});
}

static void hum() {
    Object* v = body.voice.object;
    if (!il::alive(v)) return;
    Vec3 at = vec(now.at);
    float pitch = 1 + std::clamp(std::fabs(now.pitch) * 0.12f + std::fabs(now.roll) * 0.1f, 0.f, 0.08f);
    il::call(spotOf(v), "set_position", {&at}), il::call(v, "set_PitchMultiplier", {&pitch});
    if (!std::exchange(body.playing, true)) il::call(v, "Play");
}

static void spotLocal(const Frame& f, float dark) {
    Vec3 me = road::spotOf(f.player) + Vec3{0, 1, 0}, from = vec(now.at) + Vec3{0, 0.1f, 0};
    P lit = lampAt(focus, seen, clockNow);
    bool mine = crime::codeOf(f.player) == who;
    if (!mine) return void(seen = road::flat(from, vec(focus)) < 60);
    bool shown = dark < 0.5f || road::flat(me, vec(lit)) < 11;
    seen = now.stage != Stage::Leaving && shown && road::flat(from, me) < 75 && !road::blocked(from, me);
    static float caught = -99;
    if (seen && clockNow < caught) caught = -99;
    if (seen && clockNow - std::exchange(caught, clockNow) > 25) crime::tell(who, "The helicopter has you in its light. Get under a roof.");
    Object* crimes = il::get<Object*>(f.player, "CrimeData", nullptr);
    bool fresh = true;
    if (seen && il::alive(crimes) && il::value(il::call(crimes, "get_CurrentPursuitLevel"), 0) > 0) il::call(crimes, "RecordLastKnownPosition", {&fresh});
}

bool flying() { return now.stage != Stage::Off; }
void recall() { dismissed = true; }
bool call(const std::string& name, Vec3 at) {
    if (flying() || name.empty()) return false;
    focus = point(at), who = name, dismissed = false;
    now = start(focus, (float)(rand() % 628) / 100, at.y);
    logf("heli: on the way");
    return true;
}

static void hostBeat(float dt) {
    auto all = crime::suspects();
    bool on = crime::options.enabled && crime::options.heli;
    const crime::Suspect* most = nullptr;
    for (auto& s : all) {
        bool due = alarms[s.code].step(on && !s.away ? s.level : 0, dt);
        if (due && (!most || s.level > most->level)) most = &s;
    }
    auto known = [](const crime::Suspect& s) {
        Object* crimes = il::get<Object*>(s.player, "CrimeData", nullptr);
        return il::alive(crimes) ? il::value(il::call(crimes, "get_LastKnownPosition"), s.at) : s.at;
    };
    if (most && call(most->code, known(*most))) crime::tell(most->code, "A police helicopter is looking for you.");
    if (!flying()) return;
    const crime::Suspect* s = crime::suspectOf(all, who);
    if (!on || !s || !s->level || s->away) dismissed = true;
    else dismissed = false, focus = point(known(*s));
    watcher_ = road::watcher(vec(now.at));
}

static Class* lobbies() { return il::cls("Steamworks", "SteamMatchmaking"); }
static void share(float dt) {
    if ((shareWait += dt) < 1) return;
    shareWait = 0;
    uint64_t l = crime::lobby();
    if (!l) return void(sent.clear());
    std::string text = flying() ? pack({who, now, focus}) : "";
    if (text != sent && il::value(il::callStatic(lobbies(), "SetLobbyData", {&l, il::str(key), il::str(text)}), false)) sent = text;
}
static void hear(float dt) {
    age += dt;
    if ((shareWait += dt) < 0.25f) return;
    shareWait = 0;
    uint64_t l = crime::lobby();
    std::string text = l ? il::text(il::callStatic(lobbies(), "GetLobbyData", {&l, il::str(key)})) : "";
    if (text == sent) return;
    sent = text, age = 0;
    if (!unpack(text, told)) told = {}, now.stage = Stage::Off;
    else who = told.who, focus = told.focus;
}

static void forget() {
    strike();
    body.failed = false, now = {}, told = {}, who.clear(), sent.clear(), alarms.clear(), seen = dismissed = false;
    clockNow = tick_ = look = age = spot_ = shareWait = 0;
}

static void tick(const Frame& f) {
    if (!il::alive(f.player) || f.paused || f.dt <= 0) return;
    clockNow += f.dt;
    if (f.host) {
        if ((tick_ += f.dt) > 0.25f) hostBeat(std::exchange(tick_, 0.f));
        if (flying() && (look += f.dt) > 0.2f) look = 0, scan();
        fly(now, {focus, roof, watcher_, !dismissed}, f.dt);
        share(f.dt);
    } else {
        hear(f.dt);
        if (told.flight.stage != Stage::Off) follow(now, told.flight, age, f.dt);
    }
    if (!flying()) {
        if (body.root.object) strike(), logf("heli: gone");
        return;
    }
    if (!stand()) return;
    static float dark, darkWait;
    if ((darkWait -= f.dt) <= 0) darkWait = 2, dark = night();
    if ((spot_ += f.dt) > 0.3f) spot_ = 0, spotLocal(f, dark);
    angle = std::remainder(angle + f.dt * 41, 6.2831853f);
    pose(dark), hum();
}

static void enter(const Frame&) { forget(); }
static void leave() { forget(); }
}

extern const Module heliModule;
const Module heliModule{.name = "Police helicopter", .enter = heli::enter, .tick = heli::tick, .leave = heli::leave};
