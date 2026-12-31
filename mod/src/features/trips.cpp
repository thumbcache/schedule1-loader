#include "trips.hpp"
#include "trips_adding.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>

namespace trips {
Options opt;

static std::mutex lock;
static Trip trip;
static std::atomic<bool> clearWanted{false};
static bool demo;

static const char* const label = "leettrip";
static constexpr int priority = 7, above = 1000000;

struct Applied {
    float yaw = 0, pitch = 0, volume = 0, beat = 1, speed = 1, push = 0, nextPush = 0, nextStumble = 0;
    bool muffled = false;
};
static Applied did;

static float strength() { return std::clamp(opt.strength.load() / 100, 0.f, 1.f); }
static Vec3 vec(Object* t, const char* getter) { return il::value(il::call(t, getter), Vec3{}); }
static bool flag(Object* o, const char* field) { return il::get<bool>(o, field, false); }
static Object* transformOf(Object* o) {
    Object* t = il::alive(o) ? il::call(o, "get_transform") : nullptr;
    return il::alive(t) ? t : nullptr;
}

static void told(const char* what, bool ok) {
    static std::vector<std::string> known;
    if (std::find(known.begin(), known.end(), what) != known.end()) return;
    known.push_back(what);
    logf("trips: %s %s", what, ok ? "ok" : "failed");
}

static void smoother(Object* owner, const char* field, float value, bool on) {
    Object* s = il::get<Object*>(owner, field, nullptr);
    int rank = above;
    if (!s) return;
    if (on) il::call(s, "AddOverride", {&value, &rank, il::str(label)});
    else il::call(s, "RemoveOverride", {il::str(label)});
}

static float beneath(Object* owner, const char* field, float fallback) {
    int best = -1;
    for (Object* o : il::list(il::get<Object*>(il::get<Object*>(owner, field, nullptr), "overrides", nullptr))) {
        int rank = il::get<int>(o, "Priority", 0);
        if (rank > best && il::text(il::get<Object*>(o, "Label", nullptr)) != label) best = rank, fallback = il::get<float>(o, "Value", fallback);
    }
    return fallback;
}

static void heartbeat(Object* camera, float volume, float beat) {
    if (volume < 0.04f) volume = 0;
    if (Object* sound = volume > 0 ? il::get<Object*>(camera, "HeartbeatSoundController", nullptr) : nullptr; il::alive(sound)) {
        volume = 1 - (1 - volume) * (1 - std::clamp(beneath(sound, "_volumeController", 0), 0.f, 1.f));
        beat = std::clamp(beat * beneath(sound, "_pitchController", 1), 0.6f, 1.7f);
    }
    bool same = volume > 0 ? std::fabs(volume - did.volume) < 0.03f && std::fabs(beat - did.beat) < 0.04f : did.volume <= 0;
    if (same) return;
    Object* sound = il::get<Object*>(camera, "HeartbeatSoundController", nullptr);
    if (!il::alive(sound)) return told("heartbeat", false);
    smoother(sound, "_volumeController", volume, volume > 0);
    smoother(sound, "_pitchController", beat, volume > 0);
    did.volume = volume, did.beat = beat;
    told("heartbeat", true);
}

static void distort(bool on) {
    float time = 3;
    bool ok = false;
    if (Object* audio = il::singleton(il::cls("ScheduleOne.Audio", "AudioManager"))) il::call(audio, "SetDistorted", {&on, &time}, nullptr, &ok);
    if (Object* music = il::singleton(il::cls("ScheduleOne.Audio", "MusicManager"))) il::call(music, "SetMusicDistorted", {&on, &time});
    told("muffled sound", ok);
}

static void sound(Object* player, bool muffled) {
    if (adding::muffles(player)) {
        did.muffled = false;
        return;
    }
    if (muffled != did.muffled) distort(muffled);
    did.muffled = muffled;
}

static void pace(Object* move, float speed) {
    if (std::fabs(speed - 1) < 0.015f) speed = 1;
    if (speed == did.speed || (speed != 1 && std::fabs(speed - did.speed) < 0.02f)) return;
    Object* stack = il::get<Object*>(move, "MoveSpeedMultiplierStack", nullptr);
    if (!stack) return told("walking speed", false);
    if (did.speed != 1) il::call(stack, "Remove", {il::str(label)});
    did.speed = 1;
    if (speed == 1) return;
    int mode = 2, order = priority;
    bool ok = false;
    Object* entry = il::create(il::nested(il::cls("ScheduleOne.Tools", "FloatStack"), "StackEntry"));
    if (entry) il::call(entry, ".ctor", {il::str(label), &speed, &mode, &order}, nullptr, &ok);
    if (ok) il::call(stack, "Add", {entry}, nullptr, &ok);
    if (ok) did.speed = speed;
    told("walking speed", ok);
}

static void drift(const Frame& f, float yaw, float pitch) {
    bool look = !f.covered && !f.paused && flag(f.camera, "<CanLook>k__BackingField") && !flag(f.camera, "<transformOverriden>k__BackingField") && !flag(f.camera, "<FreeCamEnabled>k__BackingField") &&
                !flag(f.camera, "<ViewingAvatar>k__BackingField") && !il::get<Object*>(f.camera, "focusRoutine", nullptr) && il::get<int>(f.camera, "<CameraMode>k__BackingField", 0) == 0;
    if (!look) return;
    float most = 4 * f.dt, dy = std::clamp(yaw - did.yaw, -most, most), dp = std::clamp(pitch - did.pitch, -most, most);
    if (std::fabs(dy) + std::fabs(dp) < 0.0002f) return;
    Object *eye = transformOf(f.camera), *body = transformOf(f.player);
    if (!eye || !body) return;
    Vec3 b = vec(body, "get_eulerAngles"), e = vec(eye, "get_localEulerAngles");
    float up = std::remainder(e.x, 360.f);
    if (std::fabs(up) > 80) dp = 0;
    b.y += dy, e.x = up + dp;
    il::call(body, "set_eulerAngles", {&b});
    il::call(eye, "set_localEulerAngles", {&e});
    did.yaw += dy, did.pitch += dp;
}

static void stagger(const Frame& f, float side, float stumble) {
    if (std::fabs(side) < 0.08f && stumble <= 0) return;
    if (f.covered || f.paused || f.seconds < did.nextPush || il::get<Object*>(f.move, "<CurrentVehicle>k__BackingField", nullptr)) return;
    if (!il::value(il::call(f.move, "get_CanMove"), false) || il::value(il::call(f.camera, "get_ActiveUIElementCount"), 1) || flag(f.player, "<IsSkating>k__BackingField")) return;
    if (il::get<Object*>(f.move, "<CurrentLadder>k__BackingField", nullptr) || flag(f.move, "<IsRagdolled>k__BackingField") || !flag(f.player, "<IsGrounded>k__BackingField")) return;
    if (std::hypot(il::get<float>(f.move, "horizontalAxis", 0), il::get<float>(f.move, "verticalAxis", 0)) < 0.2f) return;
    float left = il::get<float>(f.move, "residualVelocityTimeRemaining", 0), force = il::get<float>(f.move, "residualVelocityForce", 0), lasts = 0.4f;
    if (left > 0 && force != did.push) return;
    Object* body = transformOf(f.player);
    if (!body) return;
    Vec3 way = vec(body, "get_right") * (side < 0 ? -1.f : 1.f);
    did.push = std::fabs(side) * 0.9f, did.nextPush = f.seconds + 0.12f;
    if (stumble > 0.1f && f.seconds > did.nextStumble) {
        if (did.nextStumble > 0) did.push = 1.2f + 1.3f * stumble, did.nextPush = f.seconds + 0.5f, lasts = 0.5f;
        did.nextStumble = f.seconds + 6 + float(std::rand() % 700) / 100;
    }
    bool ok = false;
    il::call(f.move, "SetResidualVelocity", {&way, &did.push, &lasts}, nullptr, &ok);
    told("drifting steps", ok);
}

static Eye eyeOf(Object* camera) {
    Eye e;
    Object* t = transformOf(il::get<Object*>(camera, "Camera", nullptr));
    if (t) e = {vec(t, "get_position"), vec(t, "get_right"), vec(t, "get_up"), vec(t, "get_forward")};
    return e;
}

static bool over(Object* player) {
    Object* health = il::get<Object*>(player, "Health", nullptr);
    bool dead = il::alive(health) && !il::get<bool>(health, "<IsAlive>k__BackingField", true);
    return dead || flag(player, "<IsSleeping>k__BackingField") || flag(player, "<IsArrested>k__BackingField");
}

static bool needsEyes(const Frame& f) {
    Object* crime = il::get<Object*>(f.player, "CrimeData", nullptr);
    return il::get<Object*>(f.move, "<CurrentVehicle>k__BackingField", nullptr) || flag(f.player, "<IsSkating>k__BackingField") || (il::alive(crime) && il::value(il::call(crime, "get_CurrentPursuitLevel"), 0) != 0);
}

static void apply(const Frame& f, const Body& b) {
    pace(f.move, b.speed);
    heartbeat(f.camera, b.heart, b.beat);
    sound(f.player, b.muffled);
    drift(f, b.yaw, b.pitch);
    stagger(f, b.drift, b.stumble);
}

static void enter(const Frame&) {
    adding::install();
    std::lock_guard g(lock);
    trip.clear();
    did = {};
    hide();
}

static void leave() {
    hide();
    adding::leave();
    if (did.muffled) distort(false);
    std::lock_guard g(lock);
    trip.clear();
    did = {};
}

static void tick(const Frame& f) {
    static bool active;
    bool wipe = clearWanted.exchange(false), idle;
    Screen screen;
    Body body;
    float clock;
    if (wipe) adding::sober(f.player);
    adding::tick(f);
    wipe |= adding::washed();
    {
        std::lock_guard g(lock);
        if (!trip.sober() && (wipe || over(f.player))) trip.clear();
        if (!f.paused) trip.step(f.dt);
        idle = trip.sober();
        screen = trip.screen(strength(), opt.gentle), body = trip.body(strength(), opt.gentle), clock = trip.now();
    }
    if (idle && !active) return;
    if (screen.black > 0.45f && needsEyes(f)) screen.black = 0.45f;
    if (screen.any()) show(screen, eyeOf(f.camera), clock);
    else hide();
    apply(f, body);
    active = !idle || std::fabs(did.yaw) + std::fabs(did.pitch) > 0.01f || did.volume > 0 || did.speed != 1 || did.muffled;
    if (!active) did = {};
}

static std::filesystem::path file() { return gameDir() + L"leet-trips.ini"; }

static void load() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        float v = (float)std::atof(line.c_str() + eq + 1);
        if (line.compare(0, eq, "strength") == 0) opt.strength = std::isfinite(v) ? std::clamp(v, 0.f, 100.f) : 100;
        if (line.compare(0, eq, "gentle") == 0) opt.gentle = v != 0;
        if (line.compare(0, eq, "adds") == 0) opt.adds = v != 0;
    }
}

