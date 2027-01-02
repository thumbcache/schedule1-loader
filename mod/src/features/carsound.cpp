#include "exhaust.hpp"
#include "carsound.hpp"
#include "carsound_core.hpp"
#include "cars.hpp"
#include "garage.hpp"
#include "module.hpp"
#include "revs.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>

namespace carsound {
static constexpr int most = 4, bangCount = 8, crackCount = 10, bangVoices = 6;
static constexpr float reach = 75;
enum Voice { EngineLow, EngineHigh, CoastLow, CoastHigh, Wind, Starter, Squeal, Howl, Scrub, Road, Wet, Coal, Spool, Release, Bang, Voices = Bang + bangVoices };

static std::atomic<bool> on{true}, dirty{false};
static std::atomic<float> loudness{1}, tyreLoud{1};

struct Clip { std::string file; il::Held held; };
struct Touch { Vec3 point, normal, forward, sideways; float force = 0, forwardSlip = 0, sidewaysSlip = 0; };
struct Speaker { il::Held held; int clip = -1; bool playing = false; };
struct Car {
    il::Held vehicle;
    std::vector<std::unique_ptr<il::Held>> muted;
    Speaker speakers[Voices];
    State state;
    const Engine* engine = nullptr;
    float last = 0, push = 0, slide = 0, top = 120;
    int gripless = 0, turn = 0, lastPop = -1;
    Vec3 at{};
};
static auto& loops = *new std::vector<Loop>;
static auto& clips = *new std::vector<std::unique_ptr<Clip>>;
static auto& cars_ = *new std::map<Object*, std::unique_ptr<Car>>;
static il::Held weather;
static size_t loaded;
static bool failed, listed;
static float look, rain;

static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-carsound.ini"; }
static std::filesystem::path folder() { return std::filesystem::path(gameDir()) / L"leet-assets" / L"carsound"; }
static void load() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);) {
        if (line.rfind("on=", 0) == 0) on = line != "on=0";
        if (line.rfind("loud=", 0) == 0) loudness = std::clamp((float)std::atof(line.c_str() + 5), 0.1f, 1.5f);
        if (line.rfind("tyres=", 0) == 0) tyreLoud = std::clamp((float)std::atof(line.c_str() + 6), 0.f, 1.5f);
    }
}
static void save() { std::ofstream(file()) << "on=" << on << "\nloud=" << loudness << "\ntyres=" << tyreLoud << '\n'; }

static Object* clipOf(const std::string& name) {
    static auto construct = (Object * (*)()) il::engine("UnityEngine.AudioClip::Construct_Internal");
    static auto shape = (void (*)(Object*, Object*, int, int, int, bool))il::engine("UnityEngine.AudioClip::CreateUserSound");
    static auto write = (bool (*)(Object*, Object*, int, int))il::engine("UnityEngine.AudioClip::SetData");
    std::ifstream in(folder() / (name + ".snd"), std::ios::binary);
    char mark[4] = {};
    uint32_t rate = 0, count = 0;
    in.read(mark, 4), in.read((char*)&rate, 4), in.read((char*)&count, 4);
    if (!in || memcmp(mark, "LSND", 4) || rate < 8000 || rate > 48000 || count < 1000 || count > 400000) return nullptr;
    std::vector<int16_t> data(count);
    in.read((char*)data.data(), (std::streamsize)count * 2);
    if (!in || !construct || !shape || !write) return nullptr;
    Object* clip = construct();
    if (!il::alive(clip)) return nullptr;
    shape(clip, il::str("leet " + name), (int)count, 1, (int)rate, false);
    Object* wave = il::newArray(il::cls("System", "Single"), count);
    if (!wave) return nullptr;
    float* to = (float*)((char*)wave + 0x20);
    for (uint32_t i = 0; i < count; i++) to[i] = data[i] / 32768.f;
    if (!write(clip, wave, (int)count, 0)) return nullptr;
    int keep = 32;
    il::call(clip, "set_hideFlags", {&keep});
    return clip;
}

static int clip(const std::string& name) {
    for (size_t i = 0; i < clips.size(); i++)
        if (clips[i]->file == name) return (int)i;
    return -1;
}

