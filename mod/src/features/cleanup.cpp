#include "cleanup.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include "style.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>

namespace cleanup {
static constexpr int perFrame = 8;

static std::atomic<int> dropMinutes{30}, litterMinutes{15}, dropMost{48}, litterMost{1000}, rate{100};
static std::atomic<bool> dirty{false};

struct Seen { float born; unsigned pass; };
struct State {
    Object* camera = nullptr;
    il::Held view;
    std::unordered_map<int, Seen> litter;
    std::vector<Eye> eyes;
    std::vector<il::Held> owned;
    Cursor cursor;
    double clock = 0;
    unsigned pass = 0, removed = 0;
    DWORD looked = 0, listed = 0;
};
static State& state = *new State;

Options options() { return {dropMinutes, litterMinutes, dropMost, litterMost, rate}; }
static void apply(const Options& o) { dropMinutes = o.dropMinutes, litterMinutes = o.litterMinutes, dropMost = o.dropMost, litterMost = o.litterMost, rate = o.rate; }

static std::filesystem::path optionFile() { return std::filesystem::path(gameDir()) / L"leet-cleanup.ini"; }
static void load() {
    std::ifstream f(optionFile());
    std::stringstream text;
    text << f.rdbuf();
    apply(decode(text.str()));
}
static void save() {
    std::ofstream f(optionFile());
    f << encode(options());
}

static Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }
static Vec3 positionOf(Object* o) { return il::value(il::call(transformOf(o), "get_position"), Vec3{}); }
static bool flag(Object* o, const char* getter) { return il::value(il::call(o, getter), false); }

static Eye eyeAt(Vec3 at, Vec3 look) { return {{at.x, at.y, at.z}, {look.x, look.y, look.z}}; }

static Vec3 forward(Quat q) { return {2 * (q.x * q.z + q.w * q.y), 2 * (q.y * q.z - q.w * q.x), 1 - 2 * (q.x * q.x + q.y * q.y)}; }

static void lookAround() {
    if (GetTickCount() - state.looked < 100) return;
    state.looked = GetTickCount();
    state.eyes.clear();
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &all);
    for (Object* p : il::list(all)) {
        if (!il::alive(p)) continue;
        state.eyes.push_back(eyeAt(il::value(il::call(p, "get_PlayerBasePosition"), Vec3{}), {}));
        Vec3 at = il::value(il::call(p, "get_CameraPosition"), Vec3{});
        Quat turn = il::value(il::call(p, "get_CameraRotation"), Quat{});
        if (at.x || at.y || at.z) state.eyes.push_back(eyeAt(at, forward(turn)));
    }
    if (Object* camera = transformOf(state.view.object))
        state.eyes.push_back(eyeAt(il::value(il::call(camera, "get_position"), Vec3{}), il::value(il::call(camera, "get_forward"), Vec3{})));
}

static void forgetOwned() {
    for (auto& p : state.owned) p.set(nullptr);
    state.owned.clear();
}

static void listOwned() {
    if (state.listed && GetTickCount() - state.listed < 2000) return;
    state.listed = GetTickCount();
    forgetOwned();
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.Property", "Property"), "Properties", &all);
    for (Object* p : il::list(all))
        if (il::alive(p) && il::get<bool>(p, "<IsOwned>k__BackingField", false)) state.owned.emplace_back().set(p);
}

static bool inOwned(Vec3 at) {
    listOwned();
    for (auto& p : state.owned)
        if (il::alive(p.object) && il::value(il::call(p.object, "DoBoundsContainPoint", {&at}), false)) return true;
    return false;
}

bool owned(Vec3 at) { return inOwned(at); }

bool sheltered(Vec3 at) {
    lookAround();
    float point[3] = {at.x, at.y, at.z};
    Facts facts;
    facts.watched = state.eyes.empty() || watched(point, state.eyes);
    facts.owned = !facts.watched && owned(at);
    return sheltered(facts);
}

static bool removable(Object* item) {
    Facts facts;
    facts.bag = il::isA(item, il::cls("ScheduleOne.Trash", "TrashBag"));
    facts.carried = flag(item, "IsBeingDragged");
    facts.special = !il::get<bool>(item, "_canGoInTrashContainer", true);
    return !sheltered(facts) && !sheltered(positionOf(item));
}

static Object* manager() { return il::singleton(il::cls("ScheduleOne.Trash", "TrashManager")); }

static void destroy(Object* trash, Object* item, int id) {
    il::call(trash, "DestroyTrash", {item}, "TrashItem");
    state.litter.erase(id);
    state.removed++;
}

static int idOf(Object* item) { return il::value(il::call(item, "GetInstanceID"), 0); }

static void forgetGone() {
    std::erase_if(state.litter, [](auto& entry) { return state.pass - entry.second.pass > 1; });
    state.pass++;
    if (state.removed) logf("cleanup: removed %u pieces of litter, %d tracked", state.removed, (int)state.litter.size());
    state.removed = 0;
}