static void save() {
    std::ofstream f(file());
    f << "strength=" << opt.strength.load() << "\ngentle=" << (int)opt.gentle.load() << "\nadds=" << (int)opt.adds.load() << '\n';
}

static void settings() {
    using ui::G;
    static bool dirty;
    bool gentle = opt.gentle, adds = opt.adds;
    dirty |= ui::gameSlider("Effect strength", opt.strength, 0, 100, "%.0f%%");
    if (ui::gameTick("Reduce flashing and motion", gentle)) opt.gentle = gentle, dirty = true;
    ui::hintText("0% leaves only what changes your body. Reduced keeps the colors and removes pulses and strong warping.");
    if (ui::gameTick("Drug effects add up", adds)) opt.adds = adds, dirty = true;
    ui::hintText("On: a second product keeps the first one going. Off: the newest replaces it, as in the plain game.");
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos({p.x + 10 * G, p.y + 4 * G});
    if (ui::gameButton("Sober up now", {150 * G, 28 * G}, 0x707070, 0x4D4D4D, 14)) clearWanted = true;
    if (dirty && !ImGui::IsMouseDown(0)) save(), dirty = false;
}

struct Scene { const char* name; Kind kind; float power; };
static const Scene scenes[] = {
    {"weed", Kind::Weed, 1}, {"hash", Kind::Hash, 1}, {"cocaine", Kind::Cocaine, 1}, {"meth", Kind::Meth, 1}, {"mdma", Kind::Mdma, 1}, {"mushroom", Kind::Mushroom, 1},
    {"lsd", Kind::Lsd, 1}, {"ketamine", Kind::Ketamine, 1}, {"dmt", Kind::Dmt, 1}, {"drunk", Kind::Spirit, 1}};

