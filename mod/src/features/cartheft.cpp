#include "cartheft.hpp"
#include "breakin.hpp"
#include "breakin_car.hpp"
#include "camera_cast.hpp"
#include "car_extra.hpp"
#include "cardoors.hpp"
#include "cars.hpp"
#include "club_door.hpp"
#include "crime.hpp"
#include "frame.hpp"
#include "game_prompt.hpp"
#include "loot_core.hpp"
#include "module.hpp"
#include "moves.hpp"
#include "police.hpp"
#include "raid_road.hpp"
#include "robbery.hpp"
#include "servers.hpp"
#include "style.hpp"
#include "weapons.hpp"
#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <utility>

namespace cartheft {
enum class Stage { Free, Force, Latch, Pull, Climb, Inside };
static constexpr const char* const stageNames[] = {"free", "forcing the door", "opening the door", "pulling the driver out", "climbing in", "inside"};
struct Mine { il::Held car; Wiring wiring; Alarm alarm; bool open = false, runs = false; float price = 0; };
struct State {
    std::vector<std::unique_ptr<Mine>> cars;
    std::set<Object*> kept, police;
    il::Held near_, clip, voice;
    nights::Prompt prompt;
    Target target = Target::None;
    Stage stage = Stage::Free;
    Mine* job = nullptr;
    float wait = 0, beat = 0, keptWait = 99, blink = 0, askWait = 0;
    bool looking = false, sounding = false, pressed = false, braked = false, acted = false, swung = false, stood = false;
    breakin::Job motion;
    robbery::loot::Pull tug;
    bool still = false, free = false, bar = false;
    int motions = 0;
    int pulse = 0, asked = 0;
    std::map<uint64_t, int> heard;
};
static State& s = *new State;
static std::mutex lock;
static View& shared = *new View;
static std::atomic<bool> enabled{true}, dirty{false}, holding{false}, panel{false};
static std::atomic<int> picked{-1};
static constexpr const char* askKey = "leet.theft";

void pick(int wire) { picked = wire; }
void hold(bool on) { holding = on; }
void stopLooking() { panel = false; }
bool busy() { return s.stage != Stage::Free; }

static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-cartheft.ini"; }
static void load() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);)
        if (line.rfind("on=", 0) == 0) enabled = line != "on=0";
}
static void save() { std::ofstream(file()) << "on=" << enabled << '\n'; }

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Object* spotOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }
static Object* driverOf(Object* car) {
    for (Object* n : il::array(il::call(car, "get_OccupantNPCs")))
        if (il::alive(n)) return n;
    return nullptr;
}
static Mine* mineOf(Object* car) {
    for (auto& m : s.cars)
        if (m->car.object == car) return m.get();
    return nullptr;
}
static Mine& note(Object* car) {
    if (Mine* m = mineOf(car)) return *m;
    auto m = std::make_unique<Mine>();
    m->car.set(car), m->price = il::value(il::call(car, "get_VehiclePrice"), 0.f);
    m->wiring = wiring((unsigned)GetTickCount() | 1u, m->price);
    s.cars.push_back(std::move(m));
    return *s.cars.back();
}

static void learnKept() {
    s.kept.clear(), s.police.clear();
    Class* drives = il::cls("ScheduleOne.NPCs.Schedules", "NPCSignal_DriveToCarPark");
    for (Object* o : drives ? il::array(il::callStatic(unity("Resources"), "FindObjectsOfTypeAll", {il::typeOf(drives)}, "Type")) : std::vector<Object*>{})
        if (Object* v = il::get<Object*>(o, "Vehicle", nullptr)) s.kept.insert(v);
    Class* stations = il::cls("ScheduleOne.Map", "PoliceStation");
    for (Object* o : stations ? il::array(il::callStatic(unity("Resources"), "FindObjectsOfTypeAll", {il::typeOf(stations)}, "Type")) : std::vector<Object*>{})
        for (Object* v : il::array(il::get<Object*>(o, "PoliceVehicles", nullptr))) s.police.insert(v);
}

static Vec3 doorOf(Object* car) {
    Object* entry = il::call(car, "get_driverEntryPoint");
    Vec3 at = il::alive(entry) ? il::value(il::call(entry, "get_position"), Vec3{}) : road::spotOf(car);
    Vec3 body = road::spotOf(car);
    return {at.x + (body.x - at.x) * 0.35f, body.y + 0.95f, at.z + (body.z - at.z) * 0.35f};
}

