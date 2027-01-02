#include "marks.hpp"
#include "breakage.hpp"
#include "boards_world.hpp"
#include "module.hpp"
#include "style.hpp"
#include "places.hpp"
#include "lamps.hpp"
#include "locks_world.hpp"
#include <deque>
#include <filesystem>
#include <fstream>
#include <set>

namespace panes {
static constexpr const char *listKey = "leet.glass", *askKey = "leet.glass.ask";
static constexpr size_t listRoom = 7600;
static constexpr int solid = 1 | 1 << 15 | 1 << 16 | 1 << 17 | 1 << 18 | 1 << 24 | 1 << 27;
static constexpr int movers = 1 | 1 << 9 | 1 << 10 | 1 << 15 | 1 << 16 | 1 << 17 | 1 << 28;
static constexpr int dayLong = 1440;

static std::atomic<bool> enabled{true}, dirty{false};
static std::atomic<int> amount{1};

struct Found { Body* body; int site; float farness; cut::P at; };
struct Told { State state = Cracked; std::vector<Hole> holes; };
struct Late { int group; int site; cut::P at; Vec3 push; };
struct Furniture { il::Held object, transform; Vec3 at; int id; };

static struct {
    bool active = false, host = false, allowed = false, synced = false;
    il::Held camera, player;
    Pose sight;
    Vec3 eye, look;
    float damage = 0;
    int minutes = 0;
    std::vector<il::Held> opened;
    std::vector<Furniture> furniture;
    std::deque<Late> late;
    std::vector<std::pair<int, int>> nearness;
    std::vector<int> base;
    std::string published, asked;
    std::deque<std::string> asks;
    int turn = 0;
    std::map<uint64_t, int> heard;
    boards::Clock clock;
    bool steady = false;
} world;

static bool running() { return world.active && enabled && (world.host || world.allowed) && !data().groups.empty(); }
static float touching(Vec3 at) { return length(at - world.eye); }

static std::filesystem::path optionFile() { return std::filesystem::path(gameDir()) / L"leet-glass.ini"; }
static void load() {
    std::ifstream f(optionFile());
    for (std::string line; std::getline(f, line);) {
        if (line.rfind("enabled=", 0) == 0) enabled = line[8] == '1';
        if (line.rfind("shards=", 0) == 0) amount = std::clamp(std::atoi(line.c_str() + 7), 0, 2);
        if (line.rfind("boards=", 0) == 0) boardOptions.on = line[7] == '1';
        if (line.rfind("days=", 0) == 0) boardOptions.days = std::clamp(std::atoi(line.c_str() + 5), 1, boards::mostDays);
    }
}
static void save() {
    std::ofstream f(optionFile());
    f << "enabled=" << (enabled ? 1 : 0) << "\nshards=" << amount << "\nboards=" << (boardOptions.on ? 1 : 0) << "\ndays=" << boardOptions.days << '\n';
}

static int shardCount(const Flat& flat, float away) {
    static constexpr int most[] = {22, 52, 90};
    float size = std::clamp(std::sqrt(cut::area(flat.rim)) / 1.1f, 0.45f, 1.6f);
    return (int)std::clamp(most[amount] * size * (1 - 0.6f * std::clamp((away - 10) / 50, 0.f, 1.f)), 8.f, 110.f);
}

bool blocked(Vec3 a, Vec3 b) {
    int mask = solid, triggers = 1;
    return il::value(il::callStatic(engineClass("Physics"), "Linecast", {&a, &b, &mask, &triggers}, "Vector3,Vector3,Int32"), false);
}

std::vector<Object*> around(Vec3 at, Vec3 half, Quat turn, int mask) {
    int triggers = 1;
    return il::array(il::callStatic(engineClass("Physics"), "OverlapBox", {&at, &half, &turn, &mask, &triggers}));
}

static float thickness(Object* collider, Vec3 n) {
    if (il::isA(collider, engineClass("BoxCollider"))) {
        Vec3 size = il::value(il::call(collider, "get_size"), Vec3{9, 9, 9});
        Vec3 scale = il::value(il::call(transformOf(collider), "get_lossyScale"), Vec3{1, 1, 1});
        return std::min({std::fabs(size.x * scale.x), std::fabs(size.y * scale.y), std::fabs(size.z * scale.z)});
    }
    struct Bounds { Vec3 centre, half; } b = il::value(il::call(collider, "get_bounds"), Bounds{{}, {9, 9, 9}});
    return 2 * (std::fabs(n.x) * b.half.x + std::fabs(n.y) * b.half.y + std::fabs(n.z) * b.half.z);
}

static void closeAgain() {
    bool on = true;
    for (auto& c : world.opened) {
        if (il::alive(c.object)) il::call(c.object, "set_enabled", {&on});
        c.set(nullptr);
    }
    world.opened.clear();
}

static void openFor(Vec3 at, Vec3 n, Object* glass) {
    bool off = false;
    for (float step : {0.f, 0.12f, -0.12f})
        for (Object* c : around(at + n * step, {0.03f, 0.03f, 0.03f}, {}, solid)) {
            if (!il::alive(c) || world.opened.size() > 24) continue;
            Object* own = transformOf(c);
            bool pane = own && glass && il::nativePtr(own) == il::nativePtr(glass);
            if (!pane && thickness(c, n) > 0.45f) continue;
            if (il::alive(il::call(c, "get_attachedRigidbody"))) continue;
            il::call(c, "set_enabled", {&off});
            world.opened.emplace_back().set(c);
        }
}

static int networkId(Object* o) { return il::value(il::call(o, "get_ObjectId"), -1); }

static void listFurniture() {
    static DWORD last;
    if (GetTickCount() - last < 2000) return;
    last = GetTickCount();
    std::set<Object*> seen;
    Object* owned = nullptr;
    il::getStatic(il::cls("ScheduleOne.Property", "Property"), "Properties", &owned);
    static std::map<Object*, bool> known;
    if (known.size() > 6000) known.clear();
    std::vector<Furniture> now;
    for (Object* property : il::list(owned)) {
        if (!il::alive(property)) continue;
        for (Object* item : il::list(il::get<Object*>(property, "BuildableItems", nullptr))) {
            if (!il::alive(item) || !seen.insert(item).second) continue;
            std::string name = il::text(il::call(item, "get_name"));
            if (name.rfind("DisplayCabinet", 0) && name.find("StorageCloset") == std::string::npos) continue;
            auto& f = now.emplace_back();
            f.object.set(item);
            f.transform.set(transformOf(item));
            f.at = poseOf(f.transform.object).at;
            f.id = networkId(item);
        }
    }
    Object* manager = il::singleton(il::cls("ScheduleOne.Vehicles", "VehicleManager"));
    for (Object* v : il::list(manager ? il::get<Object*>(manager, "AllVehicles", nullptr) : nullptr)) {
        if (!il::alive(v)) continue;
        auto& f = now.emplace_back();
        f.object.set(v);
        f.transform.set(transformOf(v));
        f.id = networkId(v);
        f.at = poseOf(f.transform.object).at;
    }
    for (auto& f : world.furniture) f.object.set(nullptr), f.transform.set(nullptr);
    world.furniture = std::move(now);
}

static float besides(Vec3 start, Vec3 way, float range, Vec3 at) {
    float t = std::clamp(dot(at - start, way), 0.f, range);
    return length(at - (start + way * t));
}

static bool standing(Body& b, const Site& s) { return s.state != Broken && present(b, s.owner); }

static void along(Body& b, Vec3 start, Vec3 way, float range, std::vector<Found>& out) {
    std::map<int, Pose> poses;
    for (int i = 0; i < (int)b.sites.size(); i++) {
        Site& s = b.sites[i];
        if (!poses.count(s.owner)) poses[s.owner] = frameOf(b, s.owner);
        float farness;
        cut::P at;
        bool both = s.pane->flags & (Double | Open);
        if (meets(s.flat, poses[s.owner], both, start, way, range, farness, at) && present(b, s.owner)) out.push_back({&b, i, farness, at});
    }
}

static bool crosses(const Group& g, Vec3 start, Vec3 way, float range) {
    for (auto& r : g.refs)
        if (r.moves) return true;
    for (auto& p : g.panes) {
        float farness;
        cut::P at;
        if (meets(flatten(p, {1, 1, 1}), {}, true, start, way, range, farness, at)) return true;
    }
    return false;
}

static std::vector<Found> trace(Vec3 start, Vec3 way, float range) {
    std::vector<Found> out;
    auto& groups = data().groups;
    for (int i = 0; i < (int)groups.size(); i++) {
        const Group& g = groups[i];
        if (besides(start, way, range, g.centre) > g.radius + 1.6f || !crosses(g, start, way, range)) continue;
        if (Body* b = scenery(i)) along(*b, start, way, range, out);
    }
    for (auto& f : world.furniture) {
        if (!il::alive(f.object.object) || besides(start, way, range, f.at) > 25) continue;
        Vec3 at = poseOf(f.transform.object).at;
        if (besides(start, way, range, at) > 3.5f) continue;
        if (Body* b = thing(f.object.object, f.id)) along(*b, start, way, range, out);
    }
    std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.farness < b.farness; });
    return out;
}

