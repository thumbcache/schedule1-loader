#include "module.hpp"
#include "places.hpp"
#include "places_build.hpp"
#include "servers.hpp"
#include "style.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>

namespace places {
namespace fs = std::filesystem;
struct Plate { float angle = 0, rest = 0; bool up = true; };
struct Board { bool on = false; float ready = 0, left = 0; int score = 0, hits = 0, shown = 0, best = 0, last = -1; float after = 0; };

struct State {
    Place place;
    Built built;
    Round round;
    std::vector<Plate> plates;
    std::vector<il::Held> clangs;
    il::Held voice, player;
    Object* pressed = nullptr;
    Vec3 eye, look;
    bool world = false, checked = false, nearby = false;
    float after = 0;
};

static State& state = *new State;
static Place &data = *new Place, &yard = *new Place;
static Built& yardBuilt = *new Built;
static bool loaded, yardLoaded, yardUp, yardChecked;
static std::atomic<bool> enabled{true};
static std::mutex lock;
static Board board;

static fs::path optionFile() { return fs::path(gameDir()) / L"leet-places.ini"; }

static void save() { std::ofstream(optionFile()) << "enabled=" << enabled << '\n'; }

static void load() {
    std::ifstream options(optionFile());
    for (std::string line; std::getline(options, line);)
        if (line == "enabled=0") enabled = false;
    fs::path folder = fs::path(gameDir()) / L"leet-assets" / L"places";
    std::ifstream in(folder / L"range.txt"), more(folder / L"yard.txt");
    loaded = in && parse(in, data);
    yardLoaded = more && parse(more, yard);
    logf("places: %s, %d bays", yardLoaded ? yard.name.c_str() : "yard.txt is missing or damaged", (int)yard.bays.size());
    logf("places: %s, %d plates, %d solids, %d lamps", loaded ? data.name.c_str() : "range.txt is missing or damaged", (int)data.targets.size(), (int)data.solids.size(), (int)data.lamps.size());
}

static std::vector<bool> standing() {
    std::vector<bool> up;
    for (auto& p : state.plates) up.push_back(p.up);
    return up;
}

static int layerMask() {
    static int mask;
    if (mask) return mask;
    for (const char* name : {"Player", "NPC", "Vehicle"}) {
        int layer = il::value(il::callStatic(il::cls("UnityEngine", "LayerMask"), "NameToLayer", {il::str(name)}), -1);
        if (layer >= 0) mask |= 1 << layer;
    }
    return mask;
}

static bool someoneAhead(Vec3 from, Vec3 way) {
    int mask = layerMask(), ignoreTriggers = 1;
    if (!mask) return true;
    Vec3 side{way.z, 0, -way.x}, start = from + way * 0.6f;
    for (float x : {0.f, -0.5f, 0.5f})
        for (float y : {0.f, -0.5f, 0.5f}) {
            Vec3 end = from + way * 24 + side * x + Vec3{0, y, 0};
            if (il::value(il::callStatic(il::cls("UnityEngine", "Physics"), "Linecast", {&start, &end, &mask, &ignoreTriggers}, "Vector3"), true)) return true;
        }
    return false;
}

static bool quietShot(int kind, Object* source) {
    if (kind != 1 || !state.built.done || !state.round.on || state.round.ready > 0) return false;
    Object* own = il::alive(state.player.object) ? il::call(state.player.object, "get_gameObject") : nullptr;
    bool mine = own && source && il::nativePtr(own) == il::nativePtr(source);
    bool steered = false;
    Shot s{true, mine, true, steered, toLocal(state.place, spot(state.eye)), wayToLocal(state.place, spot(state.look))};
    return hushed(state.place, standing(), s) && !someoneAhead(state.eye, state.look);
}

static void lookNow() {
    Object* camera = il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerCamera"));
    Object* t = transformOf(camera);
    if (t) state.eye = vec(t, "get_position"), state.look = vec(t, "get_forward");
}

bool hush(int kind, Object* source) {
    if (kind != 1 || !state.round.on) return false;
    lookNow();
    return quietShot(kind, source);
}

static void findClangs() {
    static const char* names[] = {"Metal impact 1", "Metal impact 2", "Metal impact 3"};
    Object* found = il::callStatic(il::cls("UnityEngine", "Resources"), "FindObjectsOfTypeAll", {il::typeOf(il::cls("UnityEngine", "AudioClip"))}, "Type");
    for (Object* clip : il::array(found)) {
        std::string name = il::alive(clip) ? il::text(il::call(clip, "get_name")) : "";
        if (std::find(std::begin(names), std::end(names), name) != std::end(names)) state.clangs.emplace_back().set(clip);
    }
    logf("places: %d plate sounds", (int)state.clangs.size());
}

static void clang(Vec3 at) {
    static int turn;
    if (state.clangs.empty()) return;
    Object* clip = state.clangs[turn++ % state.clangs.size()].object;
    if (!il::alive(clip)) return;
    if (!il::alive(state.voice.object)) {
        Object* manager = il::singleton(il::cls("ScheduleOne.Audio", "AudioManager"));
        int kind = 2;
        float loud = 1;
        bool space = true;
        state.voice.set(manager ? il::call(manager, "CreateAudioSourceController", {&kind, clip, &loud, &space}) : nullptr);
    }
    Object* voice = state.voice.object;
    if (!il::alive(voice)) return;
    float pitch = 1.25f + 0.06f * (turn % 4);
    il::call(transformOf(voice), "set_position", {&at});
    il::call(voice, "SetClip", {clip});
    il::call(voice, "set_PitchMultiplier", {&pitch});
    il::call(voice, "Play");
}

static void knock(int i, bool mine) {
    Plate& p = state.plates[i];
    p.up = false, p.rest = 0;
    Spot middle = state.place.targets[i].at;
    middle.y += 0.7f;
    clang(vec(toWorld(state.place, middle)));
    if (mine) hit(state.round, i, state.place.targets[i].metres);
}

void shot(Vec3 from, Vec3 way, float range) {
    if (!state.built.done || !state.nearby) return;
    Spot start = toLocal(state.place, spot(from)), ahead = wayToLocal(state.place, spot(way));
    float distant = 0;
    int i = struck(state.place, standing(), start, ahead, 0.02f, distant);
    if (i < 0 || distant > range) return;
    Vec3 end = from + way * std::max(0.f, distant - 0.2f), begin = from + way * 0.3f, gap = from - state.eye;
    int mask = ~(1 << 2), ignoreTriggers = 1;
    if (distant > 0.6f && il::value(il::callStatic(il::cls("UnityEngine", "Physics"), "Linecast", {&begin, &end, &mask, &ignoreTriggers}, "Vector3"), false)) return;
    knock(i, gap.x * gap.x + gap.y * gap.y + gap.z * gap.z < 2.2f * 2.2f && inStall(state.place, toLocal(state.place, spot(state.eye))));
}

static void pay() {
    if (state.round.on) return weapons::say("Your round is still running.");
    Object* bank = il::singleton(il::cls("ScheduleOne.Money", "MoneyManager"));
    float cash = bank ? il::value(il::call(bank, "get_cashBalance"), 0.f) : 0;
    if (cash < fee) return weapons::say("You need $" + std::to_string(fee) + " in cash.");
    game::addCash(-(float)fee);
    begin(state.round, (int)state.plates.size(), GetTickCount());
    logf("places: round started");
}

static void watchButton() {
    Object* manager = il::singleton(il::cls("ScheduleOne.Interaction", "InteractionManager"));
    Object* used = manager ? il::call(manager, "get_InteractedObject") : nullptr;
    if (used == state.pressed) return;
    state.pressed = used;
    if (used && used == state.built.prompt.object) pay();
}

std::vector<Bay> bays() {
    std::vector<Bay> out;
    if (!enabled || !yardBuilt.done) return out;
    for (auto& b : yard.bays) out.push_back({vec(toWorld(yard, b.at)), yard.yaw + b.yaw});
    return out;
}

Object* yardPrompt() { return yardBuilt.done && il::alive(yardBuilt.prompt.object) ? yardBuilt.prompt.object : nullptr; }

static void freeMe(const Frame& f, const Place& place) {
    Vec3 feet = il::value(il::call(transformOf(f.player), "get_position"), Vec3{});
    Object* body = il::get<Object*>(f.move, "Controller", nullptr);
    if (il::alive(body)) feet.y = vec(transformOf(body), "get_position").y - il::value(il::call(body, "get_height"), 1.8f) / 2;
    Spot better;
    if (!stuck(place, toLocal(place, spot(feet)), better)) return;
    game::teleport(vec(toWorld(place, better)));
    logf("places: moved you out of a solid part");
}

static void swingPlates(float dt) {
    for (size_t i = 0; i < state.plates.size(); i++) {
        Plate& p = state.plates[i];
        if (state.round.on) p.up = state.round.up[i] > 0;
        else if (!p.up && (p.rest += dt) > 4) p.up = true;
        float want = p.up ? 0 : 84, was = p.angle, speed = p.up ? 260 : 620;
        p.angle += std::clamp(want - p.angle, -speed * dt, speed * dt);
        if (p.angle != was) tilt(state.built, (int)i, p.angle);
    }
}

static void playRound(float dt) {
    if (state.round.on && !inStall(state.place, toLocal(state.place, spot(state.eye)))) {
        state.after += dt;
        if (state.after > 6) state.round.on = false, state.after = 0, weapons::say("You left the range, so the round is over.");
    } else state.after = 0;
    if (!step(state.round, dt)) return;
    for (auto& p : state.plates) p.up = false, p.rest = 2;
    weapons::say("Round over. " + std::to_string(state.round.score) + " points, best " + std::to_string(state.round.best) + ".");
    logf("places: round over, %d points, %d of %d plates", state.round.score, state.round.hits, state.round.shown);
}

static void showBoard() {
    const Round& r = state.round;
    std::lock_guard g(lock);
    board = {r.on, r.ready, r.left, r.score, r.hits, r.shown, r.best, r.last, 0};
}

static void close() {
    remove(yardBuilt);
    remove(state.built);
    yardUp = yardChecked = false;
    state.voice.set(nullptr), state.player.set(nullptr);
    for (auto& c : state.clangs) c.set(nullptr);
    state = {};
    std::lock_guard g(lock);
    board = {};
}

static void enter(const Frame&) {
    close();
    state.world = loaded;
    state.place = data;
    yardUp = yardLoaded;
}

static void lampsNow() {
    static DWORD last;
    if (GetTickCount() - last < 500) return;
    last = GetTickCount();
    Object* time = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    float dark = nightAt(time ? il::value(il::call(time, "get_CurrentTime"), 1200) : 1200);
    if (state.built.done) lamps(state.place, state.built, dark);
    if (yardBuilt.done) lamps(yard, yardBuilt, dark);
}

static void raiseYard(const Frame& f) {
    if (!yardUp || (state.world && !state.built.done)) return;
    if (!yardBuilt.done) {
        buildStep(yard, yardBuilt);
        if (yardBuilt.failed) return yardUp = false, remove(yardBuilt), logf("places: %s could not be built", yard.name.c_str());
        if (yardBuilt.done) logf("places: %s is up", yard.name.c_str());
        return;
    }
    if (!yardChecked) yardChecked = true, freeMe(f, yard);
}

static void tick(const Frame& f) {
    if (!enabled) {
        if (state.built.step || yardBuilt.step) close(), state.world = loaded, state.place = data, yardUp = yardLoaded;
        return;
    }
    raiseYard(f);
    lampsNow();
    if (!state.world) return;
    if (state.player.object != f.player) state.player.set(f.player);
    if (!state.built.done) {
        buildStep(state.place, state.built);
        if (state.built.failed) return state.world = false, remove(state.built), logf("places: %s could not be built", state.place.name.c_str());
        if (!state.built.done) return;
        state.plates.assign(state.built.plates.size(), {});
        findClangs();
        logf("places: %s is up", state.place.name.c_str());
    }
    if (!state.checked) state.checked = true, freeMe(f, state.place);
    lookNow();
    Spot me = toLocal(state.place, spot(state.eye));
    state.nearby = me.x * me.x + me.z * me.z < 90 * 90;
    if (!state.nearby) return;
    watchButton();
    playRound(f.dt);
    swingPlates(f.dt);
    showBoard();
}

static void draw() {
    using namespace ui;
    Board b;
    {
        std::lock_guard g(lock);
        b = board;
    }
    if (!b.on) return;
    G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    Slot s = slot("range", ui::Place::Top, {330 * G, 74 * G}, 40);
    if (!s) return;
    ImDrawList* d = hudBox(s);
    auto put = [&](float x, const char* name, const std::string& value) {
        hudText(d, {s.at.x + x * G, s.at.y + 18 * G}, name, 14, 0xBCBCBC, 0.5f);
        hudText(d, {s.at.x + x * G, s.at.y + 46 * G}, value, 24, 0xFFFFFF, 0.5f);
    };
    put(60, b.ready > 0 ? "Starts in" : "Time", std::to_string(int(b.ready > 0 ? b.ready : b.left) + 1));
    put(165, "Points", std::to_string(b.score));
    put(270, "Hits", std::to_string(b.hits) + " / " + std::to_string(b.shown));
    endHudBox();
}

static void settings() {
    bool on = enabled;
    if (ui::gameTick("Shooting range and car yard on the map", on)) enabled = on, save();
}

static void demo() {
    std::lock_guard g(lock);
    board = {true, 0, 27.4f, 165, 11, 14, 210, -1, 0};
}
}

extern const Module placesModule{.name = "Places", .load = places::load, .enter = places::enter, .tick = places::tick, .leave = places::close, .draw = places::draw, .settings = places::settings, .demo = places::demo};