static Sight sightOf(Object* car, Vec3 me) {
    Sight v;
    if (!(v.alive = il::alive(car))) return v;
    Mine* m = mineOf(car);
    v.owned = il::value(il::call(car, "get_IsPlayerOwned"), true), v.kept = s.kept.count(car) > 0;
    v.police = s.police.count(car) > 0;
    v.player = il::value(il::call(car, "get_CurrentPlayerOccupancy"), 0) > 0;
    v.driver = driverOf(car) != nullptr, v.mine = m && m->open;
    v.speed = road::speedOf(car), v.away = road::flat(doorOf(car), me);
    return v;
}

static bool driverSide(Object* car, Vec3 me) {
    use::V to = use::turn(use::inverse(camera::quat(camera::transformOf(car), "get_rotation")), use::V{me.x, me.y, me.z} - camera::vec(camera::transformOf(car), "get_position"));
    return to.x < -0.35f;
}

static Object* clip() {
    if (il::alive(s.clip.object)) return s.clip.object;
    static auto construct = (Object * (*)()) il::engine("UnityEngine.AudioClip::Construct_Internal");
    static auto shape = (void (*)(Object*, Object*, int, int, int, bool))il::engine("UnityEngine.AudioClip::CreateUserSound");
    static auto write = (bool (*)(Object*, Object*, int, int))il::engine("UnityEngine.AudioClip::SetData");
    std::ifstream in(std::filesystem::path(gameDir()) / L"leet-assets" / L"cartheft" / L"alarm.snd", std::ios::binary);
    char mark[4] = {};
    uint32_t rate = 0, count = 0;
    in.read(mark, 4), in.read((char*)&rate, 4), in.read((char*)&count, 4);
    if (!in || memcmp(mark, "LSND", 4) || rate < 8000 || rate > 48000 || count < 1000 || count > 600000) return nullptr;
    std::vector<int16_t> data(count);
    in.read((char*)data.data(), (std::streamsize)count * 2);
    Object* made = in && construct && shape && write ? construct() : nullptr;
    if (!il::alive(made)) return nullptr;
    shape(made, il::str("leet car alarm"), (int)count, 1, (int)rate, false);
    Object* wave = il::newArray(il::cls("System", "Single"), count);
    if (!wave) return nullptr;
    float* to = (float*)((char*)wave + 0x20);
    for (uint32_t i = 0; i < count; i++) to[i] = data[i] / 32768.f;
    if (!write(made, wave, (int)count, 0)) return nullptr;
    int keep = 32;
    il::call(made, "set_hideFlags", {&keep});
    return s.clip.set(made), made;
}

static void silence() {
    if (il::alive(s.voice.object)) il::call(s.voice.object, "Stop"), il::callStatic(unity("Object"), "Destroy", {il::call(s.voice.object, "get_gameObject")}, "Object");
    s.voice.set(nullptr), s.sounding = false;
}
static void ring(Vec3 at) {
    if (!il::alive(s.voice.object)) {
        Object *manager = il::singleton(il::cls("ScheduleOne.Audio", "AudioManager")), *sound = clip();
        int kind = 2;
        float loud = 0.8f, flat = 1;
        bool on = true;
        Object* fresh = manager && sound ? il::call(manager, "CreateAudioSourceController", {&kind, sound, &loud, &on}) : nullptr;
        if (!il::alive(fresh)) return;
        if (Object* source = il::get<Object*>(fresh, "_audioSource", nullptr); il::alive(source)) il::call(source, "set_spatialBlend", {&flat});
        il::call(fresh, "SetBaseVolume", {&loud}), il::call(fresh, "SetLoop", {&on});
        s.voice.set(fresh);
    }
    il::call(spotOf(s.voice.object), "set_position", {&at});
    if (!std::exchange(s.sounding, true)) il::call(s.voice.object, "Play");
}

static void lamps(Object* car, bool on) {
    Object* l = il::alive(car) ? il::get<Object*>(car, "lights", nullptr) : nullptr;
    if (il::alive(l)) il::call(l, "set_HeadlightsOn", {&on});
}

static void tell(Vec3 at, int stars, bool seen) { crime::report({crime::Kind::Robbery, at, stars, seen ? 0.f : 3.f, seen, 0}); }