static std::string markOf(const Body& b, int site, const Hole& hole, char state) {
    Mark m;
    m.thing = b.group < 0;
    m.id = m.thing ? b.id : world.base[b.group] + site;
    m.pane = m.thing ? site : 0;
    m.state = state;
    m.x = hole.x, m.y = hole.y;
    return packMark(m);
}

static void ask(const Body& b, int site, const Hole& hole, float strength) {
    int power = std::clamp((int)std::lround(strength * 20), 2, 40);
    power = hole.shot ? std::min(power | 1, 39) : power & ~1;
    world.turn = world.turn % 4000 + 1;
    world.asks.push_back(packNumber(world.turn, 2) + markOf(b, site, hole, packNumber(power, 1)[0]));
    while (world.asks.size() > 10) world.asks.pop_front();
}

static bool ownPlace(const Body& b, Vec3 at) {
    if (b.group < 0) return !il::isA(b.thing.object, il::cls("ScheduleOne.Vehicles", "LandVehicle")) || il::get<bool>(b.thing.object, "<IsPlayerOwned>k__BackingField", false);
    Object* owned = nullptr;
    il::getStatic(il::cls("ScheduleOne.Property", "Property"), "OwnedProperties", &owned);
    for (Object* property : il::list(owned))
        if (il::alive(property) && il::value(il::call(property, "DoBoundsContainPoint", {&at}), false)) return true;
    return false;
}