static void litter() {
    Object* trash = manager();
    Object* list = trash ? il::get<Object*>(trash, "_trashItems", nullptr) : nullptr;
    if (!list) return;
    auto count = [&] { return il::value(il::call(list, "get_Count"), 0); };
    auto at = [&](int i) { return il::call(list, "get_Item", {&i}); };
    auto expire = [&](int i) {
        Object* item = at(i);
        if (!il::alive(item)) return false;
        int id = idOf(item);
        Seen& seen = state.litter.try_emplace(id, Seen{(float)state.clock, state.pass}).first->second;
        seen.pass = state.pass;
        if (!expired((float)state.clock - seen.born, litterMinutes) || !removable(item)) return false;
        int before = count();
        destroy(trash, item, id);
        return count() < before;
    };
    auto trim = [&](int i) {
        Object* item = at(i);
        if (!il::alive(item) || !removable(item)) return false;
        int before = count();
        destroy(trash, item, idOf(item));
        return count() < before;
    };
    if (sweep(state.cursor, litterMost, perFrame, count, expire, trim)) forgetGone();
}

using Amount = void (*)(Object*, int, const Method*);
using Event = void (*)(Object*, const Method*);
static Amount originalGenerator, originalVolume;
static Event originalSpawner;

static float roll() { return std::rand() / (RAND_MAX + 1.f); }

static void onGenerator(Object* self, int count, const Method* method) {
    Object* made = il::get<Object*>(self, "generatedTrash", nullptr);
    int room = il::get<int>(self, "MaxTrashCount", count) - (made ? il::value(il::call(made, "get_Count"), 0) : 0);
    int wanted = scaled(count, rate, roll(), room);
    if (wanted > 0) originalGenerator(self, wanted, method);
}

static void onVolume(Object* self, int count, const Method* method) {
    int wanted = scaled(count, rate, roll(), count * 2);
    if (wanted > 0) originalVolume(self, wanted, method);
}

static void onSpawner(Object* self, const Method* method) {
    for (int i = scaled(1, rate, roll(), 2); i > 0; i--) originalSpawner(self, method);
}

template <class F> static void hook(const char* type, const char* name, int argc, F replacement, F& original) {
    Method* method = il::method(il::cls("ScheduleOne.Trash", type), name, argc);
    if (!method || !il::detour(il::code(method), (void*)replacement, (void**)&original)) logf("cleanup: %s.%s could not be hooked", type, name);
}

static void hooks() {
    static bool done;
    if (done) return;
    done = true;
    hook("TrashGenerator", "GenerateTrash", 1, &onGenerator, originalGenerator);
    hook("TrashGenerationVolume", "Generate", 1, &onVolume, originalVolume);
    hook("TrashSpawnVolume", "SleepStart", 0, &onSpawner, originalSpawner);
}

static void reset() {
    forgetOwned();
    state.view.set(nullptr);
    state = {};
}

static void enter(const Frame&) {
    hooks();
    reset();
}

static bool saving() {
    Object* saves = il::singleton(il::cls("ScheduleOne.Persistence", "SaveManager"));
    return !saves || il::get<bool>(saves, "<IsSaving>k__BackingField", true);
}

static void tick(const Frame& f) {
    if (dirty.exchange(false)) save();
    if (f.camera != state.camera) state.camera = f.camera, state.view.set(f.camera);
    if (!f.host || f.paused || saving()) return;
    state.clock += f.dt;
    litter();
}

static void row(const char* label, std::atomic<int>& value, const std::vector<int>& choices, int fallback, const char* unit, const char* zero) {
    std::vector<std::string> names;
    for (int c : choices) names.push_back(!c && zero ? zero : std::to_string(c) + unit);
    int pick = indexOf(choices, value, fallback);
    if (ui::gameDropdown(label, names, pick) && pick >= 0 && pick < (int)choices.size()) value = choices[pick], dirty = true;
}

static void settings() {
    Options d;
    row("Dropped items clear after", dropMinutes, times, d.dropMinutes, " minutes", "Never");
    row("Litter clears after", litterMinutes, times, d.litterMinutes, " minutes", "Never");
    row("Most dropped items", dropMost, dropCounts, d.dropMost, "", nullptr);
    row("Most litter", litterMost, litterCounts, d.litterMost, "", nullptr);
    row("New litter", rate, rates, d.rate, " %", nullptr);
    ui::hintText("The host's choices count. Dropped items say on them when they clear soon. Nothing is cleared in your properties, near you or in view.");
}
}

extern const Module cleanupModule;
const Module cleanupModule = {.name = "Cleanup", .load = cleanup::load, .save = cleanup::save, .enter = cleanup::enter, .tick = cleanup::tick, .leave = cleanup::reset, .settings = cleanup::settings};