static void own(Object* car, bool host) {
    if (!il::alive(car)) return;
    bool yes = true;
    if (host) road::keep(car), il::call(car, "SetIsPlayerOwned", {nullptr, &yes}), market::stolen(car);
    logf("cartheft: %s is %s", il::text(il::call(car, "get_VehicleCode")).c_str(), il::value(il::call(car, "get_IsPlayerOwned"), false) ? "yours now" : host ? "still not yours" : "asked for");
}

static void drag(Object* car) {
    Object* driver = driverOf(car);
    bool town = !traffic::dragOut(car) && driver;
    if (town) il::call(driver, "ExitVehicle");
    road::halt(car);
}

static void ask(const char* what, Object* car) {
    uint64_t l = crime::lobby();
    int id = il::value(il::call(car, "get_ObjectId"), -1);
    if (!l || id < 0) return;
    std::string text = std::to_string(++s.asked) + " " + what + " " + std::to_string(id);
    il::callStatic(il::cls("Steamworks", "SteamMatchmaking"), "SetLobbyMemberData", {&l, il::str(askKey), il::str(text)});
}
static std::vector<Object*> everyCar() {
    Object* m = il::singleton(il::cls("ScheduleOne.Vehicles", "VehicleManager"));
    return il::list(m ? il::get<Object*>(m, "AllVehicles", nullptr) : nullptr);
}
static Object* playerNear(Object* car) {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &all);
    for (Object* p : il::list(all))
        if (il::alive(p) && road::flat(road::spotOf(p), road::spotOf(car)) < 7) return p;
    return nullptr;
}
static void answer(float dt) {
    if ((s.askWait += dt) < 0.5f) return;
    s.askWait = 0;
    uint64_t l = crime::lobby();
    Class* steam = il::cls("Steamworks", "SteamMatchmaking");
    int count = l ? il::value(il::callStatic(steam, "GetNumLobbyMembers", {&l}), 0) : 0;
    uint64_t self = l ? il::value(il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID"), uint64_t(0)) : 0;
    for (int i = 0; i < count; i++) {
        uint64_t who = il::value(il::callStatic(steam, "GetLobbyMemberByIndex", {&l, &i}), uint64_t(0));
        if (!who || who == self) continue;
        std::string text = il::text(il::callStatic(steam, "GetLobbyMemberData", {&l, &who, il::str(askKey)}));
        int number = 0, id = -1;
        char what[8] = {};
        if (sscanf(text.c_str(), "%d %7s %d", &number, what, &id) != 3) continue;
        auto [it, first] = s.heard.try_emplace(who, number);
        if (first || it->second == number) continue;
        it->second = number;
        for (Object* car : everyCar()) {
            if (!il::alive(car) || il::value(il::call(car, "get_ObjectId"), -1) != id) continue;
            if (s.kept.count(car) || s.police.count(car) || il::value(il::call(car, "get_IsPlayerOwned"), true) || !playerNear(car)) break;
            if (!strcmp(what, "drag")) drag(car);
            else if (!strcmp(what, "own")) own(car, true);
            break;
        }
    }
}

static void find(const Frame& f, float dt) {
    if ((s.keptWait += dt) > 45) s.keptWait = 0, learnKept();
    Vec3 me = road::spotOf(f.player);
    Object* best = nullptr;
    Target what = Target::None;
    float away = 9;
    for (Object* car : everyCar()) {
        if (!il::alive(car) || road::flat(road::spotOf(car), me) > 6) continue;
        Sight v = sightOf(car, me);
        if (Target t = targetOf(v); t != Target::None && v.away < away) away = v.away, what = t, best = car;
    }
    if (best != s.near_.object) s.near_.set(best);
    s.target = what;
}

static void sit(Mine& m) {
    bool ok = false;
    il::call(m.car.object, "EnterVehicle", {}, nullptr, &ok);
    logf("cartheft: getting in %s", ok ? "ok" : "failed");
}

void forced(Object* car) {
    if (il::alive(car)) note(car).open = true;
}

static void look(bool can) {
    if (s.still != can) return;
    s.still = !can;
    Object* view = il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerCamera"));
    if (il::alive(view)) il::call(view, "SetCanLook", {&can});
}

breakin::Job doorJob(Object* car, breakin::Kind kind, float seconds) {
    if (!il::alive(car) || kind == breakin::Kind::None) return {};
    std::string code = cars::extra::codeOf(car);
    const cars::Skin* skin = cars::skinOf(car);
    auto side = breakin::sideOf(skin ? code : il::text(il::get<Object*>(car, "vehicleCode", nullptr)), code);
    if (!side) return logf("cartheft: no measures for %s", code.c_str()), breakin::Job{};
    Object* root = camera::transformOf(car);
    use::Place at{camera::vec(root, "get_position"), camera::quat(root, "get_rotation")};
    if (skin) at.at = at.at + use::turn(at.facing, {0, cars::raisedOf(*skin), 0});
    breakin::Job job = breakin::carJob(kind, *side, at, moves::feetNow().y);
    job.seconds = seconds;
    return job;
}

static void start(Stage stage, breakin::Kind kind, float seconds) {
    s.stage = stage, s.wait = 0, s.acted = false, s.motions++, s.tug = {}, s.free = false;
    look(stage != Stage::Force);
    s.motion = doorJob(s.job->car.object, kind, seconds);
    logf("cartheft: %s, %s", stageNames[(int)stage], s.motion.kind == breakin::Kind::None ? "without a pose" : "with a pose");
}
static float shareNow() { return s.stage == Stage::Force ? s.tug.share : s.motion.seconds > 0 ? std::min(1.f, s.wait / s.motion.seconds) : 0; }
static void keepMoving() {
    if (s.motion.kind == breakin::Kind::None) return;
    breakin::Hold h;
    h.verb = "theft", h.n = s.motions, h.seconds = s.motion.seconds, h.share = shareNow(), h.job = s.motion, h.firm = true, h.car = s.job->car.object;
    if (s.wait <= h.seconds + 0.1f || s.stage == Stage::Force) breakin::hold(h);
}

static void tug(const Frame& f) {
    Vec2 mouse = il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_MouseDelta"), Vec2{});
    robbery::loot::pull(s.tug, s.bar ? "carpry" : "carforce", mouse.x, mouse.y, f.dt);
    s.motion.own = s.motion.kind == breakin::Kind::Tug, s.motion.press = s.tug.lean;
}

static std::string lineNow() {
    if (s.stage == Stage::Force) return robbery::loot::pullLine(s.bar ? "carpry" : "carforce", s.tug.share).text;
    return s.stage == Stage::Latch ? "Opening the door" : s.stage == Stage::Pull ? "Dragging the driver out" : s.stage == Stage::Climb ? "Getting in" : "";
}
static void latch() { start(Stage::Latch, breakin::Kind::Unlatch, breakin::unlatchTime); }
static void climb() { start(Stage::Climb, s.swung ? breakin::Kind::Climb : breakin::Kind::None, s.swung ? breakin::climbTime : 0.5f); }

static void pullOut(const Frame& f) {
    Object* car = s.job->car.object;
    if (f.host) drag(car);
    s.job->open = true, s.job->runs = true, s.job->wiring.part = Part::Running;
    tell(road::spotOf(car), 2, false);
}

static bool useDown() {
    int use = 10;
    return il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "GetButton", {&use}), false);
}