static bool warm() {
    if (failed) return false;
    if (!listed) {
        listed = true;
        std::ifstream in(folder() / L"engines.txt");
        std::stringstream all;
        all << in.rdbuf(), loops = readLoops(all.str());
        auto add = [](const std::string& name) { clips.push_back(std::make_unique<Clip>()), clips.back()->file = name; };
        for (auto& l : loops) add(l.file);
        for (auto& l : loops) add(l.file + "c");
        for (int i = 0; i < bangCount; i++) add("bang_" + std::to_string(i));
        for (int i = 0; i < crackCount; i++) add("crack_" + std::to_string(i));
        for (const char* name : {"release", "start", "wind", "squeal", "howl", "scrub", "road", "wet", "coal", "spool"}) add(name);
        failed = loops.empty();
        if (failed) logf("car sounds: no recordings found");
        return false;
    }
    if (loaded < clips.size()) {
        Object* made = clipOf(clips[loaded]->file);
        if (!made) return failed = true, logf("car sounds: %s could not be read", clips[loaded]->file.c_str()), false;
        clips[loaded++]->held.set(made);
        if (loaded == clips.size()) logf("car sounds: %d recordings ready, %d engine loops", (int)clips.size(), (int)loops.size());
        return false;
    }
    return true;
}

static void hush(Object* controller, bool quiet) {
    static auto mute = (void (*)(Object*, bool))il::engine("UnityEngine.AudioSource::set_mute");
    Object* source = il::alive(controller) ? il::get<Object*>(controller, "_audioSource", nullptr) : nullptr;
    if (mute && il::alive(source)) mute(source, quiet);
}

static std::vector<Object*> wheelsOf(Object* vehicle) {
    auto all = il::list(il::get<Object*>(vehicle, "<Wheels>k__BackingField", nullptr));
    std::erase_if(all, [](Object* w) { return !il::alive(w); });
    return all;
}

static void silence(Car& c) {
    for (auto& s : c.speakers) {
        if (!il::alive(s.held.object)) continue;
        if (s.playing) il::call(s.held.object, "Stop");
        Object* body = il::call(s.held.object, "get_gameObject");
        if (il::alive(body)) il::callStatic(il::cls("UnityEngine", "Object"), "Destroy", {body}, "Object");
        s.held.set(nullptr), s.playing = false;
    }
    for (auto& m : c.muted)
        if (il::alive(m->object)) hush(m->object, false);
    for (auto& m : c.muted) m->set(nullptr);
    c.muted.clear(), c.vehicle.set(nullptr);
}

static std::string codeOf(Object* vehicle) {
    std::string id = cars::styleOf(vehicle);
    return cars::find(id) ? id : il::text(il::get<Object*>(vehicle, "vehicleCode", nullptr));
}

static void take(Object* vehicle) {
    auto c = std::make_unique<Car>();
    c->vehicle.set(vehicle);
    auto hold = [&](Object* o) {
        if (!il::alive(o)) return;
        c->muted.push_back(std::make_unique<il::Held>()), c->muted.back()->set(o);
    };
    bool hidden = true;
    Object* sound = il::call(vehicle, "GetComponentInChildren", {il::typeOf(il::cls("ScheduleOne.Vehicles.Sound", "VehicleSound")), &hidden}, "Type,Boolean");
    if (il::alive(sound)) hold(il::get<Object*>(sound, "EngineIdleSource", nullptr)), hold(il::get<Object*>(sound, "EngineLoopSource", nullptr));
    for (Object* w : wheelsOf(vehicle)) hold(il::get<Object*>(w, "DriftAudioSource", nullptr));
    for (auto& m : c->muted) hush(m->object, true);
    c->engine = &engineOf(codeOf(vehicle));
    c->top = std::clamp(il::get<float>(vehicle, "TopSpeed", 120.f), 30.f, 500.f);
    c->last = il::value(il::call(vehicle, "get_Speed_Kmh"), 0.f);
    c->state.seed = (unsigned)(garage::numberOf(vehicle) * 7919 + 13);
    cars_[vehicle] = std::move(c);
}

static Object* speaker(Speaker& s, int first, bool loop, bool own) {
    if (il::alive(s.held.object)) return s.held.object;
    Object* manager = il::singleton(il::cls("ScheduleOne.Audio", "AudioManager"));
    int kind = 2;
    float loud = 1, flat = 1, doppler = own ? 0.f : 0.5f;
    bool space = true;
    Object* fresh = manager ? il::call(manager, "CreateAudioSourceController", {&kind, clips[first]->held.object, &loud, &space}) : nullptr;
    if (!il::alive(fresh)) return nullptr;
    if (Object* source = il::get<Object*>(fresh, "_audioSource", nullptr); il::alive(source)) {
        il::call(source, "set_spatialBlend", {&flat});
        static auto closest = (void (*)(Object*, float))il::engine("UnityEngine.AudioSource::set_minDistance");
        static auto widest = (void (*)(Object*, float))il::engine("UnityEngine.AudioSource::set_maxDistance");
        static auto shift = (void (*)(Object*, float))il::engine("UnityEngine.AudioSource::set_dopplerLevel");
        if (closest && widest) closest(source, 5), widest(source, reach + 15);
        if (shift) shift(source, doppler);
    }
    il::call(fresh, "SetBaseVolume", {&flat});
    il::call(fresh, "SetLoop", {&loop});
    s.held.set(fresh), s.clip = first, s.playing = false;
    return fresh;
}