static void witnessed() {
    Object* player = world.player.object;
    Object* seen = il::alive(player) ? il::get<Object*>(player, "Visibility", nullptr) : nullptr;
    if (!il::alive(seen)) return;
    int vandalizing = 3;
    float lasting = 2.5f;
    il::call(seen, "ApplyState", {il::str("leetglass"), &vandalizing, &lasting});
}

static void show(Body& b, int site, Vec3 push, float force) {
    Site& s = b.sites[site];
    b.stale = true;
    Pose pose = frameOf(b, s.owner);
    Vec3 at = pose.out(s.flat.at(s.hit));
    float away = touching(at);
    float size = std::sqrt(std::max(cut::area(s.flat.rim), 0.001f)), hard = std::clamp(force / 4, 0.6f, 1.2f);
    if (s.state == Broken) {
        if (away < 90) play(size > 0.75f && s.make != cut::Make::Tempered ? Noise::Big : Noise::Small, at, std::min(1.f, 0.6f + 0.35f * size) * hard, size);
        if (away < 60) burst(s, pose, {s.hit, push, force, seedOf(b, site), shardCount(s.flat, away), (s.pane->flags & Open) != 0});
    } else if (away < 70) play(!s.holes.empty() && s.holes.back().shot ? Noise::Hole : Noise::Crack, at, std::min(1.f, 0.45f + 0.2f * s.holes.size()), size);
}

static void tornDown(Body& b, int site, Vec3 push) {
    Site& s = b.sites[site];
    b.stale = true;
    Vec3 at = frameOf(b, s.owner).out(s.flat.at(s.hit));
    float size = std::sqrt(std::max(cut::area(s.flat.rim), 0.001f));
    if (touching(at) < 90) play(wooden(s) ? Noise::Splinter : Noise::Rip, at, wooden(s) ? 1.f : 0.75f, size);
    if (touching(at) < 60) dropBoards(b, site, push);
}

static bool strike(Body& b, int site, cut::P at, float strength, Vec3 push, float force, bool mine, bool shot = false) {
    Site& s = b.sites[site];
    bool covered = s.state == Boarded, changed = strain(s, at, strength, shot);
    if (!world.host) {
        s.guessed = GetTickCount();
        Hole hole{cut::settle(s.flat.rim, at), 0, 0, shot};
        squeeze(s.flat.rim, hole.at, hole.x, hole.y);
        ask(b, site, hole, strength);
    }
    if (!changed) {
        if (covered) play(Noise::Knock, frameOf(b, s.owner).out(s.flat.at(cut::settle(s.flat.rim, at))), wooden(s) ? 0.8f : 0.45f, wooden(s) ? 1.f : 0.3f);
        if (s.state == Cracked) play(shot ? Noise::Hole : Noise::Crack, frameOf(b, s.owner).out(s.flat.at(cut::settle(s.flat.rim, at))), 0.5f);
        return false;
    }
    s.since = world.minutes, s.shut = false;
    covered ? tornDown(b, site, push) : show(b, site, push, force);
    if (mine && s.state == Broken && !ownPlace(b, frameOf(b, s.owner).out(s.flat.at(s.hit)))) witnessed();
    static bool told;
    if (!told) told = true, logf("glass: first pane %s, group %d", covered ? "opened again" : s.state == Broken ? "shattered" : "cracked", b.group);
    return s.state == Broken;
}

