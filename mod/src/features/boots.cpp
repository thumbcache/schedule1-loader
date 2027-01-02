#include "boots.hpp"
#include "breakin_car.hpp"
#include "camera_cast.hpp"
#include "cardoors_parts.hpp"
#include "club_door.hpp"
#include "models.hpp"
#include "places_build.hpp"
#include "props_world.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>
#include <memory>
#include <utility>

namespace cardoor {
namespace boots {
using use::Q;
struct Thing { il::Held object; V at; Q turn; float high = 0; bool prize = false; };
struct Leaf { il::Held part; V at; Q turn; bool twin = false; };
struct Side {
    float now = 0, goal = 0;
    bool held = false, filled = false, taken = false;
    Load load;
    il::Held lamp;
    std::vector<std::unique_ptr<Thing>> things;
};
struct Kept {
    il::Held vehicle, root, filter, from, was, body, bucket, piece[3], mesh[3];
    const Plan* plan = nullptr;
    boot::Lid lid;
    std::future<boot::Carved> coming;
    boot::Carved cut;
    bool carved = false, worn = false, dull = false;
    Axes axes;
    std::vector<std::unique_ptr<Leaf>> leaves;
    V last;
    Side side[Parts];
};
static auto& kept = *new std::vector<std::unique_ptr<Kept>>;
constexpr float farAway = 4.6f;

static Object* unity(const char* name) { return il::typeOf(il::cls("UnityEngine", name)); }
static Kept* of(Object* vehicle) {
    for (auto& k : kept)
        if (k->vehicle.object == vehicle) return k.get();
    return nullptr;
}
bool wears(Object* mesh) {
    return mesh && std::any_of(kept.begin(), kept.end(), [&](auto& k) { return k->worn && k->body.object == mesh; });
}
static use::Place placeOf(Object* t) { return {camera::vec(t, "get_position"), camera::quat(t, "get_rotation")}; }

static void leavesOf(Kept& k) {
    use::Place root = placeOf(k.root.object);
    Q back = use::inverse(root.facing);
    for (Object* t : il::under(il::get<Object*>(k.vehicle.object, "vehicleModel", nullptr), il::cls("UnityEngine", "Transform"))) {
        std::string name = il::text(il::call(t, "get_name"));
        bool twin = k.lid.twin && name == k.lid.twin;
        if (!twin && name != k.lid.part) continue;
        use::Place now = placeOf(t);
        auto& leaf = *k.leaves.emplace_back(std::make_unique<Leaf>());
        leaf.part.set(t), leaf.at = use::turn(back, now.at - root.at), leaf.turn = back * now.facing, leaf.twin = twin;
    }
}

static Kept* keep(Object* vehicle) {
    if (!il::alive(vehicle)) return nullptr;
    if (Kept* k = of(vehicle)) return k;
    Worn worn = wornBy(vehicle, false);
    const boot::Lid* lid = worn.plan ? boot::lidOf(worn.plan->code) : nullptr;
    if (!lid || !il::alive(worn.root)) return nullptr;
    auto made = std::make_unique<Kept>();
    made->vehicle.set(vehicle), made->root.set(worn.root), made->plan = worn.plan, made->lid = *lid;
    if (!lid->cut()) leavesOf(*made), logf("boots: %s has %d moving parts", lid->code, (int)made->leaves.size());
    return kept.emplace_back(std::move(made)).get();
}

static void carve(Kept& k) {
    if (!k.lid.cut() || k.worn || k.dull || k.coming.valid()) return;
    if (k.carved && il::alive(k.filter.object) && il::call(k.filter.object, "get_sharedMesh") == k.from.object) return;
    Worn worn = wornBy(k.vehicle.object, true);
    Object* filter = il::alive(worn.renderer) ? il::call(worn.renderer, "GetComponent", {unity("MeshFilter")}, "Type") : nullptr;
    Object* from = il::alive(filter) ? il::call(filter, "get_sharedMesh") : nullptr;
    Shape whole;
    k.carved = false;
    if (!from || !axesOf(camera::transformOf(worn.renderer), k.root.object, k.axes) || !read(from, k.axes, whole)) {
        k.dull = true;
        return logf("boots: %s cannot be read, its trunk stays shut", k.lid.code);
    }
    k.filter.set(filter), k.from.set(from);
    k.coming = std::async(std::launch::async, [whole = std::move(whole), lid = *boot::lidOf(k.lid.code), stays = worn.stays, clear = worn.clear] { return boot::carve(whole, lid, stays, clear); });
}

static void settle(Kept& k) {
    if (!k.coming.valid() || k.coming.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    k.cut = k.coming.get(), k.carved = k.cut.lid.triangles() > 0, k.dull = !k.carved;
    if (k.carved) k.lid = boot::fitted(*boot::lidOf(k.lid.code), k.cut);
    logf("boots: %s trunk cut, %d faces in the lid", k.lid.code, k.cut.lid.triangles());
}

static void takeOff(Kept& k) {
    if (!std::exchange(k.worn, false)) return;
    Object* now = il::alive(k.filter.object) ? il::call(k.filter.object, "get_sharedMesh") : nullptr;
    if (now && now == k.body.object && il::alive(k.was.object)) il::call(k.filter.object, "set_sharedMesh", {k.was.object});
    for (auto& p : k.piece) props::drop(p);
    for (auto& m : k.mesh) props::drop(m);
    props::drop(k.body), k.was.set(nullptr);
}

static bool putOn(Kept& k) {
    if (k.worn || !k.lid.cut()) return true;
    if (!k.carved || !il::alive(k.filter.object) || il::call(k.filter.object, "get_sharedMesh") != k.from.object) return false;
    Worn worn = wornBy(k.vehicle.object, true);
    Object* dark = places::paint("paint-2a2a2d");
    auto looks = il::alive(worn.renderer) ? il::array(il::call(worn.renderer, "get_sharedMaterials")) : std::vector<Object*>{};
    if (!il::alive(dark) || looks.empty()) return false;
    int layer = il::value(il::call(il::call(worn.renderer, "get_gameObject"), "get_layer"), 0);
    k.worn = true, k.was.set(k.from.object), k.body.set(meshOf(k.cut.body, &k.axes, {}));
    k.mesh[0].set(meshOf(k.cut.lid, nullptr, k.cut.pivot)), k.mesh[1].set(meshOf(k.cut.lining, nullptr, k.cut.pivot)), k.mesh[2].set(meshOf(k.cut.tub, nullptr, {}));
    bool ok = il::alive(k.body.object);
    for (auto& m : k.mesh) ok &= il::alive(m.object);
    if (ok) {
        k.piece[0].set(models::attach(k.root.object, "leet trunk lid", k.mesh[0].object, looks, layer));
        k.piece[2].set(models::attach(k.root.object, "leet trunk hold", k.mesh[2].object, {dark}, layer));
        if (il::alive(k.piece[0].object)) k.piece[1].set(models::attach(camera::transformOf(k.piece[0].object), "leet trunk lining", k.mesh[1].object, {dark}, layer));
    }
    for (auto& p : k.piece) ok &= il::alive(p.object);
    if (!ok) return takeOff(k), k.dull = true, logf("boots: the trunk of %s could not be made", k.lid.code), false;
    il::call(k.filter.object, "set_sharedMesh", {k.body.object});
    return true;
}

static float easy(float open) { return open * open * (3 - 2 * open); }
static void swing(Kept& k, float open) {
    float eased = easy(open);
    if (il::alive(k.piece[0].object)) props::set(k.piece[0].object, {k.lid.pivot, boot::turned(k.lid, eased)});
    if (!il::alive(k.root.object)) return;
    use::Place root = placeOf(k.root.object);
    for (auto& leaf : k.leaves) {
        if (!il::alive(leaf->part.object)) continue;
        Q turn = boot::turned(k.lid, eased, leaf->twin);
        V pivot = leaf->twin ? V{-k.lid.pivot.x, k.lid.pivot.y, k.lid.pivot.z} : k.lid.pivot, at = pivot + use::turn(turn, leaf->at - pivot);
        camera::put(leaf->part.object, "set_position", root.at + use::turn(root.facing, at)), camera::put(leaf->part.object, "set_rotation", root.facing * turn * leaf->turn);
    }
}

static void lamp(Side& s, Object* parent, V at, float range) {
    if (!il::alive(s.lamp.object)) {
        Object* made = props::anchor("leet trunk light", {});
        Object* light = il::alive(made) ? il::call(made, "AddComponent", {unity("Light")}, "Type") : nullptr;
        if (!il::alive(light)) return;
        bool stay = false;
        float color[4] = {1, 0.9f, 0.76f, 1};
        il::call(camera::transformOf(made), "SetParent", {parent, &stay}, "Transform,Boolean");
        il::call(light, "set_color", {color}), il::call(light, "set_range", {&range});
        s.lamp.set(made), props::set(made, {at, {}});
    }
    Object* light = il::call(s.lamp.object, "GetComponent", {unity("Light")}, "Type");
    float bright = s.now * 0.8f;
    if (il::alive(light)) il::call(light, "set_intensity", {&bright});
}

static void empty(Side& s) {
    for (auto& t : s.things) props::drop(t->object);
    s.things.clear(), s.filled = false, props::drop(s.lamp);
}

static void fill(Kept& k, Part part) {
    Side& s = k.side[part];
    if (s.filled || s.load.none) return;
    Object* parent = part == Trunk ? k.root.object : camera::transformOf(k.bucket.object);
    if (!il::alive(parent)) return;
    s.filled = true;
    int missing = 0;
    for (auto& laid : part == Trunk ? boot::trunk(s.load.seed, k.lid, s.load.what) : boot::glovebox(s.load.seed, s.load.what)) {
        Object* made = props::make(parent, laid.model);
        if (!il::alive(made)) { missing++; continue; }
        auto& t = *s.things.emplace_back(std::make_unique<Thing>());
        t.object.set(made), t.at = laid.at, t.turn = use::around({0, 1, 0}, laid.turn), t.high = laid.high, t.prize = laid.prize;
        props::set(made, {t.at, t.turn});
    }
    logf("boots: %s of %s holds %d things%s", part == Trunk ? "trunk" : "glovebox", k.lid.code, (int)s.things.size(), missing ? ", some could not be made" : "");
}

static Thing* prizeOf(Side& s) {
    for (auto& t : s.things)
        if (t->prize) return t.get();
    return nullptr;
}

void prepare(Object* vehicle) {
    if (Kept* k = keep(vehicle)) carve(*k);
}

bool ready(Object* vehicle, Part part) {
    Kept* k = keep(vehicle);
    if (!k) return false;
    if (part == Glove) return true;
    carve(*k);
    return k->lid.cut() ? k->worn || k->carved : !k->leaves.empty();
}

bool open(Object* vehicle, Part part, float share, const Load& load) {
    if (!ready(vehicle, part)) return false;
    Kept& k = *of(vehicle);
    Side& s = k.side[part];
    if (s.now <= 0 && !s.filled) s.load = load, s.taken = false;
    if (part == Glove && !il::alive(k.bucket.object)) {
        k.bucket.set(props::make(k.root.object, "glovebox"));
        if (!il::alive(k.bucket.object)) return false;
        props::set(k.bucket.object, {k.plan->dash, {}});
    }
    s.goal = use::clamp01(share), s.held = true;
    return true;
}

float shown(Object* vehicle, Part part) {
    Kept* k = of(vehicle);
    return k && k->side[part].goal > 0 ? k->side[part].now : 0;
}
bool bare(Object* vehicle, Part part) {
    Kept* k = of(vehicle);
    return k && k->side[part].filled && k->side[part].things.empty();
}
void shut(Object* vehicle, Part part) {
    if (Kept* k = of(vehicle)) k->side[part].goal = 0;
}

static boot::Dash dashOf(const Kept& k) {
    auto side = breakin::sideOf(k.plan->code, k.plan->code);
    return {k.plan->dash, side ? side->skin : 0.9f, k.plan->latch(), k.plan->hinge()};
}

breakin::Job liftJob(Object* vehicle, Part part, float ground) {
    Kept* k = keep(vehicle);
    if (!k) return {};
    use::Place car = placeOf(k->root.object);
    return part == Trunk ? boot::liftJob(k->lid, car, ground) : boot::dashJob(dashOf(*k), car, ground);
}

breakin::Job fetchJob(Object* vehicle, Part part, float ground) {
    Kept* k = of(vehicle);
    Thing* t = k ? prizeOf(k->side[part]) : nullptr;
    if (!t) return {};
    use::Place car = placeOf(k->root.object);
    return part == Trunk ? boot::fetchJob(k->lid, car, ground, t->at, t->high) : boot::dashFetch(dashOf(*k), car, ground, t->at, t->high);
}

void carry(Object* vehicle, Part part, const breakin::Job& job, float share) {
    Kept* k = of(vehicle);
    Thing* t = k ? prizeOf(k->side[part]) : nullptr;
    if (!t || !il::alive(t->object.object)) return;
    breakin::Item now = breakin::fetchAt(job, share * job.seconds);
    use::Place root = breakin::rootOf(job);
    if (now.gone) return props::drop(t->object);
    if (now.held) props::put(t->object.object, {root.at + use::turn(root.facing, now.place.at), root.facing * now.place.facing * t->turn});
}

void toEye(Object* vehicle, Part part, float share) {
    Kept* k = of(vehicle);
    Thing* t = k ? prizeOf(k->side[part]) : nullptr;
    Object* eye = camera::transformOf(il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerCamera")));
    Object* bucket = k ? camera::transformOf(k->bucket.object) : nullptr;
    if (!t || !il::alive(t->object.object) || !eye || !bucket) return;
    if (share >= 1) return props::drop(t->object);
    use::Place tray = placeOf(bucket);
    V from = tray.at + use::turn(tray.facing, t->at), to = camera::vec(eye, "get_position") + V{0, -0.45f, 0};
    float u = share * share * (3 - 2 * share);
    props::put(t->object.object, {from + (to - from) * u + V{0, 0.1f * std::sin(u * 3.14159f), 0}, tray.facing * t->turn});
}

static void step(Kept& k, Part part, V me, float dt) {
    Side& s = k.side[part];
    bool held = std::exchange(s.held, false);
    float away = use::length(placeOf(k.root.object).at - me);
    if (!held && (s.goal < 1 || away > farAway)) s.goal = 0;
    if (s.now <= 0 && s.goal <= 0) {
        if (s.filled) empty(s);
        if (part == Glove) props::drop(k.bucket);
        return;
    }
    if (part == Trunk && !putOn(k)) return;
    float rate = held && s.goal < 1 ? 9.f : 1.7f;
    s.now += std::clamp(s.goal - s.now, -rate * dt, rate * dt);
    if (s.now > 0.02f) fill(k, part);
    if (part == Trunk) swing(k, s.now), lamp(s, k.root.object, k.lid.floor + V{0, k.lid.room.y * 0.8f, 0}, 1.5f);
    else if (il::alive(k.bucket.object)) props::set(k.bucket.object, {k.plan->dash, use::around({1, 0, 0}, -boot::glassFall * easy(s.now))}), lamp(s, camera::transformOf(k.bucket.object), {0, 0.12f, 0.06f}, 0.6f);
}

static bool onTop(const Kept& k) { return !il::alive(k.filter.object) || !cardoor::wears(il::call(k.filter.object, "get_sharedMesh")); }

static void drop(Kept& k) {
    if (il::alive(k.vehicle.object) && il::alive(k.root.object)) swing(k, 0);
    takeOff(k);
    for (auto& s : k.side) empty(s);
    props::drop(k.bucket);
    for (auto& leaf : k.leaves) leaf->part.set(nullptr);
    for (auto* held : {&k.vehicle, &k.root, &k.filter, &k.from, &k.was}) held->set(nullptr);
    k.leaves.clear();
}

void tick(const Frame& f) {
    if (f.paused || !il::alive(f.player)) return;
    Vec3 feet = nights::feet(f);
    V me{feet.x, feet.y, feet.z};
    for (size_t i = 0; i < kept.size();) {
        Kept& k = *kept[i];
        bool there = il::alive(k.vehicle.object) && il::alive(k.root.object), idle = k.side[0].now <= 0 && k.side[1].now <= 0 && k.side[0].goal <= 0 && k.side[1].goal <= 0;
        bool waits = k.coming.valid() && k.coming.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
        if (!waits && (!there || (idle && onTop(k) && use::length(placeOf(k.root.object).at - me) > 9))) {
            drop(k), kept.erase(kept.begin() + (long)i);
            continue;
        }
        i++;
        if (!there) continue;
        V at = placeOf(k.root.object).at;
        if (f.dt > 0 && use::length(at - std::exchange(k.last, at)) > 2 * f.dt) k.side[Trunk].goal = 0;
        settle(k), step(k, Trunk, me, f.dt), step(k, Glove, me, f.dt);
        if (k.worn && k.side[Trunk].now <= 0 && k.side[Trunk].goal <= 0 && onTop(k)) takeOff(k);
    }
}

void leave() {
    for (auto& k : kept) drop(*k);
    kept.clear();
}
}

bool stash(Object* vehicle, const Stash& now) {
    boots::Load load;
    load.none = true;
    return boots::open(vehicle, now.boot ? boots::Trunk : boots::Glove, now.open, load);
}

bool gloveAt(Object* vehicle, V& out) {
    Worn worn = wornBy(vehicle, false);
    if (!worn.plan || !il::alive(worn.root)) return false;
    V at = worn.plan->dash;
    bool ok = false;
    Vec3 world = il::value(il::call(worn.root, "TransformPoint", {&at}, "Vector3", &ok), Vec3{});
    out = {world.x, world.y, world.z};
    return ok;
}
}