static void run(Car& c, Voice voice, int which, float loud, float pitch, bool own) {
    Speaker& s = c.speakers[voice];
    loud *= loudness;
    if (which < 0 || loud < 0.004f) {
        if (s.playing && il::alive(s.held.object)) il::call(s.held.object, "Stop");
        s.playing = false;
        return;
    }
    Object* v = speaker(s, which, true, own);
    if (!v) return;
    if (s.clip != which) il::call(v, "SetClip", {clips[which]->held.object}), s.clip = which, s.playing = false;
    il::call(cars::transformOf(v), "set_position", {&c.at});
    il::call(v, "set_VolumeMultiplier", {&loud}), il::call(v, "set_PitchMultiplier", {&pitch});
    if (!s.playing) il::call(v, "Play"), s.playing = true;
}

static void once(Car& c, const Shot& shot, bool own) {
    bool pop = !shot.start && !shot.release;
    Voice voice = shot.start ? Starter : shot.release ? Release : (Voice)(Bang + c.turn++ % bangVoices);
    int of = shot.bang ? bangCount : crackCount, pick = (int)((c.state.seed >> 11) % of);
    if (pop && pick == c.lastPop) pick = (pick + 1) % of;
    if (pop) c.lastPop = pick;
    int which = shot.start ? clip("start") : shot.release ? clip("release") : clip((shot.bang ? "bang_" : "crack_") + std::to_string(pick));
    Speaker& s = c.speakers[voice];
    Object* v = which < 0 ? nullptr : speaker(s, which, false, own);
    if (!v) return;
    float loud = shot.loud * loudness, pitch = shot.pitch;
    il::call(cars::transformOf(v), "set_position", {&c.at});
    il::call(v, "SetClip", {clips[which]->held.object});
    il::call(v, "set_VolumeMultiplier", {&loud}), il::call(v, "set_PitchMultiplier", {&pitch});
    il::call(v, "Play"), s.clip = which;
}

static void burn(Object* vehicle, float much) {
    int count = 0;
    for (Object* w : il::array(il::get<Object*>(vehicle, "_driveWheels", nullptr))) {
        if (!il::alive(w) || count >= 4) continue;
        Touch hit = il::get<Touch>(w, "wheelData", Touch{});
        Vec3 at = hit.force > 0 ? hit.point : cars::position(cars::transformOf(w));
        exhaust::rubber(vehicle, count++, at.x, at.y + 0.06f, at.z, much);
    }
}