static void shoot(Vec3 start, Vec3 way, float range) {
    closeAgain();
    way = unit(way);
    bool mine = touching(start) < 2.2f;
    if (!mine && !world.host) return;
    Vec3 clear = start;
    float strength = bulletStrength(mine ? world.damage : 38);
    for (auto& f : trace(start, way, std::min(range, 250.f))) {
        Site& s = f.body->sites[f.site];
        bool fixture = f.body->group >= 0, open = s.pane->flags & Open;
        Vec3 at = start + way * f.farness;
        float slack = std::min(fixture ? 0.3f : 0.7f, f.farness);
        if (length(at - clear) > slack && blocked(clear, at - way * slack)) return;
        bool covered = s.state == Boarded;
        if (s.state != Broken) {
            if (!mine && GetTickCount() - s.asked < 1500) return;
            if (!mine) s.foreign = GetTickCount();
            strike(*f.body, f.site, f.at, strength, way, 2.6f + 1.9f * std::min(strength, 1.3f), mine, true);
        }
        if (!open || covered) return;
        openFor(at, turned(frameOf(*f.body, s.owner).turn, s.flat.n), f.body->parts[s.owner].transform.object);
        clear = at + way * 0.05f;
    }
}

static void swing(float range, float strength, bool blunt, bool fist = false) {
    if (dot(world.look, world.look) < 0.5f) return;
    for (auto& f : trace(world.eye, world.look, range + 0.25f)) {
        Site& s = f.body->sites[f.site];
        if (s.state == Broken) continue;
        Vec3 at = world.eye + world.look * f.farness;
        float slack = std::min(0.35f, f.farness);
        if (blocked(world.eye, at - world.look * slack)) return;
        if (fist && s.state == Boarded && wooden(s)) play(Noise::Knock, at, 0.5f);
        else strike(*f.body, f.site, f.at, strength, world.look, blunt ? 3.4f : 2.4f, true);
        return;
    }
}

static bool reachable(const Found& f, Vec3 way) {
    Vec3 at = world.eye + way * f.farness;
    return !blocked(world.eye, at - way * std::min(0.35f, f.farness));
}

static bool upright(Body& b, const Site& s) { return std::abs(turned(frameOf(b, s.owner).turn, s.flat.n).y) < 0.75f; }

static bool strangersCar(const Body& b) { return b.group < 0 && il::isA(b.thing.object, il::cls("ScheduleOne.Vehicles", "LandVehicle")) && !il::get<bool>(b.thing.object, "<IsPlayerOwned>k__BackingField", false); }

Target aimed(float range) {
    Target t;
    if (!running() || dot(world.look, world.look) < 0.5f) return t;
    for (auto& f : trace(world.eye, world.look, range)) {
        Site& s = f.body->sites[f.site];
        bool car = strangersCar(*f.body);
        if (s.state == Broken) return t;
        if (s.state == Boarded || !(s.pane->flags & Breakable) || (!car && f.body->group < 0) || !upright(*f.body, s) || !reachable(f, world.look)) return t;
        Vec3 out = turned(frameOf(*f.body, s.owner).turn, s.flat.n);
        return {true, car, f.body->group, world.eye + world.look * f.farness, dot(out, world.look) > 0 ? out * -1.f : out};
    }
    return t;
}

bool smash(Vec3 at) {
    Vec3 way = at - world.eye;
    float away = length(way);
    if (!running() || away < 0.01f || away > 3) return false;
    way = way * (1 / away);
    for (auto& f : trace(world.eye, way, away + 0.3f)) {
        Site& s = f.body->sites[f.site];
        if (s.state == Broken) continue;
        return s.state != Boarded && reachable(f, way) && strike(*f.body, f.site, f.at, 3, way, 3.2f, true);
    }
    return false;
}

using TrailFn = void (*)(Object*, Vec3*, Vec3*, float, float, int, Method*);
using SwingFn = void (*)(Object*, float, Method*);
using BlastFn = void (*)(Object*, Vec3*, float*, Method*);
static TrailFn originalTrail;
static SwingFn originalMelee, originalPunch;
static BlastFn originalBlast;

static void onTrail(Object* self, Vec3* start, Vec3* way, float speed, float range, int mask, Method* m) {
    if (running()) shoot(*start, *way, range);
    places::shot(*start, *way, range);
    lamps::shot(*start, *way, range);
    locks::shot(*start, *way, range);
    marks::shot({start->x, start->y, start->z}, {way->x, way->y, way->z}, range);
    originalTrail(self, start, way, speed, range, mask, m);
}