static void startDemo() {
    static std::string wanted;
    static DWORD start, last;
    static int shown = -1;
    DWORD now = GetTickCount();
    if (!demo) {
        demo = true, start = last = now;
        if (const char* text = std::getenv("LEET_TRIPS")) wanted = text;
    }
    if (wanted.empty()) return;
    std::lock_guard g(lock);
    int count = 0, at = (now - start) / 1500;
    std::vector<std::pair<const Scene*, bool>> list;
    for (const Scene& s : scenes)
        if (wanted == "all" || wanted.find(s.name) != std::string::npos) list.push_back({&s, false}), list.push_back({&s, true});
    count = (int)list.size();
    if (!count) return;
    if (at != shown) {
        shown = at;
        auto [scene, high] = list[at % count];
        trip.clear();
        for (int i = 0; i < (high ? 4 : 1); i++) trip.take({scene->kind, Way::Joint, high ? 1.f : 0.45f, 1, ""});
        for (int i = 0; i < 95; i++) trip.step(1);
        if (scene->kind == Kind::Dmt) trip.clear(), trip.take({Kind::Dmt, Way::Vape, high ? 1.5f : 0.4f, 1, ""}), trip.step(1), trip.step(1), trip.step(1), trip.step(1), trip.step(1);
        logf("trips: showing %s %s", scene->name, high ? "high" : "low");
    }
    trip.step((now - last) / 1000.f);
    last = now;
    show(trip.screen(strength(), opt.gentle), Eye{{0, 1.7f, 0}}, trip.now());
}
}

namespace substances {
void hit(const Dose& dose) {
    std::lock_guard g(trips::lock);
    trips::trip.take(dose);
    logf("trips: hit kind %d strength %.2f amount %.1f", (int)dose.kind, dose.strength, dose.amount);
}
float level(Kind kind) {
    std::lock_guard g(trips::lock);
    return trips::trip.level(kind);
}
float drunk() {
    std::lock_guard g(trips::lock);
    return trips::trip.drunk();
}
}

extern const Module tripsModule;
const Module tripsModule = {
    .name = "Drugs and drinks",
    .load = trips::load,
    .save = trips::save,
    .enter = trips::enter,
    .tick = trips::tick,
    .leave = trips::leave,
    .settings = trips::settings,
    .demo = trips::startDemo,
};