static const char* left(const Frame& f) {
    if (!useDown()) s.free = true;
    Object* car = s.job->car.object;
    if (s.stood && !moves::free()) return "the player fell, was hurt or got in a car";
    if (road::flat(doorOf(car), road::spotOf(f.player)) > 3.6f) return "too far from the door";
    if (il::value(il::call(car, "get_CurrentPlayerOccupancy"), 0) > 0) return "a player sits in it";
    return s.stage == Stage::Force && s.free && useDown() ? "let go" : nullptr;
}

static void stopped(const Frame& f, const char* why) {
    logf("cartheft: stopped while %s after %.1f s, %s", stageNames[(int)s.stage], s.wait, why);
    look(true), gameprompt::step(f, "", false, 0);
    s.stage = Stage::Free, s.job = nullptr;
}

static void working(const Frame& f) {
    Mine& m = *s.job;
    Object* car = m.car.object;
    if (const char* why = left(f)) return stopped(f, why);
    if (s.stage == Stage::Force) tug(f);
    keepMoving();
    gameprompt::step(f, lineNow(), false, shareNow());
    if (s.stage == Stage::Force && s.tug.share >= 1) m.open = true, trip(m.alarm, armed(m.price, (unsigned)rand())), latch();
    else if (s.stage == Stage::Latch) {
        if (s.wait >= breakin::unlatchPull && !std::exchange(s.acted, true)) s.swung = cardoor::open(car, cardoor::driver, true), logf("cartheft: the door %s", s.swung ? "swings" : "stays shut");
        if (s.wait < breakin::unlatchTime) return;
        if (!driverOf(car)) return climb();
        if (!f.host) ask("drag", car);
        start(Stage::Pull, s.swung ? breakin::Kind::Drag : breakin::Kind::None, breakin::dragTime);
    } else if (s.stage == Stage::Pull) {
        if (s.wait >= breakin::dragPull && !std::exchange(s.acted, true)) pullOut(f);
        if (s.wait >= breakin::dragTime && (!driverOf(car) || s.wait > 5)) climb();
    } else if (s.stage == Stage::Climb && s.wait > (s.swung ? breakin::climbTime : 0.5f)) sit(m), s.stage = Stage::Inside, s.wait = 0;
}