static void onMelee(Object* self, float power, Method* m) {
    lamps::blow(world.eye, world.look, il::get<float>(self, "Range", 1.25f));
    breakage::swung({world.eye.x, world.eye.y, world.eye.z}, {world.look.x, world.look.y, world.look.z}, il::get<float>(self, "Range", 1.25f) + 0.4f, 0.7f + std::clamp(power, 0.f, 1.f));
    if (running()) {
        float low = il::get<float>(self, "MinDamage", 10.f), high = il::get<float>(self, "MaxDamage", 30.f);
        bool blunt = il::get<int>(self, "ImpactType", 1) == 1;
        swing(il::get<float>(self, "Range", 1.25f), swingStrength(low + (high - low) * std::clamp(power, 0.f, 1.f), blunt), blunt);
    }
    originalMelee(self, power, m);
}

static void onPunch(Object* self, float power, Method* m) {
    if (running()) swing(1.25f, fistStrength(power), false, true);
    breakage::swung({world.eye.x, world.eye.y, world.eye.z}, {world.look.x, world.look.y, world.look.z}, 1.5f, 0.6f);
    originalPunch(self, power, m);
}

static void onBlast(Object* self, Vec3* origin, float* blast, Method* m) {
    Vec3 from = *origin;
    float radius = std::clamp(blast[0], 0.f, 30.f);
    originalBlast(self, origin, blast, m);
    lamps::blast(from, radius);
    breakage::blast({from.x, from.y, from.z}, radius);
    if (!running() || !world.host) return;
    auto& groups = data().groups;
    for (int i = 0; i < (int)groups.size() && world.late.size() < 60; i++) {
        if (length(groups[i].centre - from) > groups[i].radius + radius) continue;
        Body* b = scenery(i);
        for (int k = 0; b && k < (int)b->sites.size(); k++) {
            Site& s = b->sites[k];
            Vec3 middle = frameOf(*b, s.owner).out(s.flat.at(cut::middle(s.flat.rim)));
            float away = length(middle - from);
            if (away < radius && standing(*b, s)) world.late.push_back({i, k, cut::middle(s.flat.rim), unit(middle - from)});
        }
    }
}

static void hook() {
    static bool tried;
    if (tried) return;
    tried = true;
    auto one = [](const char* what, Method* m, void* to, void** from) {
        bool ok = m && il::detour(il::code(m), to, from);
        logf("glass: %s hook %s", what, ok ? "ok" : "failed");
    };
    one("bullet", il::method(il::cls("ScheduleOne.FX", "FXManager"), "CreateBulletTrail", 5), (void*)onTrail, (void**)&originalTrail);
    one("melee", il::method(il::cls("ScheduleOne.Equipping", "Equippable_MeleeWeapon"), "ExecuteHit", 1), (void*)onMelee, (void**)&originalMelee);
    one("punch", il::method(il::cls("ScheduleOne.Combat", "PunchController"), "ExecuteHit", 1), (void*)onPunch, (void**)&originalPunch);
    one("explosion", il::method(il::cls("ScheduleOne.Combat", "Explosion"), "Initialize", 2), (void*)onBlast, (void**)&originalBlast);
}

static void listNear() {
    static DWORD last;
    if (GetTickCount() - last < 300) return;
    last = GetTickCount();
    std::vector<std::pair<float, std::pair<int, int>>> found;
    auto& groups = data().groups;
    for (int i = 0; i < (int)groups.size(); i++) {
        if (touching(groups[i].centre) > groups[i].radius + 12) continue;
        for (int k = 0; k < (int)groups[i].panes.size(); k++) {
            const Pane& p = groups[i].panes[k];
            if (!(p.flags & Breakable) || groups[i].refs[p.owner].moves) continue;
            float away = touching(p.rim[0]);
            if (away < 12) found.push_back({away, {i, k}});
        }
    }
    std::sort(found.begin(), found.end());
    if (found.size() > 8) found.resize(8);
    world.nearness.clear();
    for (auto& f : found) world.nearness.push_back(f.second);
}

static void bumped(Body& b, int site) {
    Site& s = b.sites[site];
    if (!standing(b, s) || GetTickCount() - s.bumped < 400) return;
    cut::P low = s.flat.rim[0], high = low;
    for (cut::P p : s.flat.rim) low = {std::min(low.x, p.x), std::min(low.y, p.y)}, high = {std::max(high.x, p.x), std::max(high.y, p.y)};
    Vec3 centre = s.flat.at(cut::mix(low, high, 0.5f)), half{(high.x - low.x) / 2, (high.y - low.y) / 2, 0.45f};
    for (Object* c : around(centre, half, facing(s.flat.u, s.flat.v, s.flat.n), movers)) {
        Object* rb = il::alive(c) ? il::call(c, "get_attachedRigidbody") : nullptr;
        if (!il::alive(rb) || il::value(il::call(rb, "get_isKinematic"), true)) continue;
        Vec3 speed = il::value(il::call(rb, "get_velocity"), Vec3{});
        Vec3 at = poseOf(transformOf(rb)).at;
        float towards = dot(speed, s.flat.n) * (dot(at - centre, s.flat.n) > 0 ? -1.f : 1.f);
        float strength = bumpStrength(il::value(il::call(rb, "get_mass"), 1.f), towards);
        if (strength <= 0) continue;
        s.bumped = GetTickCount();
        strike(b, site, s.flat.flatten(at), strength, unit(speed), std::min(length(speed) * 0.45f, 6.f), touching(at) < 6);
        return;
    }
}

