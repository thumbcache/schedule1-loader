#include "locks_core.hpp"
#include "locks_world.hpp"
#include "club_door.hpp"
#include "frame.hpp"
#include "glass_break.hpp"
#include "insides_core.hpp"
#include "models.hpp"
#include "places_build.hpp"
#include "props_world.hpp"
#include "moves.hpp"
#include "robbery.hpp"
#include "sparks.hpp"
#include "swing_core.hpp"
#include <algorithm>
#include "insides_world.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>

namespace insides {
struct Hung { il::Held object, box; Burst burst; };
struct Live {
    places::Built built;
    nights::Prompt prompt;
    std::vector<Hung> leaves;
    std::vector<il::Held> knocks, blocks;
    float look = 0, hush = 0, recheck = 0;
    int ours = -1, forced = -1;
    bool edited = false, near_ = false, open = false;
    float swing = 0;
};
static auto& live = *new std::vector<std::unique_ptr<Live>>;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static std::string nameOf(Object* o) { return il::alive(o) ? il::text(il::call(o, "get_name")) : ""; }
static Object* clock() { return il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager")); }
static int minute() {
    int now = clock() ? il::value(il::call(clock(), "get_CurrentTime"), 1200) : 1200;
    return now / 100 * 60 + now % 100;
}

static std::vector<std::pair<int, int>>& listed() {
    static auto& all = *new std::vector<std::pair<int, int>>;
    return all;
}

static void load() {
    std::error_code bad;
    std::vector<std::filesystem::path> files;
    for (auto& e : std::filesystem::directory_iterator(std::filesystem::path(gameDir()) / L"leet-assets" / L"insides", bad))
        if (e.path().extension() == L".txt") files.push_back(e.path());
    std::sort(files.begin(), files.end());
    for (auto& file : files) {
        std::ifstream in(file);
        Inside room;
        if (parse(in, room)) rooms().push_back(std::move(room));
        else logf("insides: %s is damaged", file.filename().string().c_str());
    }
    for (size_t i = 0; i < rooms().size(); i++) live.push_back(std::make_unique<Live>());
    std::ifstream seen(std::filesystem::path(gameDir()) / L"leet-assets" / L"insides" / L"windows.list");
    auto& through = listed();
    for (int g, k; seen >> g >> k;) through.push_back({g, k});
    std::sort(through.begin(), through.end());
    panes::letThrough(through);
    logf("insides: %d rooms, %d windows look inside", (int)rooms().size(), (int)through.size());
}

static std::vector<Object*> under(Object* root, const char* type) {
    return il::under(root, unity(type));
}

static Vec3 middleOf(Object* part) {
    struct { Vec3 middle, half; } b = il::value(il::call(part, "get_bounds"), decltype(b){});
    return b.middle;
}

static Vec3 middleOfBlock(Object* box) {
    if (!il::isA(box, unity("BoxCollider"))) return middleOf(box);
    Vec3 centre = places::vec(box, "get_center");
    return il::value(il::call(places::transformOf(box), "TransformPoint", {&centre}, "Vector3"), middleOf(box));
}

static bool blind(const std::string& name, bool glow) {
    return name.find("window_opaque") != std::string::npos || name.find("Glass_opaque") != std::string::npos || (glow && name.find("window_illuminated") != std::string::npos);
}

static int clearWindows(Object* renderer, Object* glass, bool glow) {
    auto list = il::array(il::call(renderer, "get_sharedMaterials"));
    int changed = 0;
    for (auto& m : list)
        if (blind(nameOf(m), glow)) m = glass, changed++;
    if (!changed) return 0;
    Object* fresh = il::newArray(unity("Material"), list.size());
    if (!fresh) return 0;
    for (size_t i = 0; i < list.size(); i++) il::put(fresh, i, list[i]);
    il::call(renderer, "set_sharedMaterials", {fresh});
    return changed;
}

static bool hides(const Inside& r, Object* part) {
    Object* t = panes::transformOf(part);
    std::string name = nameOf(part);
    Object* up = t ? il::call(t, "get_parent") : nullptr;
    return hides(r, nameOf(up), name);
}

static bool beside(const Inside& r, Vec3 at) {
    places::Spot p = places::toLocal(r.place, places::spot(at));
    auto in = [](float v, float mid, float size) { return std::fabs(v - mid) < size / 2 + 0.4f; };
    return in(p.x, r.span.at.x, r.span.size.x) && in(p.y, r.span.at.y, r.span.size.y) && in(p.z, r.span.at.z, r.span.size.z);
}

static void findKnocks(const Inside& r, Live& l) {
    places::Spot door = places::toWorld(r.place, r.door);
    for (Object* d : frame::findAll(il::cls("ScheduleOne.Doors", "StaticDoor"))) {
        Object* use = il::alive(d) ? il::get<Object*>(d, "IntObj", nullptr) : nullptr;
        if (!il::alive(use)) continue;
        Vec3 at = places::vec(places::transformOf(use), "get_position");
        places::Spot in = places::toLocal(r.place, {at.x, at.y, at.z});
        bool front = std::hypot(at.x - door.x, at.z - door.z) < (r.opens == r.closes ? 1.8f : 2.8f) && std::fabs(at.y - door.y) < 2.2f;
        bool shop = r.opens != r.closes && std::fabs(in.x - r.span.at.x) < r.span.size.x / 2 + 0.7f && std::fabs(in.z - r.span.at.z) < r.span.size.z / 2 + 0.7f && std::fabs(in.y - r.span.at.y) < r.span.size.y / 2;
        if (front || shop) l.knocks.emplace_back().set(il::call(use, "get_gameObject"));
    }
    logf("insides: %s has %d doors to knock on", r.place.id.c_str(), (int)l.knocks.size());
}

static void takeTurns(Live& l, bool mine, bool shut) {
    int turn = shut ? 2 : mine;
    if (l.ours == turn || (l.knocks.empty() && !shut && l.ours != 2)) return;
    bool theirs = turn == 0;
    for (auto& k : l.knocks)
        if (il::alive(k.object)) il::call(k.object, "SetActive", {&theirs});
    l.prompt.show(shut ? false : mine || l.knocks.empty());
    l.ours = turn;
}

static bool keepRoof(const Inside& r, Object* box) {
    if (!il::isA(box, unity("BoxCollider"))) return false;
    float ceiling = r.span.at.y + r.span.size.y / 2;
    for (auto& s : r.place.solids)
        if (s.size.x > r.span.size.x * 0.6f && s.size.z > r.span.size.z * 0.6f) ceiling = std::max(ceiling, s.at.y + s.size.y / 2);
    ceiling += r.place.at.y;
    Object* t = places::transformOf(box);
    Vec3 up{0, 1, 0}, in = il::value(il::call(t, "InverseTransformDirection", {&up}, "Vector3"), Vec3{}), centre = places::vec(box, "get_center"), size = places::vec(box, "get_size");
    float *c = &centre.x, *s = &size.x, *d = &in.x;
    int axis = std::fabs(d[0]) > 0.99f ? 0 : std::fabs(d[1]) > 0.99f ? 1 : std::fabs(d[2]) > 0.99f ? 2 : -1;
    if (axis < 0) return false;
    Vec3 ends[2];
    for (int i = 0; i < 2; i++) {
        Vec3 p = centre;
        (&p.x)[axis] += (i ? 0.5f : -0.5f) * s[axis];
        ends[i] = il::value(il::call(t, "TransformPoint", {&p}, "Vector3"), Vec3{});
    }
    int top = ends[1].y > ends[0].y;
    float high = ends[top].y, low = ends[!top].y, tall = high - low;
    if (tall < 0.05f || high < ceiling + 0.08f || low > ceiling) return false;
    float keep = (high - ceiling) / tall, shift = s[axis] * (1 - keep) / 2;
    c[axis] += top ? shift : -shift, s[axis] *= keep;
    il::call(box, "set_center", {&centre}), il::call(box, "set_size", {&size});
    logf("insides: %s keeps %.2f m of roof", r.place.id.c_str(), high - ceiling);
    return true;
}

static void openWalls(const Inside& r, int room, Live& l) {
    std::vector<places::Gap> gaps;
    auto& groups = panes::data().groups;
    for (auto& b : panes::bodies()) {
        if (b->group < 0 || b->failed || std::hypot(groups[b->group].centre.x - r.place.at.x, groups[b->group].centre.z - r.place.at.z) > 40) continue;
        for (auto& s : b->sites) {
            if (!s.pane || b->parts[s.owner].moves || !(s.pane->flags & panes::Open) || !panes::holeOpen(s) || std::fabs(s.pane->normal.y) > 0.7f) continue;
            places::Spot mid;
            for (auto& q : s.pane->rim) mid.x += q.x / s.pane->rim.size(), mid.y += q.y / s.pane->rim.size(), mid.z += q.z / s.pane->rim.size();
            places::Spot n{s.pane->normal.x, s.pane->normal.y, s.pane->normal.z};
            std::pair<int, int> id{b->group, int(s.pane - groups[b->group].panes.data())};
            if (behind({mid.x, mid.y, mid.z}, {n.x, n.y, n.z}, std::binary_search(listed().begin(), listed().end(), id)) != room) continue;
            places::Gap g;
            g.at = places::toLocal(r.place, mid);
            places::Spot out = places::toLocal(r.place, {mid.x + n.x, mid.y, mid.z + n.z});
            g.yaw = std::atan2(out.x - g.at.x, out.z - g.at.z);
            for (auto& q : s.pane->rim) g.wide = std::max(g.wide, 2 * std::hypot(q.x - mid.x, q.z - mid.z)), g.high = std::max(g.high, 2 * std::fabs(q.y - mid.y));
            gaps.push_back(g);
        }
    }
    places::pierce(r.place, l.built, gaps);
}

static void edit(const Inside& r, Live& l) {
    l.edited = true;
    places::sink(r.place, l.built);
    Object *root = il::callStatic(unity("GameObject"), "Find", {il::str(r.root)}), *glass = panes::look(panes::Clear);
    if (!il::alive(root) || !glass) return logf("insides: %s, the building was not found", r.place.id.c_str());
    findKnocks(r, l);
    int windows = 0, hidden = 0, opened = 0;
    std::vector<Object*> mine;
    bool off = false;
    for (Object* part : under(root, "MeshRenderer")) {
        if (!il::alive(part)) continue;
        mine.push_back(part);
        if (hides(r, part)) il::call(part, "set_enabled", {&off}), hidden++;
        else if (!r.shared || beside(r, middleOf(part))) windows += clearWindows(part, glass, r.glow);
    }
    for (auto& b : panes::bodies()) {
        bool ours = false;
        for (auto& p : b->parts) {
            if (std::find(mine.begin(), mine.end(), p.renderer.object) == mine.end()) continue;
            ours = true;
            if (blind(nameOf(p.material.object), r.glow)) p.material.set(glass);
        }
        if (ours) b->stale = true;
    }
    for (auto& path : r.away) {
        Object* plant = il::callStatic(unity("GameObject"), "Find", {il::str(path)});
        if (!il::alive(plant)) { logf("insides: %s, %s was not found", r.place.id.c_str(), path.c_str()); continue; }
        for (Object* part : under(plant, "MeshRenderer"))
            if (il::alive(part)) il::call(part, "set_enabled", {&off}), hidden++;
    }
    std::vector<bool> found(r.off.size());
    for (Object* box : under(root, "Collider")) {
        if (!il::alive(box)) continue;
        Vec3 at = middleOfBlock(box);
        for (size_t i = 0; i < r.off.size(); i++) {
            places::Spot p = places::toWorld(r.place, r.off[i]);
            if (std::fabs(p.x - at.x) + std::fabs(p.y - at.y) + std::fabs(p.z - at.z) > 0.15f) continue;
            if (!keepRoof(r, box)) il::call(box, "set_enabled", {&off}), l.blocks.emplace_back().set(box);
            found[i] = true;
            break;
        }
    }
    for (size_t i = 0; i < found.size(); i++) {
        if (found[i]) opened++;
        else logf("insides: %s, no block at %.2f %.2f %.2f", r.place.id.c_str(), r.off[i].x, r.off[i].y, r.off[i].z);
    }
    logf("insides: %s, %d windows clear, %d parts hidden, %d of %d blocks gone", r.place.id.c_str(), windows, hidden, opened, (int)r.off.size());
}

static void holdBlocks(const Inside& r, Live& l) {
    bool off = false;
    for (auto& b : l.blocks) {
        if (!il::alive(b.object) || !il::value(il::call(b.object, "get_enabled"), false)) continue;
        il::call(b.object, "set_enabled", {&off});
        logf("insides: %s, %s came back and is gone again", r.place.id.c_str(), nameOf(b.object).c_str());
    }
}

static Object* coloured(const std::string& paint) {
    constexpr float tone = 0.71f;
    unsigned rgb = (unsigned)std::strtoul(paint.c_str() + std::min<size_t>(6, paint.size()), nullptr, 16);
    auto part = [&](int shift) { return std::min(float(rgb >> shift & 255) / 255 / tone, 1.f); };
    return props::skin("leaf_house", part(16), part(8), part(0));
}

static void hang(const Inside& r, Live& l) {
    Object *mesh = models::mesh("insides/leaf.mesh"), *wood = models::mesh("insides/leaf_house.mesh"), *brass = props::skin("leaf_house"), *frame = props::skin("leaf"), *glass = panes::look(panes::Clear);
    if (r.leaves.empty() || !mesh || !frame || !glass) return;
    for (size_t i = 0; i < r.leaves.size(); i++) {
        Object* paint = r.leaves[i].paint.empty() ? nullptr : coloured(r.leaves[i].paint);
        bool house = paint && wood && brass;
        std::string name = "leet door " + std::to_string(i);
        Object* made = house ? models::attach(places::transformOf(l.built.root.object), name, wood, {paint, glass, brass}, 0)
                             : models::attach(places::transformOf(l.built.root.object), name, mesh, {frame, glass, frame}, 0);
        if (!made) return;
        Vec3 at = places::vec(r.leaves[i].hinge), size{house ? 0.96f : 1.04f, 2.08f, 0.05f}, centre{house ? 0.48f : 0.53f, 1.05f, 0};
        il::call(places::transformOf(made), "set_localPosition", {&at});
        Object* box = il::call(made, "AddComponent", {il::typeOf(unity("BoxCollider"))}, "Type");
        if (il::alive(box)) il::call(box, "set_center", {&centre}), il::call(box, "set_size", {&size});
        auto& h = l.leaves.emplace_back();
        h.object.set(made), h.box.set(box);
    }
    places::Spot door = places::toWorld(r.place, r.door);
    l.prompt.make("leet inside door", places::vec(door), places::vec(r.doorSize), 2.6f);
}

static bool flying(const Inside& r, Live& l, float dt) {
    bool any = false;
    for (auto& h : l.leaves) any |= h.burst.on;
    if (!any) return false;
    any = false;
    for (size_t i = 0; i < l.leaves.size(); i++) {
        auto& h = l.leaves[i];
        float hit = h.burst.step(dt);
        any |= h.burst.on;
        if (!il::alive(h.object.object)) continue;
        float half = (r.leaves[i].yaw + r.leaves[i].swing * h.burst.at) * 0.00872665f;
        Quat q{0, std::sin(half), 0, std::cos(half)};
        il::call(places::transformOf(h.object.object), "set_localRotation", {&q});
        bool moving = h.burst.on;
        if (il::alive(h.box.object)) il::call(h.box.object, "set_isTrigger", {&moving});
        if (hit < 0.6f) continue;
        places::Spot at = places::toWorld(r.place, r.leaves[i].hinge);
        float loud = std::min(1.f, hit / 7);
        robbery::noise(robbery::Noise::Thud, {at.x, at.y + 1, at.z}, loud);
        robbery::noise(robbery::Noise::Rattle, {at.x, at.y + 1.4f, at.z}, loud * 0.8f);
    }
    l.swing = any ? 0.999f : 1;
    return any;
}

static void fling(const Inside& r, Live& l, float away) {
    l.open = true;
    for (size_t i = 0; i < l.leaves.size(); i++) l.leaves[i].burst.start(l.swing, i ? 5.2f : 7.f, i * 0.05f);
    places::Spot d = places::toWorld(r.place, r.door), in = places::toWorld(r.place, r.span.at);
    float x = in.x - d.x, z = in.z - d.z, n = std::max(0.1f, std::hypot(x, z));
    Vec3 lock{d.x, d.y, d.z};
    bool house = !r.leaves.empty() && !r.leaves[0].paint.empty();
    robbery::noise(robbery::Noise::Thud, {d.x, d.y, d.z}, 1);
    panes::play(house ? panes::Noise::Splinter : panes::Noise::Thump, lock, 1, 2);
    if (!house) ::sparks::burst({lock.x, lock.y, lock.z}, {x / n, 0.35f, z / n}, 34);
    if (away < 4) moves::jolt(7, 1.5f, -3.5f);
}

static void turn(const Inside& r, Live& l, float dt) {
    if (flying(r, l, dt)) return;
    float want = l.open ? 1.f : 0.f, before = l.swing;
    l.swing += std::clamp(want - l.swing, -dt * 1.9f, dt * 1.9f);
    bool moving = l.swing != want;
    if (before == l.swing && dt > 0) return;
    float eased = l.swing * l.swing * (3 - 2 * l.swing);
    for (size_t i = 0; i < l.leaves.size(); i++) {
        if (!il::alive(l.leaves[i].object.object)) continue;
        float half = (r.leaves[i].yaw + r.leaves[i].swing * eased) * 0.00872665f;
        Quat q{0, std::sin(half), 0, std::cos(half)};
        il::call(places::transformOf(l.leaves[i].object.object), "set_localRotation", {&q});
        if (il::alive(l.leaves[i].box.object)) il::call(l.leaves[i].box.object, "set_isTrigger", {&moving});
    }
}

static void door(const Frame& f, int i) {
    Inside& r = rooms()[i];
    Live& l = *live[i];
    if (l.leaves.empty()) return;
    bool forced = robbery::insideForced(i), may = openAt(r, minute()) || forced;
    places::Spot me = places::toLocal(r.place, places::spot(nights::feet(f)));
    float away = std::hypot(me.x - r.door.x, me.z - r.door.z);
    bool within = indoors(r, me);
    bool shut = !within && locks::shutterDown(locks::shutterKeys + 100 + i);
    if (shut) l.open = false;
    l.hush = robbery::breakingInto(i) ? 1.5f : std::max(0.f, l.hush - f.dt);
    bool mine = l.open || may || within;
    takeTurns(l, mine, shut || (!mine && (r.opens != r.closes || l.hush > 0)));
    if (forced && l.forced == 0 && !l.open && !shut && away < 40) {
        if (robbery::quietly() && away < 4) l.open = true;
        else fling(r, l, away);
    }
    l.forced = forced;
    if (shut) return turn(r, l, f.dt);
    l.prompt.say(l.open ? "Close the door" : may || within ? "Open the door" : "Closed");
    if (l.prompt.used(f, away < 2.8f) && (l.open || may || within)) l.open = !l.open, robbery::noise(robbery::Noise::Turn, {places::toWorld(r.place, r.door).x, nights::feet(f).y + 1, places::toWorld(r.place, r.door).z}, 0.6f);
    if (l.open && away > 9 && !(forced && !openAt(r, minute()))) l.open = false;
    turn(r, l, f.dt);
}

static void tick(const Frame& f) {
    if (!il::alive(f.player)) return;
    Vec3 me = nights::feet(f);
    for (size_t i = 0; i < live.size(); i++) {
        Inside& r = rooms()[i];
        Live& l = *live[i];
        float away = std::hypot(me.x - r.place.at.x, me.z - r.place.at.z);
        if (away > (l.near_ ? 95 : 80)) {
            if (l.near_) places::lamps(r.place, l.built, 0, false), l.near_ = false;
            continue;
        }
        l.near_ = true;
        if (l.built.failed) continue;
        if (!l.built.done) {
            places::buildStep(r.place, l.built);
            if (l.built.failed) logf("insides: %s could not be built", r.place.id.c_str()), places::remove(l.built), l.built.failed = true;
            continue;
        }
        if (!l.edited) {
            edit(r, l), hang(r, l), turn(r, l, 0);
            continue;
        }
        places::lampsNear(r.place, l.built, std::round(std::clamp((66 - away) / 20, 0.f, 1.f) * 25) / 25, places::toLocal(r.place, places::spot(me)), f.dt);
        if (away < 30 && (l.look -= f.dt) <= 0) l.look = 0.3f, openWalls(r, (int)i, l);
        if (away < 30 && (l.recheck -= f.dt) <= 0) l.recheck = 2, holdBlocks(r, l);
        door(f, (int)i);
    }
}

bool standing(int room) { return room >= 0 && room < (int)live.size() && live[(size_t)room]->built.done && live[(size_t)room]->edited; }
void smashed(int room, int lamp, int solid, bool gone) {
    if (!standing(room)) return;
    places::Built& b = live[(size_t)room]->built;
    if (lamp >= 0) places::snuff(b, lamp, gone);
    if (solid >= 0) places::lift(b, solid, gone);
}

static void leave() {
    for (auto& l : live) {
        l->prompt.remove();
        for (auto& h : l->leaves) h.object.set(nullptr), h.box.set(nullptr);
        places::remove(l->built);
        *l = {};
    }
}
}

extern const Module insidesModule;
const Module insidesModule{.name = "Insides", .load = insides::load, .tick = insides::tick, .leave = insides::leave};