static void act(const Frame& f) {
    Object* car = s.near_.object;
    Mine& m = note(car);
    s.job = &m, s.stood = moves::free(), s.swung = cardoor::openness(car, cardoor::driver) > 0.5f;
    if (s.target == Target::Driver && f.host) road::halt(car);
    if (s.target == Target::Door) s.bar = robbery::barInBag(), start(Stage::Force, s.bar ? breakin::Kind::Pry : breakin::Kind::Tug, s.bar ? 2.5f : 4.5f);
    else if (s.target == Target::Sit && s.swung) climb();
    else latch();
}

static void brake(Object* car, bool on) {
    float none = 0;
    il::write(car, "overrideControls", on), il::write(car, "handbrakeOverride", on), il::write(car, "throttleOverride", none);
    s.braked = on;
}

static void inside(const Frame& f, Mine& m, float dt) {
    Object* car = m.car.object;
    if (s.wait < 6 && !il::value(il::call(car, "get_LocalPlayerIsInVehicle"), false)) return;
    if (!il::value(il::call(car, "get_LocalPlayerIsInVehicle"), false)) {
        if (s.braked) brake(car, false);
        panel = false, s.stage = Stage::Free, s.job = nullptr;
        return;
    }
    s.wait = 9;
    cardoor::open(car, cardoor::driver, false);
    if (m.runs) {
        if (s.braked) brake(car, false);
        if (!il::value(il::call(car, "get_IsPlayerOwned"), true)) f.host ? own(car, true) : ask("own", car);
        s.stage = Stage::Free, s.job = nullptr, panel = false;
        return;
    }
    brake(car, true);
    if (m.wiring.part == Part::Fried) {
        if (!panel) return;
        if ((s.blink += dt) > 1.4f) panel = false, weapons::say("The wiring is burnt. This car is not going anywhere.");
        return;
    }
    if (!s.looking) s.looking = true, panel = true, s.blink = 0;
    if (!panel) {
        bool down = useDown();
        gameprompt::show(f, f.covered ? "" : "Look at the wires", 0);
        if (down && !s.pressed) panel = true, gameprompt::show(f, "", 0);
        s.pressed = down;
        return;
    }
    int wire = picked.exchange(-1), before = m.wiring.misses;
    if (wire >= 0) touch(m.wiring, wire);
    bool caught = crank(m.wiring, holding, dt);
    if (m.wiring.misses != before) s.pulse++, trip(m.alarm, armed(m.price, (unsigned)rand()));
    if (caught) m.runs = true, weapons::say("It runs. The police know this car, get it painted.");
}