static void watchMovers() {
    static size_t turn;
    listNear();
    for (int i = 0; i < 4 && i < (int)world.nearness.size(); i++) {
        auto [group, site] = world.nearness[turn++ % world.nearness.size()];
        if (Body* b = scenery(group)) bumped(*b, site);
    }
}

static void mendPane(Body& b, int site) {
    Site& s = b.sites[site];
    s.state = Whole, s.strain = 0, s.guessed = 0, s.holes.clear();
    b.stale = true;
    for (auto& o : b.sites)
        if (o.state != Whole) return;
    mend(b);
}

static void repair() {
    static DWORD last;
    if (GetTickCount() - last < 1500) return;
    last = GetTickCount();
    std::erase_if(bodies(), [](auto& b) { return b->group < 0 && !il::alive(b->thing.object); });
    if (!world.host || !world.steady) return;
    int fixed = 0, closed = 0;
    boards::Rules rules{boardOptions.on, boardOptions.days};
    std::vector<Eye> eyes;
    for (auto& b : bodies())
        for (int i = 0; i < (int)b->sites.size() && !b->failed && fixed + closed < 8; i++) {
            Site& s = b->sites[i];
            if (s.state == Whole) continue;
            boards::Pane pane{(boards::Kind)s.kind, (boards::Stage)s.state, s.since, s.shut};
            boards::settle(pane, world.minutes);
            boards::Moment moment{world.minutes, s.state != Broken || keeperIn(s), false};
            boards::notice(pane, moment);
            s.since = pane.since, s.shut = pane.shut;
            if (!boards::due(pane, moment, rules)) continue;
            if (pane.kind == boards::Kind::Thing) {
                if (touching(frameOf(*b, s.owner).out(s.flat.origin)) < 18 && world.minutes - s.since < dayLong + 240) continue;
            } else {
                if (eyes.empty()) eyes = watchers(world.sight, world.player.object);
                if (!eyes.empty() && watched(*b, i, eyes)) continue;
            }
            if (boards::next(pane, moment, rules) == boards::Stage::Boarded) board(*b, i), s.since = world.minutes, closed++;
            else mendPane(*b, i), fixed++;
        }
    if (fixed || closed) logf("glass: %d windows boarded, %d whole again", closed, fixed);
}

static Class* cLobbies() { return il::cls("Steamworks", "SteamMatchmaking"); }
static uint64_t lobbyId() {
    Object* l = il::singleton(il::cls("ScheduleOne.Networking", "Lobby"));
    return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0;
}

static std::string heading() {
    char text[24];
    snprintf(text, sizeof text, "1;%08x;", data().print);
    return text;
}

static void publish(uint64_t lobby) {
    std::string text = "0";
    if (enabled) {
        text = heading();
        for (size_t turn = 0; turn < mostHoles; turn++)
            for (auto& b : bodies())
                for (int i = 0; i < (int)b->sites.size() && !b->failed; i++) {
                    const Site& s = b->sites[i];
                    if (s.state == Whole || s.holes.size() <= turn || (b->group < 0 && (b->id < 0 || i > 63)) || (turn && s.state >= Broken)) continue;
                    const Hole& hole = s.state >= Broken ? s.holes.back() : s.holes[turn];
                    std::string one = markOf(*b, i, hole, s.state == Boarded ? 'd' : s.state == Broken ? 'b' : hole.shot ? 'h' : 'c');
                    if (text.size() + one.size() < listRoom) text += one;
                }
    }
    if (text == world.published) return;
    if (il::value(il::callStatic(cLobbies(), "SetLobbyData", {&lobby, il::str(listKey), il::str(text)}), false)) world.published = text;
}

static Body* bodyFor(const Mark& m, int& site) {
    if (!m.thing) {
        auto it = std::upper_bound(world.base.begin(), world.base.end(), m.id);
        int group = int(it - world.base.begin()) - 1;
        if (group < 0 || group >= (int)data().groups.size()) return nullptr;
        site = m.id - world.base[group];
        Body* b = site < (int)data().groups[group].panes.size() ? scenery(group) : nullptr;
        return b;
    }
    for (auto& f : world.furniture)
        if (f.id == m.id && il::alive(f.object.object)) {
            Body* b = thing(f.object.object, f.id);
            site = m.pane;
            return b && site < (int)b->sites.size() ? b : nullptr;
        }
    return nullptr;
}