static void drive(Car& c, Object* mine, float dt) {
    Object* v = c.vehicle.object;
    bool own = v == mine;
    c.at = cars::position(cars::transformOf(v)), c.at.y += 0.4f;
    Input in;
    in.speed = il::value(il::call(v, "get_Speed_Kmh"), 0.f), in.top = c.top, in.dt = dt;
    in.running = own || il::value(il::call(v, "get_IsOccupied"), false);
    float gain = dt > 0 ? (std::fabs(in.speed) - std::fabs(c.last)) / dt : 0;
    c.last = in.speed, c.push += (std::clamp(gain, -40.f, 40.f) - c.push) * std::min(1.f, dt * 5);
    float foot = std::fabs(il::value(il::call(v, "get_currentThrottle"), 0.f));
    in.throttle = own ? foot : std::max(foot, std::clamp(0.15f + c.push / 14, 0.f, 1.f) * (std::fabs(in.speed) > 2 ? 1.f : 0.f));
    if (own) in.free = revs::held(v), in.throttle = in.free ? revs::foot(v) : foot;
    garage::Car work = garage::carOf(v);
    in.map = (Map)std::clamp(work.at(garage::Work::Ecu), 0, (int)Map::Count - 1), in.brake = il::value(il::call(v, "get_HandbrakeApplied"), false) || in.free, in.stage = work.at(garage::Work::Engine);
    for (auto& shot : step(c.state, *c.engine, in)) {
        once(c, shot, own);
        if (shot.flame > 0) exhaust::flame(v, shot.flame);
    }
    if (in.map == Map::Smoke) exhaust::soot(v, c.state.soot);
    else exhaust::haze(v, c.state.haze);
    if (own) revs::turning(v, c.state.rpm / c.engine->redline);
    float rubber = own ? revs::rubber(v) : std::clamp((c.push - 13) / 20, 0.f, 0.5f) * (std::fabs(in.speed) > 1 && std::fabs(in.speed) < 30 ? 1.f : 0.f);
    if (rubber > 0.02f) burn(v, rubber * (1 - 0.8f * std::min(1.f, rain * 2.5f)));
    Extra x = extraOf(c.state, *c.engine, in.map, in.stage);
    run(c, Coal, clip("coal"), x.coal, x.coalPitch, own);
    run(c, Spool, clip("spool"), x.spool, x.spoolPitch, own);

    Mix m = mixOf(loops, c.state, *c.engine);
    int even = m.low >= 0 && m.low % 2 == 0 ? m.low : m.high, odd = even == m.low ? m.high : m.low;
    bool lowEven = even == m.low;
    float evenLoud = lowEven ? m.lowLoud : m.highLoud, oddLoud = lowEven ? m.highLoud : m.lowLoud, evenPitch = lowEven ? m.lowPitch : m.highPitch, oddPitch = lowEven ? m.highPitch : m.lowPitch;
    float pull = own ? std::sin(m.pull * 1.5708f) : 1, coast = own ? std::cos(m.pull * 1.5708f) : 0;
    int shift = (int)loops.size();
    run(c, EngineLow, even, evenLoud * pull, evenPitch, own);
    run(c, EngineHigh, odd, oddLoud * pull, oddPitch, own);
    run(c, CoastLow, even < 0 ? -1 : even + shift, evenLoud * coast, evenPitch, own);
    run(c, CoastHigh, odd < 0 ? -1 : odd + shift, oddLoud * coast, oddPitch, own);
    run(c, Wind, clip("wind"), own ? windOf(in.speed) : 0, 0.85f + 0.3f * std::min(1.f, std::fabs(in.speed) / 220), own);

    int sliding = 0;
    float slide = 0;
    for (Object* w : wheelsOf(v)) {
        if (!il::get<bool>(w, "<IsDrifting>k__BackingField", false)) continue;
        Touch hit = il::get<Touch>(w, "wheelData", Touch{});
        float slip = hit.force > 0 ? slipOf(hit.sidewaysSlip, hit.forwardSlip) : 0.7f * std::clamp(il::get<float>(w, "<DriftIntensity>k__BackingField", 0.f), 0.f, 1.f);
        sliding += slip > 0, slide = std::max(slide, slip);
    }
    c.slide += (slide - c.slide) * std::min(1.f, dt * (slide > c.slide ? 9 : 5));
    c.gripless = sliding ? sliding : c.slide > 0.02f ? std::max(1, c.gripless) : 0;
    Tyres t = tyresOf(in.speed, c.slide, c.gripless, rain);
    for (float* v : {&t.squeal, &t.howl, &t.scrub}) *v *= tyreLoud * (own ? 1.f : 0.6f);
    run(c, Squeal, clip("squeal"), t.squeal, t.squealPitch, own);
    run(c, Howl, clip("howl"), t.howl, t.howlPitch, own);
    run(c, Scrub, clip("scrub"), t.scrub, 0.85f + 0.2f * c.slide, own);
    run(c, Road, clip("road"), t.road, t.roadPitch, own);
    run(c, Wet, clip("wet"), t.wet, t.wetPitch, own);
}

struct Act { std::unique_ptr<Car> car; float foot = 0, left = 0; };
static auto& acts = *new std::map<Object*, Act>;
void perform(Object* root, const std::string& code, float foot) {
    if (!on || loaded == 0 || loaded < clips.size()) return;
    if (!acts.count(root) && acts.size() >= 2) return;
    Act& a = acts[root];
    if (!a.car) {
        a.car = std::make_unique<Car>();
        a.car->vehicle.set(root), a.car->engine = &engineOf(code), a.car->state.seed = (unsigned)(acts.size() * 7919 + code.size() * 31 + 13);
    }
    a.foot = foot, a.left = 0.5f;
}

