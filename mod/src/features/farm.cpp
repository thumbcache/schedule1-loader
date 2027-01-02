#include "farm.hpp"
#include "breakin.hpp"
#include "breakin_car.hpp"
#include "club_door.hpp"
#include "farm_core.hpp"
#include "fights_vault.hpp"
#include "frame.hpp"
#include "gangs.hpp"
#include "models.hpp"
#include "moves.hpp"
#include "places_build.hpp"
#include "police.hpp"
#include "weapons.hpp"
#include <map>
#include <array>
#include <cstdlib>
#include <utility>

namespace farm {
using places::transformOf;
static constexpr Vec3 middle{132.2f, 0.06f, -49.9f};
static constexpr float turn = -110, toRad = 3.14159265f / 180;
static constexpr const char* key = "leet.farm";
static constexpr const char* files[crops] = {"farm_snowleaf", "farm_nightbell", "farm_mistroot", "farm_suncap"};
static constexpr const char* shapes[crops] = {"snowleaf", "nightbell", "mistroot", "suncap"};
static constexpr int plants = 3;

struct Shape { il::Held object, near_, far_; int detail = -1; };
struct BedSpot { Shape box; std::array<Shape, plants> plant; int crop = -1; float size = -1; nights::Prompt prompt; Vec3 at; };
struct Site {
    il::Held root, light;
    Shape shed;
    std::array<BedSpot, beds> bed;
    nights::Prompt buy, seeds, bench;
    places::Built garden;
    bool cleared = false, up = false, failed = false;
    float glow = -1, wait = 0;
};
static Site& site = *new Site;
static Farm& state = *new Farm;
static std::string& sent = *new std::string;
static nights::Vault vault{L"leet-farm.ini", "farm"};
static float shareWait;
static int lastMinute = -1, seed, lastBatch = -1;
static bool host;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Vec3 world(float x, float y, float z) {
    float c = std::cos(turn * toRad), s = std::sin(turn * toRad);
    return {middle.x + x * c + z * s, y, middle.z - x * s + z * c};
}
static Quat facing(float degrees) { return {0, std::sin(degrees * toRad / 2), 0, std::cos(degrees * toRad / 2)}; }
static Vec3 bedAt(int i) { return {-3.15f + 2.1f * float(i % 4), 0, i < 4 ? 0.6f : 3.6f}; }
static constexpr float shedZ = -4.1f;

void worldOpened(const std::string& k, unsigned long long t) {
    state = {}, lastMinute = -1;
    vault.open(k, t, [](const std::string& text) { return unpack(text, state); });
    logf("farm: %s", state.owned ? "yours" : "for sale");
}
void beforeSave(const std::string& k, unsigned long long stamp, unsigned long long t) { vault.before(k, stamp, t, pack(state)); }
void afterSave(const std::string& k, unsigned long long t) { vault.after(k, t); }

static const garden::Plan& plan() {
    static const garden::Plan p = [] {
        garden::Plan made;
        for (auto [x, z] : {std::pair{-3.1f, 1.8f}, {1.2f, -0.6f}, {3.7f, 1.6f}, {-0.2f, -5.1f}}) {
            Vec3 at = world(x, 0, z);
            made.trees.push_back({at.x, at.z, 0, 0});
        }
        float c = std::cos(turn * toRad), s = std::sin(turn * toRad);
        for (float z = middle.z - 9; z < middle.z + 9; z += garden::deep) {
            float from = 1e9f, to = -1e9f;
            for (float x = middle.x - 9; x < middle.x + 9; x += 0.1f) {
                float dx = x - middle.x, dz = z - middle.z, lx = dx * c - dz * s, lz = dx * s + dz * c;
                if (std::fabs(lx) < 4.2f && lz > -5.8f && lz < 5) from = std::min(from, x), to = std::max(to, x);
            }
            if (to > from) made.grass.push_back({z, from, to});
        }
        return made;
    }();
    return p;
}

static float floorAt(Vec3 at) {
    struct { Vec3 point, normal; uint32_t face; float distance; float uv[2]; int32_t collider; int32_t spare[4]; } hit{};
    Vec3 from{at.x, 2.2f, at.z}, down{0, -1, 0};
    float range = 6;
    int mask = 1 | 1 << 24 | 1 << 15 | 1 << 18, solidOnly = 1;
    bool ok = il::value(il::callStatic(unity("Physics"), "Raycast", {&from, &down, &hit, &range, &mask, &solidOnly}, "Vector3,Vector3,RaycastHit,Single,Int32,QueryTriggerInteraction"), false);
    return ok && hit.normal.y > 0.6f ? hit.point.y : middle.y;
}
static float levelAt(float x, float z, float wide, float deep) {
    float low = 1e9f, high = -1e9f;
    for (float a : {-1.f, 0.f, 1.f})
        for (float b : {-1.f, 0.f, 1.f}) {
            float y = floorAt(world(x + a * wide, 0, z + b * deep));
            low = std::min(low, y), high = std::max(high, y);
        }
    return (low + high) / 2 - 0.02f;
}

static void destroy(Object* o) { if (il::alive(o)) il::callStatic(unity("Object"), "Destroy", {o}, "Object"); }
static void active(Object* o, bool on) { if (il::alive(o)) il::call(o, "SetActive", {&on}); }

static bool shape(Shape& s, const char* file, const std::vector<std::string>& paints, Vec3 at, float degrees) {
    Object* root = transformOf(site.root.object);
    std::vector<Object*> looks;
    for (auto& p : paints) looks.push_back(places::paint(p));
    for (auto* m : looks)
        if (!il::alive(m)) return logf("farm: a surface of %s is missing", file), false;
    bool ok = false, keep = false;
    Object* made = il::create(unity("GameObject"));
    il::call(made, ".ctor", {il::str(std::string("leet farm ") + file)}, "String", &ok);
    if (!ok) return false;
    Object* t = transformOf(made);
    Quat q = facing(degrees);
    il::call(t, "SetParent", {root, &keep}, "Transform,Boolean");
    il::call(t, "set_position", {&at}), il::call(t, "set_rotation", {&q});
    std::string base = std::string("farm/") + file;
    Object *close = models::attach(t, "near", models::mesh(base + ".mesh"), looks, 0), *away = models::attach(t, "far", models::mesh(base + "_far.mesh"), looks, 0);
    s.object.set(made), s.near_.set(close), s.far_.set(away), s.detail = -1;
    return close && away;
}
static void detail(Shape& s, int level) {
    if (!il::alive(s.object.object) || s.detail == level) return;
    s.detail = level, active(s.near_.object, level == 2), active(s.far_.object, level == 1);
}
static void drop(Shape& s) { destroy(s.object.object), s.object.set(nullptr), s.near_.set(nullptr), s.far_.set(nullptr), s.detail = -1; }

static void box(Object* parent, Vec3 at, Vec3 size) {
    Object* b = il::alive(parent) ? il::call(parent, "AddComponent", {il::typeOf(unity("BoxCollider"))}, "Type") : nullptr;
    if (il::alive(b)) il::call(b, "set_center", {&at}), il::call(b, "set_size", {&size});
}

static void lamp() {
    bool ok = false, keep = false;
    Object* o = il::create(unity("GameObject"));
    il::call(o, ".ctor", {il::str("leet farm lamp")}, "String", &ok);
    Object* l = ok ? il::call(o, "AddComponent", {il::typeOf(unity("Light"))}, "Type") : nullptr;
    if (!il::alive(l)) return;
    il::call(transformOf(o), "SetParent", {transformOf(site.shed.object.object), &keep}, "Transform,Boolean");
    Vec3 at{0, 2.15f, -0.2f};
    float color[4] = {1, 0.78f, 0.5f, 1}, range = 7, dark = 0;
    il::call(transformOf(o), "set_localPosition", {&at});
    il::call(l, "set_color", {color}), il::call(l, "set_range", {&range}), il::call(l, "set_intensity", {&dark});
    site.light.set(l);
}

static void clear() {
    places::untend(site.garden);
    for (auto& b : site.bed) b.prompt.remove();
    site.buy.remove(), site.seeds.remove(), site.bench.remove();
    destroy(site.root.object);
    site = {};
}

static bool build() {
    bool ok = false;
    Object* root = il::create(unity("GameObject"));
    il::call(root, ".ctor", {il::str("leet farm")}, "String", &ok);
    if (!ok) return false;
    site.root.set(root);
    float y = levelAt(0, shedZ, 1.9f, 1.3f);
    if (!shape(site.shed, "shed", {"brown_planks_09", "weathered_planks", "farm_roof", "farm_copper", "farm_steel", "green_metal_rust", "clear", files[0], files[1], files[2], files[3]}, world(0, y, shedZ), turn)) return false;
    Object* shed = site.shed.object.object;
    box(shed, {0, 1.2f, -1.36f}, {3.9f, 2.4f, 0.08f});
    for (float s : {-1.f, 1.f}) box(shed, {s * 1.94f, 0.65f, 0}, {0.1f, 1.35f, 2.7f}), box(shed, {s * 1.9f, 1.3f, 1.3f}, {0.11f, 2.6f, 0.11f});
    box(shed, {0, 0.45f, -0.8f}, {3.04f, 0.91f, 0.76f}), box(shed, {0, 2.46f, 0}, {4.3f, 0.06f, 3.3f});
    lamp();
    for (int i = 0; i < beds; i++) {
        BedSpot& b = site.bed[i];
        Vec3 local = bedAt(i);
        b.at = world(local.x, levelAt(local.x, local.z, 0.6f, 1), local.z);
        if (!shape(b.box, "bed", {"brown_planks_09", "weathered_planks", "farm_soil", "farm_steel"}, b.at, turn)) return false;
        box(b.box.object.object, {0, 0.15f, 0}, {1.28f, 0.3f, 2.14f});
        b.prompt.make(("farm bed " + std::to_string(i)).c_str(), b.at + Vec3{0, 0.5f, 0}, {1.3f, 0.7f, 1.3f}, 2.6f);
    }
    Vec3 table = world(0, y, shedZ);
    auto on = [&](float x, float h, float z) { return world(x, table.y + h, shedZ + z); };
    site.buy.make("farm buy", on(0, 1.15f, -0.6f), {1.1f, 0.6f, 1.1f}, 3);
    site.seeds.make("farm seeds", on(1.08f, 1.02f, -0.8f), {0.55f, 0.3f, 0.55f}, 2.6f);
    site.bench.make("farm bench", on(0.1f, 1.15f, -0.75f), {0.55f, 0.6f, 0.55f}, 2.6f);
    site.up = true;
    return true;
}

static void grow(int i, float away) {
    BedSpot& b = site.bed[i];
    const Bed& now = state.bed[i];
    if (b.crop != now.crop) {
        for (auto& p : b.plant) drop(p);
        b.crop = now.crop, b.size = -1;
        for (int k = 0; now.crop >= 0 && k < plants; k++) {
            float z = -0.66f + 0.66f * float(k), c = std::cos(turn * toRad), s = std::sin(turn * toRad);
            if (!shape(b.plant[k], shapes[now.crop], {files[now.crop]}, b.at + Vec3{z * s, 0.275f, z * c}, float(i * 67 + k * 131))) drop(b.plant[k]);
        }
    }
    if (now.crop >= 0 && std::fabs(now.grown - b.size) > 0.01f) {
        b.size = now.grown;
        for (int k = 0; k < plants; k++) {
            if (!il::alive(b.plant[k].object.object)) continue;
            float g = 0.14f + 0.86f * std::pow(now.grown, 0.8f), m = g * (0.92f + 0.07f * float((i + k * 2) % 3));
            Vec3 scale{m, m * (0.85f + 0.15f * now.grown), m};
            il::call(transformOf(b.plant[k].object.object), "set_localScale", {&scale});
        }
    }
    detail(b.box, away < 22 ? 2 : 1);
    for (auto& p : b.plant) detail(p, away < 13 ? 2 : away < 90 ? 1 : 0);
}

static constexpr const char* askKey = "leet.farm.ask";
static int asked, owedCrop = -1, owed;
static bool owedFine;
static float owedWait;
static std::map<uint64_t, int>& answered = *new std::map<uint64_t, int>;
static bool request(char verb, int at, int kind) {
    uint64_t l = crime::lobby();
    if (!l) return false;
    if (!asked) asked = 1 + std::rand() % 100000;
    il::callStatic(il::cls("Steamworks", "SteamMatchmaking"), "SetLobbyMemberData", {&l, il::str(askKey), il::str(askText({++asked, verb, at, kind}))});
    return true;
}
static void answer() {
    uint64_t l = crime::lobby();
    Class* steam = il::cls("Steamworks", "SteamMatchmaking");
    int count = l ? il::value(il::callStatic(steam, "GetNumLobbyMembers", {&l}), 0) : 0;
    uint64_t self = l ? il::value(il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID"), uint64_t(0)) : 0;
    for (int i = 0; i < count; i++) {
        uint64_t who = il::value(il::callStatic(steam, "GetLobbyMemberByIndex", {&l, &i}), uint64_t(0));
        Ask a;
        if (!who || who == self || !askFrom(il::text(il::callStatic(steam, "GetLobbyMemberData", {&l, &who, il::str(askKey)})), a)) continue;
        auto [it, first] = answered.try_emplace(who, a.number);
        if (first || it->second == a.number) continue;
        it->second = a.number;
        bool ok = vault.ready() && !nights::saving() && obey(state, a, (unsigned)std::rand());
        logf("farm: a friend asks %c %d %d, %s", a.verb, a.at, a.crop, ok ? "ok" : "no");
    }
}

struct Doing { breakin::Job job; Todo todo = Todo::None; int bed = -1, kind = -1, number = 0; float time = 0, due = 0; bool on = false, done = false, stood = false; };
static Doing& doing = *new Doing;

static void begin(breakin::Job job, float seconds, float due, Todo todo, int bed, int kind) {
    job.seconds = seconds;
    doing = {job, todo, bed, kind, doing.number + 1, 0, due, true, false, moves::free()};
}
static breakin::Job atBed(int i, breakin::Kind kind, float high) {
    Quat q = facing(turn);
    Vec3 at = site.bed[i].at;
    return breakin::bedJob(kind, {{at.x, at.y, at.z}, {q.x, q.y, q.z, q.w}}, moves::feetNow(), high);
}
static breakin::Job atBench(breakin::Kind kind) {
    bool take = kind == breakin::Kind::Rummage;
    Vec3 edge = world(0.2f, 0, shedZ - 0.42f), ahead = world(0.2f, 0, shedZ);
    breakin::Doorway way = breakin::facing({edge.x, 0, edge.z}, use::unit(use::V{ahead.x - edge.x, 0, ahead.z - edge.z}));
    breakin::Job j;
    j.kind = kind, j.yaw = way.yaw(), j.at = way.origin + way.out * (breakin::gapOf(kind) - (take ? 0.12f : 0)), j.at.y = moves::feetNow().y;
    j.floor = -(il::value(il::call(transformOf(site.shed.object.object), "get_position"), Vec3{}).y + (take ? 1.f : 0.905f) - j.at.y);
    return j;
}

static const char* words(Todo t) { return t == Todo::Water ? "Water the " : "Harvest the "; }

static void finish(Todo t, int i, int kind) {
    if (todo(state.bed[i]) != t) return;
    if (t == Todo::Plant) {
        int price = crop[kind].price;
        if (!gangs::payCash(price)) return weapons::say("You do not have $" + std::to_string(price) + " in cash on you.");
        if (!host) request('p', i, kind);
        plant(state, i, kind);
    } else if (t == Todo::Water) water(state, i), host || request('w', i, 0);
    else if (t == Todo::Harvest) {
        if (!host) request('h', i, 0);
        int cut = state.bed[i].crop, got = harvest(state, i, (unsigned)std::rand());
        weapons::say("You cut " + std::to_string(got) + " " + crop[cut].name + ". " + std::to_string(state.store[cut][0] + state.store[cut][1]) + " are in the shed.");
    }
}

static void work(const Frame& f, int i) {
    nights::Prompt& p = site.bed[i].prompt;
    const Bed& b = state.bed[i];
    Todo t = todo(b);
    const Crop& c = crop[b.crop < 0 ? seed : b.crop];
    p.show(state.owned);
    p.say(t == Todo::Plant ? std::string("Plant ") + c.name + " ($" + std::to_string(c.price) + ")" : t == Todo::Wait ? std::string(c.name) + ", " + std::to_string((int)(b.grown * 100)) + "% grown" : words(t) + std::string(c.name));
    if (!state.owned || !p.used(f)) return;
    if (t == Todo::Plant && gangs::cashNow() < (float)c.price) return weapons::say("You do not have $" + std::to_string(c.price) + " in cash on you.");
    if (t == Todo::Plant) begin(atBed(i, breakin::Kind::Sow, 0.28f), breakin::sowTime, breakin::sowDone, t, i, seed);
    else if (t == Todo::Water) begin(atBed(i, breakin::Kind::Water, 0.28f), breakin::waterTime, breakin::waterTo - 0.2f, t, i, b.crop);
    else if (t == Todo::Harvest) begin(atBed(i, breakin::Kind::Harvest, b.crop < 2 ? 0.66f : 0.4f), breakin::harvestTime, breakin::harvestDone, t, i, b.crop);
}

static int give(const Frame& f, int kind, bool fine, int count) {
    int one = 1, quality = fine ? 3 : 2, got = 0;
    Object* definition = drugs::farmed(kind);
    for (int i = count; definition && i > 0; i--) {
        Object* item = il::call(definition, "GetDefaultInstance", {&one});
        if (!item) break;
        void* pinned = il::pin(item);
        il::call(item, "SetQuality", {&quality});
        bool fits = il::value(il::call(f.inventory, "CanItemFitInInventory", {item, &one}), false), ok = false;
        if (fits) il::call(f.inventory, "AddItemToInventory", {item}, nullptr, &ok);
        il::unpin(pinned);
        if (!fits) break;
        got++;
    }
    if (!definition) weapons::say("That could not be made right now. Nothing is lost, try again in a moment.");
    else if (!got) weapons::say("Your pockets are full.");
    else weapons::say("You took " + std::to_string(got) + " " + crop[kind].makes + ".");
    logf("farm: %d of crop %d taken, %s", got, kind, definition ? "ok" : "no product");
    return got;
}
static void take(const Frame& f) {
    const Bench b = state.bench;
    if (host) return void(collect(state, give(f, b.crop, b.fine, b.ready)));
    if (owed || !request('t', 0, 0)) return;
    owed = b.ready, owedCrop = b.crop, owedFine = b.fine, owedWait = 0;
}
static void receive(const Frame& f) {
    if (!owed || host) return void(owed = 0);
    if ((owedWait += f.dt) > 8) return void(owed = 0);
    if (!state.bench.ready) give(f, owedCrop, owedFine, std::exchange(owed, 0));
}

static void shedWork(const Frame& f) {
    site.buy.show(!state.owned), site.seeds.show(state.owned), site.bench.show(state.owned);
    if (!state.owned) {
        site.buy.say("Buy this farm ($" + std::to_string(plotPrice) + ")");
        if (!site.buy.used(f)) return;
        if (!host) return weapons::say("Only the host can buy the farm.");
        if (!gangs::payCash(plotPrice)) return weapons::say("The farm costs $" + std::to_string(plotPrice) + " in cash.");
        state.owned = true;
        return weapons::say("The farm is yours. Pick seeds at the jars, plant them, and keep the beds wet.");
    }
    site.seeds.say(std::string("Seeds: ") + crop[seed].name + ", take " + crop[(seed + 1) % crops].name);
    if (site.seeds.used(f)) seed = (seed + 1) % crops;
    const Bench& b = state.bench;
    int next = nextFor(state, lastBatch);
    site.bench.say(b.ready ? "Take " + std::to_string(b.ready) + " " + crop[b.crop].makes : b.crop >= 0 ? std::string(crop[b.crop].makes) + ", " + left(b.left) + " left" : next >= 0 ? "Cook " + std::to_string(batch) + " " + crop[next].name + " into " + crop[next].makes : "Bring " + std::to_string(batch) + " of one crop");
    if (!site.bench.used(f)) return;
    if (b.ready) begin(atBench(breakin::Kind::Rummage), 1.5f, 0.75f, Todo::None, -1, -1);
    else if (b.crop < 0 && next >= 0) begin(atBench(breakin::Kind::Bench), breakin::benchTime, breakin::benchDone, Todo::None, -1, next);
}

static void hideAll() {
    for (auto& b : site.bed) b.prompt.show(false);
    site.buy.show(false), site.seeds.show(false), site.bench.show(false);
}

static bool busy(const Frame& f) {
    if (!doing.on) return false;
    use::V gap = doing.job.at - moves::feetNow();
    doing.time += f.dt;
    if ((doing.stood && !moves::free()) || std::hypot(gap.x, gap.z) > 2.6f || doing.time > doing.job.seconds + 0.1f) return doing.on = false;
    breakin::Hold h;
    h.verb = "farm", h.n = doing.number, h.seconds = doing.job.seconds, h.share = std::min(1.f, doing.time / h.seconds), h.job = doing.job, h.firm = true;
    breakin::hold(h);
    if (doing.time < doing.due || std::exchange(doing.done, true)) return true;
    const Bench& b = state.bench;
    if (doing.bed >= 0) finish(doing.todo, doing.bed, doing.kind);
    else if (doing.kind < 0 && b.ready) take(f);
    else if (doing.kind >= 0 && !b.ready && b.crop < 0 && start(state, doing.kind)) lastBatch = doing.kind, host || request('s', 0, doing.kind);
    return true;
}

static void share(float dt) {
    if ((shareWait += dt) < 1) return;
    shareWait = 0;
    uint64_t l = crime::lobby();
    Class* lobbies = il::cls("Steamworks", "SteamMatchmaking");
    if (!l) return void(sent.clear());
    if (host) {
        answer();
        std::string text = pack(state);
        if (text != sent && il::value(il::callStatic(lobbies, "SetLobbyData", {&l, il::str(key), il::str(text)}), false)) sent = text;
        return;
    }
    std::string text = il::text(il::callStatic(lobbies, "GetLobbyData", {&l, il::str(key)}));
    if (text == sent) return;
    sent = text;
    if (!unpack(text, state)) state = {};
}

static void tick(const Frame& f) {
    if (!il::alive(f.player)) return;
    if (f.host != host) host = f.host, sent.clear(), lastMinute = -1;
    share(f.dt);
    Object* time = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    int minute = time ? il::value(il::call(time, "GetTotalMinSum"), -1) : -1;
    if (host && minute >= 0) {
        if (lastMinute >= 0 && minute > lastMinute && minute - lastMinute < 7 * 24 * 60) advance(state, float(minute - lastMinute));
        lastMinute = minute;
    }
    Vec3 me = nights::feet(f);
    float away = std::hypot(me.x - middle.x, me.z - middle.z);
    if (site.failed) return;
    if (!site.up) {
        if (away > 110 || (site.wait += f.dt) < 1) return;
        site.wait = 0;
        if (!site.cleared) return void(site.cleared = places::tend(plan(), site.garden));
        bool ok = build();
        logf("farm: plot %s", ok ? "ok" : "could not be made");
        if (!ok) clear(), site.failed = true;
        return;
    }
    if (!il::alive(site.root.object)) return clear();
    if (away > 190) return;
    detail(site.shed, away < 25 ? 2 : 1);
    for (int i = 0; i < beds; i++) grow(i, away);
    float glow = places::nightAt(time ? il::value(il::call(time, "get_CurrentTime"), 1200) : 1200) * 1.6f;
    if (std::fabs(glow - site.glow) > 0.02f && il::alive(site.light.object)) site.glow = glow, il::call(site.light.object, "set_intensity", {&glow});
    receive(f);
    bool near_ = (host ? vault.ready() && !nights::saving() : crime::lobby() != 0) && away < 14;
    if (!near_) doing.on = false;
    if (!near_ || busy(f)) return hideAll();
    for (int i = 0; i < beds; i++) work(f, i);
    shedWork(f);
}

static void leave() { vault.close(), clear(), state = {}, sent.clear(), lastMinute = -1, seed = 0, lastBatch = -1, shareWait = 0, answered.clear(), owed = 0, doing = {}; }
}

extern const Module farmModule;
const Module farmModule{.name = "Farm", .tick = farm::tick, .leave = farm::leave};