static void receive(uint64_t lobby) {
    std::string text = il::text(il::callStatic(cLobbies(), "GetLobbyData", {&lobby, il::str(listKey)}));
    std::string head = heading();
    bool allowed = text.size() <= listRoom + 64 && text.rfind(head, 0) == 0;
    if (allowed != world.allowed) logf("glass: the host %s", allowed ? "shares broken windows" : "has no matching breakable glass, windows stay whole");
    world.allowed = allowed;
    std::map<std::pair<Body*, int>, Told> listed;
    size_t at = head.size();
    int changed = 0;
    for (Mark m; allowed && readMark(text, at, m);) {
        int site = 0;
        Body* b = bodyFor(m, site);
        if (!b) continue;
        b->built = GetTickCount();
        Told& told = listed[{b, site}];
        if (m.state == 'b' || m.state == 'd') told.state = m.state == 'b' ? Broken : Boarded, told.holes.clear();
        if (told.holes.size() < mostHoles) told.holes.push_back({unsqueeze(b->sites[site].flat.rim, m.x, m.y), m.x, m.y, m.state == 'h'});
    }
    for (auto& [place, told] : listed) {
        auto [b, site] = place;
        Site& s = b->sites[site];
        bool guessing = s.guessed && GetTickCount() - s.guessed < 8000, more = told.holes.size() > s.holes.size();
        if (s.state >= Broken && (told.state == s.state || (s.state == Broken && guessing))) continue;
        if (s.state == Cracked && told.state == Cracked && (sameHoles(s.holes, told.holes) || (guessing && !more))) continue;
        if (++changed > 24) continue;
        bool loud = told.state == Broken || more, covered = s.state == Boarded;
        s.state = told.state, s.holes = std::move(told.holes), s.hit = s.holes.back().at;
        s.strain = toughness(s) * (s.state == Broken ? 1.f : std::min(0.85f, 0.3f * s.holes.size()));
        Vec3 out = turned(frameOf(*b, s.owner).turn, s.flat.n);
        if (s.state == Boarded) board(*b, site);
        else if (world.synced && covered && s.state == Broken) tornDown(*b, site, out * -1);
        else if (world.synced && loud) show(*b, site, out * -1, 3);
        else b->stale = true;
    }
    world.synced |= allowed && changed <= 24;
    for (auto& b : bodies())
        for (int i = 0; i < (int)b->sites.size() && !b->failed; i++) {
            Site& s = b->sites[i];
            if (s.state == Whole || listed.count({b.get(), i}) || (s.guessed && GetTickCount() - s.guessed < 8000)) continue;
            mendPane(*b, i);
        }
}

static void hear(uint64_t who, const std::string& text) {
    std::string head = heading();
    if (text.empty()) {
        world.heard[who] = 0;
        return;
    }
    if (text.size() > 400 || text.rfind(head, 0) != 0) return;
    bool known = world.heard.count(who);
    int last = known ? world.heard[who] : 0, newest = last;
    for (size_t at = head.size(); at + 2 < text.size();) {
        int turn = readNumber(text, at, 2);
        at += 2;
        Mark m;
        if (turn < 0 || !readMark(text, at, m)) break;
        int step = (turn - last + 4000) % 4000;
        if (known && (step == 0 || step > 2000)) continue;
        newest = turn;
        if (!known) continue;
        int site = 0, power = readNumber(std::string(1, m.state), 0, 1);
        Body* b = bodyFor(m, site);
        if (!b || power <= 0 || !standing(*b, b->sites[site])) continue;
        Site& s = b->sites[site];
        s.asked = GetTickCount();
        if (GetTickCount() - s.foreign < 1500) continue;
        Vec3 out = turned(frameOf(*b, s.owner).turn, s.flat.n);
        strike(*b, site, unsqueeze(s.flat.rim, m.x, m.y), std::min(power / 20.f, 2.f), out * -1, 3.2f, false, power & 1);
    }
    world.heard[who] = newest;
}

static void listen(uint64_t lobby) {
    int count = std::min(il::value(il::callStatic(cLobbies(), "GetNumLobbyMembers", {&lobby}), 0), 32);
    Object* mine = il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID");
    uint64_t me = il::value(mine, uint64_t(0));
    for (int i = 0; i < count; i++) {
        uint64_t who = il::value(il::callStatic(cLobbies(), "GetLobbyMemberByIndex", {&lobby, &i}), uint64_t(0));
        if (who && who != me) hear(who, il::text(il::callStatic(cLobbies(), "GetLobbyMemberData", {&lobby, &who, il::str(askKey)})));
    }
}