static void playActs(float dt) {
    std::erase_if(acts, [&](auto& one) {
        Act& a = one.second;
        bool gone = !il::alive(one.first) || ((a.left -= dt) < -2.5f && a.car->state.rpm <= 0) || a.left < -6;
        if (gone) silence(*a.car);
        return gone;
    });
    for (auto& [root, a] : acts) {
        Car& c = *a.car;
        c.at = cars::position(cars::transformOf(root)), c.at.y += 0.4f;
        Input in;
        in.dt = dt, in.running = a.left > 0, in.throttle = a.left > 0 ? a.foot : 0, in.free = in.brake = true, in.map = Map::Bangs, in.stage = 2;
        for (auto& shot : step(c.state, *c.engine, in)) once(c, shot, false);
        Mix m = mixOf(loops, c.state, *c.engine);
        int even = m.low >= 0 && m.low % 2 == 0 ? m.low : m.high, odd = even == m.low ? m.high : m.low;
        bool lowEven = even == m.low;
        run(c, EngineLow, even, lowEven ? m.lowLoud : m.highLoud, lowEven ? m.lowPitch : m.highPitch, false);
        run(c, EngineHigh, odd, lowEven ? m.highLoud : m.lowLoud, lowEven ? m.highPitch : m.lowPitch, false);
    }
}

static void readRain() {
    if (!il::alive(weather.object)) weather.set(il::singleton(il::cls("ScheduleOne.Weather", "EnvironmentManager")));
    Object* now = il::alive(weather.object) ? il::get<Object*>(weather.object, "_currentWeatherConditions", nullptr) : nullptr;
    rain = now ? std::max({il::get<float>(now, "Rainy", 0.f), il::get<float>(now, "Stormy", 0.f), il::get<float>(now, "Sleet", 0.f)}) : 0;
}

static void drop() {
    for (auto& [root, a] : acts) silence(*a.car);
    acts.clear();
    for (auto& [v, c] : cars_) silence(*c);
    cars_.clear();
}

static void choose(const Frame& f, Object* mine) {
    Vec3 ear = garage::placeOf(f.player);
    struct Close { Object* vehicle; float away; };
    std::vector<Close> found;
    for (Object* v : garage::vehicles()) {
        bool running = v == mine || il::value(il::call(v, "get_IsOccupied"), false);
        auto had = cars_.find(v);
        if (!running && (had == cars_.end() || had->second->state.rpm <= 0)) continue;
        float away = v == mine ? 0 : garage::apart(ear, garage::placeOf(v)) - (had != cars_.end() ? 6.f : 0.f);
        if (away < reach) found.push_back({v, away});
    }
    std::sort(found.begin(), found.end(), [](auto& a, auto& b) { return a.away < b.away; });
    if (found.size() > most) found.resize(most);
    std::erase_if(cars_, [&](auto& one) {
        if (il::alive(one.first) && std::any_of(found.begin(), found.end(), [&](auto& n) { return n.vehicle == one.first; })) return false;
        silence(*one.second);
        return true;
    });
    for (auto& n : found)
        if (!cars_.count(n.vehicle)) take(n.vehicle);
}

static void leave() { drop(), weather.set(nullptr), rain = 0; }

static void tick(const Frame& f) {
    if (dirty.exchange(false)) save();
    if (!on || !il::alive(f.player)) return void(cars_.empty() && acts.empty() ? void() : drop());
    if (!warm()) return;
    if (!f.paused) playActs(f.dt);
    Object* mine = f.move ? il::get<Object*>(f.move, "<CurrentVehicle>k__BackingField", nullptr) : nullptr;
    if (!il::alive(mine)) mine = nullptr;
    if ((look -= f.dt) <= 0 || (mine && !cars_.count(mine))) look = 0.4f, readRain(), choose(f, mine);
    for (auto& [v, c] : cars_)
        if (il::alive(v) && !f.paused) drive(*c, mine, f.dt);
}

float shifting(Object* vehicle) {
    auto found = cars_.find(vehicle);
    return !on || found == cars_.end() ? 0.f : std::clamp(found->second->state.shiftRest / 0.25f, 0.f, 1.f);
}

static void settings() {
    bool now = on;
    if (ui::gameTick("Recorded car sounds", now)) on = now, dirty = true;
    ui::hintText("Real engines, tyres and exhausts. Every car has its own. Marco sells ECU maps: crackle, flames and bangs, launch control on the handbrake, or a smoke map.");
    ui::hintText("Hold the brake and press the accelerator to rev without moving. Let go of the brake to launch.");
    float before = loudness;
    if (on && ui::gameSlider("Car sound volume", loudness, 0.1f, 1.5f, "%.1f"); loudness != before) dirty = true;
    float tyres = tyreLoud;
    if (on && ui::gameSlider("Tyre screech volume", tyreLoud, 0, 1.5f, "%.1f"); tyreLoud != tyres) dirty = true;
}
}

extern const Module carSoundModule;
const Module carSoundModule{.name = "Car sounds", .load = carsound::load, .save = carsound::save, .tick = carsound::tick, .leave = carsound::leave, .settings = carsound::settings};
