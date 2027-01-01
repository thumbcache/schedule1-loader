#include "club_door.hpp"
#include "glass_break.hpp"
#include "insides_core.hpp"
#include "models.hpp"
#include "places_build.hpp"
#include "robbery.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>

namespace insides {
struct Hung { il::Held object, box; };
struct Live {
    places::Built built;
    nights::Prompt prompt;
    std::vector<Hung> leaves;
    std::vector<il::Held> knocks;
    int ours = -1;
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
    logf("insides: %d rooms", (int)rooms().size());
}

static std::vector<Object*> under(Object* root, const char* type) {
    bool all = true;
    return il::array(il::call(root, "GetComponentsInChildren", {il::typeOf(unity(type)), &all}, "Type,Boolean"));
}

static Vec3 middleOf(Object* part) {
    struct { Vec3 middle, half; } b = il::value(il::call(part, "get_bounds"), decltype(b){});
    return b.middle;
}

static int clearWindows(Object* renderer, Object* glass, bool glow) {
    auto list = il::array(il::call(renderer, "get_sharedMaterials"));
    int changed = 0;
    for (auto& m : list) {
        std::string name = nameOf(m);
        if (name.find("window_opaque") != std::string::npos || name.find("Glass_opaque") != std::string::npos || (glow && name.find("window_illuminated") != std::string::npos)) m = glass, changed++;
    }
    if (!changed) return 0;
    Object* fresh = il::newArray(unity("Material"), list.size());
    if (!fresh) return 0;
    std::copy(list.begin(), list.end(), (Object**)((char*)fresh + 0x20));
    il::call(renderer, "set_sharedMaterials", {fresh});
    return changed;
}

static bool hides(const Inside& r, Object* part) {
    Object* t = panes::transformOf(part);
    std::string name = nameOf(part);
    Object* up = t ? il::call(t, "get_parent") : nullptr;
    std::string above = nameOf(up);
    return std::any_of(r.hide.begin(), r.hide.end(), [&](auto& h) { return h.find('/') != std::string::npos ? above + "/" + name == h : name.rfind(h, 0) == 0 || above.rfind(h, 0) == 0; });
}

static bool beside(const Inside& r, Vec3 at) {
    places::Spot p = places::toLocal(r.place, places::spot(at));
    auto in = [](float v, float mid, float size) { return std::fabs(v - mid) < size / 2 + 0.4f; };
    return in(p.x, r.span.at.x, r.span.size.x) && in(p.y, r.span.at.y, r.span.size.y) && in(p.z, r.span.at.z, r.span.size.z);
}

static void findKnocks(const Inside& r, Live& l, Object* root) {
    bool all = true;
    places::Spot door = places::toWorld(r.place, r.door);
    for (Object* d : il::array(il::call(root, "GetComponentsInChildren", {il::typeOf(il::cls("ScheduleOne.Doors", "StaticDoor")), &all}, "Type,Boolean"))) {
        Object* use = il::alive(d) ? il::get<Object*>(d, "IntObj", nullptr) : nullptr;
        if (!il::alive(use)) continue;
        Vec3 at = places::vec(places::transformOf(use), "get_position");
        if (std::hypot(at.x - door.x, at.z - door.z) < 1.8f && std::fabs(at.y - door.y) < 1.8f) l.knocks.emplace_back().set(il::call(use, "get_gameObject"));
    }
}

static void takeTurns(Live& l, bool mine) {
    if (l.knocks.empty() || l.ours == (int)mine) return;
    bool theirs = !mine;
    for (auto& k : l.knocks)
        if (il::alive(k.object)) il::call(k.object, "SetActive", {&theirs});
    l.prompt.show(mine);
    l.ours = mine;
}

static void edit(const Inside& r, Live& l) {
    l.edited = true;
    Object *root = il::callStatic(unity("GameObject"), "Find", {il::str(r.root)}), *glass = panes::look(panes::Clear);
    if (!il::alive(root) || !glass) return logf("insides: %s, the building was not found", r.place.id.c_str());
    findKnocks(r, l, root);
    int windows = 0, hidden = 0, opened = 0;
    bool off = false;
    for (Object* part : under(root, "MeshRenderer")) {
        if (!il::alive(part)) continue;
        if (hides(r, part)) il::call(part, "set_enabled", {&off}), hidden++;
        else if (!r.shared || beside(r, middleOf(part))) windows += clearWindows(part, glass, r.glow);
    }
    for (auto& path : r.away) {
        Object* plant = il::callStatic(unity("GameObject"), "Find", {il::str(path)});
        if (!il::alive(plant)) { logf("insides: %s, %s was not found", r.place.id.c_str(), path.c_str()); continue; }
        for (Object* part : under(plant, "MeshRenderer"))
            if (il::alive(part)) il::call(part, "set_enabled", {&off}), hidden++;
    }
    for (Object* box : under(root, "Collider")) {
        if (!il::alive(box) || !il::value(il::call(box, "get_enabled"), false)) continue;
        Vec3 at = middleOf(box);
        for (auto& o : r.off) {
            places::Spot p = places::toWorld(r.place, o);
            if (std::fabs(p.x - at.x) + std::fabs(p.y - at.y) + std::fabs(p.z - at.z) > 0.15f) continue;
            il::call(box, "set_enabled", {&off}), opened++;
            break;
        }
    }
    logf("insides: %s, %d windows clear, %d parts hidden, %d of %d blocks gone", r.place.id.c_str(), windows, hidden, opened, (int)r.off.size());
}

static void hang(const Inside& r, Live& l) {
    Object *mesh = models::mesh("insides/leaf.mesh"), *wood = models::mesh("insides/leaf_house.mesh"), *brass = places::paint("paint-b99a55"), *frame = places::paint("paint-1c1f22"), *glass = panes::look(panes::Clear), *grip = places::paint("paint-a8abaf");
    if (r.leaves.empty() || !mesh || !frame || !glass || !grip) return;
    for (size_t i = 0; i < r.leaves.size(); i++) {
        Object* paint = r.leaves[i].paint.empty() ? nullptr : places::paint(r.leaves[i].paint);
        bool house = paint && wood && brass;
        Object* made = house ? models::attach(places::transformOf(l.built.root.object), "leet door", wood, {paint, glass, brass}, 0)
                             : models::attach(places::transformOf(l.built.root.object), "leet door", mesh, {frame, glass, grip}, 0);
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

static void turn(const Inside& r, Live& l, float dt) {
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
    bool may = openAt(r, minute()) || robbery::insideForced(i);
    places::Spot me = places::toLocal(r.place, places::spot(nights::feet(f)));
    float away = std::hypot(me.x - r.door.x, me.z - r.door.z);
    bool within = std::fabs(me.x - r.span.at.x) < r.span.size.x / 2 && std::fabs(me.z - r.span.at.z) < r.span.size.z / 2;
    takeTurns(l, l.open || may || within);
    l.prompt.say(l.open ? "Close the door" : may || within ? "Open the door" : "Closed");
    if (l.prompt.used(f, away < 2.8f) && (l.open || may || within)) l.open = !l.open, robbery::noise(robbery::Noise::Turn, {places::toWorld(r.place, r.door).x, nights::feet(f).y + 1, places::toWorld(r.place, r.door).z}, 0.6f);
    if (l.open && away > 9) l.open = false;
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
        places::lamps(r.place, l.built, away < 45 ? 1.f : 0.f, false);
        door(f, (int)i);
    }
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