static void share() {
    static DWORD last;
    if (GetTickCount() - last < 350) return;
    last = GetTickCount();
    uint64_t lobby = lobbyId();
    if (!lobby) {
        world.allowed = false;
        return;
    }
    if (world.host) {
        if (enabled) listen(lobby);
        return publish(lobby);
    }
    receive(lobby);
    std::string text;
    if (!world.asks.empty()) {
        text = heading();
        for (auto& a : world.asks) text += a;
    }
    if (text == world.asked) return;
    world.asked = text;
    il::callStatic(cLobbies(), "SetLobbyMemberData", {&lobby, il::str(askKey), il::str(text)});
}

static void readClock() {
    static DWORD last;
    if (GetTickCount() - last < 1000) return;
    last = GetTickCount();
    Object* time = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    if (time) world.minutes = il::value(il::call(time, "GetTotalMinSum"), world.minutes);
    world.steady = world.steady ? time != nullptr : world.clock.read(world.minutes);
}

static void begin(bool host) {
    world.host = host;
    world.allowed = world.synced = false;
    world.published.clear();
    world.asked = "?";
    world.asks.clear();
    world.turn = 0;
    world.heard.clear();
}

static void enter(const Frame& f) {
    hook();
    world.base.clear();
    int sum = 0;
    for (auto& g : data().groups) world.base.push_back(sum), sum += (int)g.panes.size();
    begin(f.host);
    warm();
    for (int i = 0; i < LookCount; i++) look(i);
    world.active = true;
}

static void wipe() {
    closeAgain();
    world.late.clear();
    for (auto& b : bodies())
        if (!b->failed) mend(*b);
    forget();
    clearShards();
    clearBoards();
}

static void leave() {
    world.active = false;
    closeAgain();
    forget();
    clearShards();
    clearBoards();
    closeBoardBook();
    world.clock = {}, world.steady = false;
    quiet();
    world.camera.set(nullptr), world.player.set(nullptr);
    for (auto& f : world.furniture) f.object.set(nullptr), f.transform.set(nullptr);
    world.furniture.clear();
    world.late.clear();
    world.nearness.clear();
}

static void tick(const Frame& f) {
    static bool was = true;
    if (dirty.exchange(false)) save();
    if (!world.active || data().groups.empty()) return;
    if (f.host != world.host) begin(f.host);
    closeAgain();
    world.player.set(f.player);
    if (Object* t = transformOf(f.camera)) {
        Pose p = poseOf(t);
        world.sight = p, world.eye = p.at, world.look = turned(p.turn, {0, 0, 1});
    }
    world.damage = il::alive(f.gun) ? il::get<float>(f.gun, "Damage", 0.f) : 0;
    if (was && !enabled) wipe();
    was = enabled;
    share();
    if (!running()) {
        if (!enabled) return;
        for (auto& b : bodies())
            for (auto& s : b->sites)
                if (s.state != Whole) return wipe();
        return;
    }
    readClock();
    listFurniture();
    if (world.host) restoreBoards(world.base);
    for (int i = 0; i < 2 && !world.late.empty(); i++) {
        Late l = world.late.front();
        world.late.pop_front();
        if (Body* b = scenery(l.group); b && standing(*b, b->sites[l.site])) strike(*b, l.site, l.at, 6, l.push, 6, false);
    }
    if (!f.paused) watchMovers();
    repair();
    for (auto& b : bodies())
        if (b->stale && !b->failed) redraw(*b);
    fly(f.paused ? 0 : f.dt, world.sight);
    tendBoards(world.eye, f.paused ? 0 : f.dt);
}

static void settings() {
    static const std::vector<std::string> names = {"Few", "Normal", "Many"};
    bool on = enabled;
    if (ui::gameTick("Breakable glass", on)) enabled = on, dirty = true;
    int pick = amount;
    if (ui::gameDropdown("Glass shards", names, pick)) amount = std::clamp(pick, 0, 2), dirty = true;
    static const std::vector<std::string> days = {"1 day", "2 days", "3 days", "4 days", "5 days", "6 days", "7 days"};
    bool boarding = boardOptions.on;
    if (ui::gameTick("Broken windows get boarded up", boarding)) boardOptions.on = boarding, dirty = true;
    int wait = boardOptions.days - 1;
    if (boarding && ui::gameDropdown("New glass after", days, wait)) boardOptions.days = std::clamp(wait + 1, 1, boards::mostDays), dirty = true;
    ui::hintText("Windows, vehicle glass and cabinets crack and shatter. Owners close broken windows with cardboard or wood until the new glass comes. In a shared game the host decides.");
}
}

extern const Module glassModule;
const Module glassModule = {.name = "Glass", .load = panes::load, .save = panes::save, .enter = panes::enter, .tick = panes::tick, .leave = panes::leave, .settings = panes::settings};