static void tick(const Frame& f) {
    if (dirty.exchange(false)) save();
    if (!il::alive(f.player) || !il::alive(f.camera) || f.paused) return;
    float dt = std::min(f.dt, 0.1f);
    if (f.host) answer(dt);
    std::erase_if(s.cars, [](auto& m) {
        bool gone = !il::alive(m->car.object) && m.get() != s.job;
        if (gone) m->car.set(nullptr);
        return gone;
    });
    Mine* loud = nullptr;
    for (auto& m : s.cars) {
        if (!il::alive(m->car.object)) continue;
        bool before = m->alarm.on();
        if (hearing(m->alarm, m->runs, dt)) tell(road::spotOf(m->car.object), 1, false);
        if (m->alarm.on()) loud = m.get();
        else if (before) lamps(m->car.object, m->runs);
    }
    if (loud) {
        ring(road::spotOf(loud->car.object));
        lamps(loud->car.object, std::fmod(loud->alarm.ringing, 0.84f) > 0.42f);
    } else if (s.sounding) silence();
    s.wait += dt;
    if (s.job && !il::alive(s.job->car.object)) look(true), s.job = nullptr, s.stage = Stage::Free, panel = false, s.braked = false, logf("cartheft: the car is gone");
    if (s.stage == Stage::Free) {
        bool can = enabled && !f.covered && !nights::talking(f) && !il::value(il::call(f.player, "get_IsInVehicle"), false) && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 1) == 0;
        if (!can) s.target = Target::None;
        else if ((s.beat += dt) > 0.15f) find(f, s.beat), s.beat = 0;
        bool near_ = can && s.target != Target::None && il::alive(s.near_.object), right = near_ && driverSide(s.near_.object, road::spotOf(f.player)), show = near_ && (right || s.target == Target::Door);
        if (show && !il::alive(s.prompt.root.object)) s.prompt.make("car door", doorOf(s.near_.object), {1.1f, 1.1f, 1.1f}, 2.8f);
        s.prompt.show(show);
        if (show) {
            s.prompt.at = doorOf(s.near_.object);
            il::call(spotOf(s.prompt.root.object), "set_position", {&s.prompt.at});
            int state = right ? 0 : 3;
            s.prompt.say(!right ? "The driver's door is on the other side" : s.target == Target::Driver ? "Pull the driver out" : s.target == Target::Sit ? "Get in" : "Force the door");
            il::call(s.prompt.interact.object, "SetInteractableState", {&state});
            if (s.prompt.used(f) && right) s.looking = false, act(f), s.prompt.show(false);
        }
    } else if (s.job && s.stage == Stage::Inside) inside(f, *s.job, dt);
    else if (s.job) working(f);
    std::lock_guard g(lock);
    shared.shown = panel;
    if (s.job) shared.wiring = s.job->wiring, shared.alarm = s.job->alarm.ringing;
    shared.pulse = s.pulse;
}

static void leave() {
    look(true), silence(), s.prompt.remove();
    Object* keep = s.clip.object;
    s.clip.set(nullptr);
    for (auto& m : s.cars) m->car.set(nullptr);
    s.near_.set(nullptr), s.cars.clear(), s.kept.clear(), s.police.clear(), s.heard.clear();
    s.job = nullptr, s.stage = Stage::Free, s.target = Target::None, s.keptWait = 99, s.braked = s.looking = false;
    s.clip.set(keep), panel = false, picked = -1, holding = false;
    std::lock_guard g(lock);
    shared = {};
}

static void draw() {
    static float shown;
    View v;
    {
        std::lock_guard g(lock);
        v = shared;
    }
    shown += ((v.shown ? 1.f : 0.f) - shown) * std::min(1.f, ImGui::GetIO().DeltaTime * 13);
    if (!v.shown && shown < 0.01f) return void(shown = 0);
    ui::G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    wirePanel(v, shown);
}

static void settings() {
    bool on = enabled;
    if (ui::gameTick("Stealing cars", on)) enabled = on, dirty = true;
    ui::hintText("Pull drivers out, force doors and start the engine with the wires. Expensive cars have an alarm.");
}
static bool covers() { return panel; }
static void close() { panel = false; }

static void demo() {
    static std::string way = [] {
        char text[16] = "";
        GetEnvironmentVariableA("LEET_CARTHEFT", text, sizeof text);
        return std::string(text);
    }();
    static bool begun;
    if (way.empty()) return;
    std::lock_guard g(lock);
    Wiring& w = shared.wiring;
    if (!std::exchange(begun, true)) {
        shared.shown = true, panel = true, w = wiring(7, 40000);
        if (way == "start") {
            for (Colour c : {w.power, w.hot})
                for (int i = 0; i < wires; i++)
                    if (w.order[(size_t)i] == c) touch(w, i);
            w.spin = w.catchAt * 0.7f, shared.alarm = 12;
        }
    }
    shared.shown = panel;
    int wire = picked.exchange(-1), before = w.misses;
    if (wire >= 0) touch(w, wire);
    shared.pulse += w.misses != before;
}
}

extern const Module carTheftModule;
const Module carTheftModule{.name = "Stealing cars", .load = cartheft::load, .save = cartheft::save, .tick = cartheft::tick, .leave = cartheft::leave, .draw = cartheft::draw, .settings = cartheft::settings, .covers = cartheft::covers, .close = cartheft::close, .demo = cartheft::demo};
