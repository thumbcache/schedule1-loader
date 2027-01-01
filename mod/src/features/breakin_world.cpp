#include "breakin.hpp"
#include <random>
#include "camera_cast.hpp"
#include "il2cpp.hpp"
#include "models.hpp"
#include "moves.hpp"
#include "weapons.hpp"
#include <chrono>
#include <future>
#include <map>
#include <optional>

namespace breakin {
using robbery::Noise;
static V plain(Vec3 p) { return {p.x, p.y, p.z}; }
static robbery::Spot spot(V p) { return {p.x, p.y, p.z}; }

struct Known { std::string key; Reach reach; bool any = false, more = false; std::future<Reach> coming; };
struct Leaf { il::Held transform; Q rest; };
static std::map<const Front*, Known> known;
static std::optional<Hold> asked;
static Run run;
static Hold current;
static Leaf leaf;
static bool turnedAway;
static float clicks;

static bool open(const panes::Site& site) { return site.pane && panes::holeOpen(site); }

static panes::Body* bodyOf(int group) {
    for (auto& b : panes::bodies())
        if (b->group == group && !b->failed) return b.get();
    return nullptr;
}

static Hole holeOf(panes::Body& body, int index, const Doorway& way, float back) {
    const panes::Site& site = body.sites[index];
    panes::Pose pose = panes::frameOf(body, site.owner);
    Hole hole;
    hole.back = back;
    auto flat = [&](cut::P p) {
        V at = way.in(plain(pose.out(site.flat.at(p))));
        hole.front = std::min(hole.front, at.z - 0.012f), hole.back = std::max(hole.back, at.z + site.flat.depth + 0.012f);
        return cut::P{at.x, at.y};
    };
    for (cut::P p : site.flat.rim) hole.rim.push_back(flat(p));
    for (auto& tooth : cut::teeth(site.flat.rim, site.hit, panes::seedOf(body, index), site.make)) {
        cut::Shape& left = hole.left.emplace_back();
        for (cut::P p : tooth) left.push_back(flat(p));
    }
    return hole;
}

static float floorAt(V at, float feet) {
    camera::Hit ground = camera::ray({at.x, feet + 0.6f, at.z}, {0, -1, 0}, 1.2f, camera::SolidBody);
    return ground.any && ground.normal.y > 0.7f ? ground.point.y : feet;
}

bool glassGone(const Front* front) {
    if (!front) return false;
    for (auto& g : front->glass)
        if (panes::holeOpen(g.group, g.pane)) return true;
    return false;
}

static const Known& knownFor(const Front& front, float feet) {
    std::string key;
    for (auto& g : front.glass) {
        panes::Body* b = bodyOf(g.group);
        const panes::Site* s = b && g.pane < (int)b->sites.size() ? &b->sites[g.pane] : nullptr;
        key += s ? std::to_string((int)s->state) + "," + std::to_string((int)(s->hit.x * 500)) + "," + std::to_string((int)(s->hit.y * 500)) + ";" : "-;";
    }
    Doorway way = facing(front.lock, front.out);
    float floor = floorAt(front.lock + way.out * 0.5f, feet) - front.lock.y;
    key += std::to_string((int)std::lround(floor * 25));
    Known& k = known[&front];
    if (k.coming.valid()) {
        if (k.coming.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return k;
        k.reach = k.coming.get();
        logf("breakin: hole at %s %s", front.name, k.reach.why == Why::Fine ? "ok" : k.reach.why == Why::Small ? "too small" : "too far from the lock");
    }
    if (k.key == key) return k;
    k.key = key, k.reach = {}, k.any = k.more = false;
    std::vector<Hole> holes;
    for (auto& g : front.glass) {
        panes::Body* b = bodyOf(g.group);
        const panes::Site* s = b && g.pane < (int)b->sites.size() ? &b->sites[g.pane] : nullptr;
        if (!s || !open(*s)) {
            k.more |= !s || !panes::boarded(*s);
            continue;
        }
        k.any = true;
        holes.push_back(holeOf(*b, g.pane, way, front.back));
        holes.back().rim = openPart(g, holes.back().rim);
    }
    if (holes.empty()) return k;
    k.coming = std::async(std::launch::async, [holes, floor, leaf = front.back] {
        Reach r;
        for (auto& hole : holes)
            if (r = plan(hole, {{0, 0, gripDepth(hole, leaf)}, floor, true}); r.why == Why::Fine) break;
        return r;
    });
    return k;
}

Look lookAt(const Front* front, const Frame& f) {
    if (!front || front->glass.empty() || !il::alive(f.player) || !glassGone(front)) return {};
    V feet = moves::feetNow();
    Doorway way = facing(front->lock, front->out);
    V here = way.in(feet);
    if (here.z > -0.2f || std::abs(here.y) > 2) return {};
    const Known& k = knownFor(*front, feet.y);
    if (k.coming.valid()) return {Chance::None, front->lock};
    if (k.reach.why != Why::Fine) return {k.any && k.more ? Chance::More : Chance::None, front->lock};
    V stand = way.to(standOf(k.reach)), gap = stand - feet;
    return {std::hypot(gap.x, gap.z) < 1.1f ? Chance::Now : Chance::None, front->lock};
}

static V faceOf(Object* o) { return use::turn(camera::quat(camera::transformOf(o), "get_rotation"), {0, 0, 1}); }

static Job atDoor(const Front& front, Kind kind, V feet) {
    Doorway way = facing(front.lock, front.out);
    Job j;
    j.kind = kind, j.yaw = way.yaw();
    j.at = front.lock + way.out * gapOf(kind);
    j.at.y = floorAt(j.at, feet.y), j.floor = j.at.y - front.lock.y;
    return j;
}

static Job atCar(const Hold& h, Kind kind, V feet, V look, float high) {
    if (h.exact) {
        Doorway way = facing({h.hand.x, feet.y + high, h.hand.z}, {h.out.x, 0, h.out.z});
        Job j;
        j.kind = kind, j.yaw = way.yaw(), j.at = way.origin + way.out * gapOf(kind), j.at.y = feet.y, j.floor = -high;
        return j;
    }
    V centre{h.place.x, feet.y, h.place.z}, ahead = use::unit(V{look.x, 0, look.z}, use::unit(centre - feet));
    V eye = feet + V{0, high, 0};
    camera::Hit side = camera::ray(eye, ahead, 1.8f, camera::SolidView);
    if (!side.any) side = camera::ray(eye, ahead = use::unit(V{centre.x - feet.x, 0, centre.z - feet.z}), 2.5f, camera::SolidView);
    V out = side.any && std::abs(side.normal.y) < 0.7f ? side.normal : -ahead;
    Doorway way = facing(side.any ? side.point : eye + ahead * gapOf(kind), out);
    Job j;
    j.kind = kind, j.yaw = way.yaw(), j.at = way.origin + way.out * gapOf(kind), j.at.y = feet.y, j.floor = -high;
    return j;
}

static std::optional<Job> throughWindow(const Hold& h, V feet) {
    if (!h.body || h.site < 0 || h.site >= (int)h.body->sites.size() || !open(h.body->sites[h.site])) return std::nullopt;
    const panes::Site& site = h.body->sites[h.site];
    panes::Pose pose = panes::frameOf(*h.body, site.owner);
    V centre = plain(pose.out(site.flat.at(cut::middle(site.flat.rim)))), out = plain(panes::turned(pose.turn, site.flat.n));
    if (std::abs(out.y) > 0.75f) return std::nullopt;
    if (use::dot(out, feet - centre) < 0) out = -out;
    Doorway way = facing(centre, out);
    Hole hole = holeOf(*h.body, h.site, way, 0.03f);
    cut::Box box(hole.rim);
    for (float low : {0.16f, 0.06f, -0.06f}) {
        Reach r = plan(hole, {{0, box.low.y - low, hole.back + 0.2f}, feet.y - centre.y, false});
        if (r.why != Why::Fine) continue;
        Job j;
        j.kind = Kind::Grab, j.reach = r, j.yaw = way.yaw(), j.at = way.to(standOf(r)), j.at.y = feet.y, j.floor = r.floor;
        return j;
    }
    return std::nullopt;
}

static Job jobFor(const Hold& h, const Frame& f) {
    V feet = moves::feetNow(), look = faceOf(f.camera);
    const std::string& v = h.verb;
    bool shop = v == "door" || v == "pry" || v == "reach", home = v == "pick" || v == "kick" || v == "unlatch";
    const Front* front = shop ? frontOf(h.n, -1) : home ? frontOf(-1, h.n) : v == "heist" ? frontOf(-1, -1) : nullptr;
    Job j;
    if (front && (v == "reach" || v == "unlatch")) {
        const Known& k = knownFor(*front, feet.y);
        if (k.reach.why != Why::Fine) return j;
        Doorway way = facing(front->lock, front->out);
        j.kind = Kind::Reach, j.reach = k.reach, j.yaw = way.yaw(), j.at = way.to(standOf(k.reach));
        j.at.y = front->lock.y + k.reach.floor, j.floor = k.reach.floor;
    } else if (front) j = atDoor(*front, v == "door" ? Kind::Ram : v == "kick" ? Kind::Kick : Kind::Lock, feet);
    else if (v == "carforce") j = atCar(h, Kind::Pull, feet, look, 0.92f);
    else if (v == "carpry") j = atCar(h, Kind::Pry, feet, look, 1.28f);
    else if (v == "glove") j = throughWindow(h, feet).value_or(atCar(h, Kind::Rummage, feet, look, 0.95f));
    else if (v == "take") j = atCar(h, Kind::Rummage, feet, look, std::clamp(h.hand.y - feet.y, 0.35f, 1.5f));
    else if (v == "snip" || v == "grind") j = atCar(h, Kind::Pry, feet, look, 0.75f);
    else if (v == "takelock") j = atCar(h, Kind::Lock, feet, look, 1.05f);
    else if (v == "takedoor") j = atCar(h, Kind::Ram, feet, look, 1.05f);
    else if (v == "trunk") j = atCar(h, Kind::Rummage, feet, look, 0.85f);
    static std::map<Kind, int> last;
    static std::minstd_rand dice{std::random_device{}()};
    j.seconds = h.seconds;
    if (v == "smash") j.kind = Kind::Smash;
    auto [before, first] = last.try_emplace(j.kind, -1);
    j.style = before->second = nextStyle(j.kind, before->second, (uint32_t)dice());
    if (j.kind == Kind::Smash) {
        float high = std::clamp(h.hand.y - feet.y, 0.5f, 1.45f);
        j.style = j.style % 2 + (high < 1 ? 2 : 0);
        Doorway way = facing({h.hand.x, feet.y + high, h.hand.z}, use::unit(V{h.out.x, 0, h.out.z}));
        j.yaw = way.yaw(), j.at = way.origin + way.out * gapOf(j.kind, j.style), j.at.y = feet.y, j.floor = -high;
    }
    V gap = j.at - feet;
    if (std::hypot(gap.x, gap.z) > 2.4f) j.kind = Kind::None;
    return j;
}

static bool batched(Object* renderer) { return il::value(il::call(renderer, "get_isPartOfStaticBatch"), true); }

static Object* leafUnder(Object* t, int deep) {
    if (!il::alive(t) || deep > 6) return nullptr;
    Object* renderer = panes::component(t, "MeshRenderer");
    std::string name = il::text(il::call(t, "get_name"));
    if (renderer && !batched(renderer) && name.find("rame") == std::string::npos && (name.find("oor") != std::string::npos || name.find("eaf") != std::string::npos)) return t;
    int count = il::value(il::call(t, "get_childCount"), 0);
    for (int i = 0; i < count; i++)
        if (Object* found = leafUnder(il::call(t, "GetChild", {&i}), deep + 1)) return found;
    return nullptr;
}

static void letDoor() {
    if (il::alive(leaf.transform.object)) camera::put(leaf.transform.object, "set_localRotation", leaf.rest);
    leaf.transform.set(nullptr);
}
static void takeDoor(Object* door) {
    letDoor();
    Object* t = il::alive(door) ? leafUnder(camera::transformOf(door), 0) : nullptr;
    if (!t) return;
    leaf.transform.set(t), leaf.rest = camera::quat(t, "get_localRotation");
}
static void shake(float much) {
    if (!il::alive(leaf.transform.object)) return;
    camera::put(leaf.transform.object, "set_localRotation", leaf.rest * use::around({0, 1, 0}, much * 0.7f));
}

static void end() {
    moves::rest(), letDoor();
    run.stop();
}

static void sounds(float before, float dt) {
    robbery::Spot at = spot(run.job.at);
    for (auto& b : blows(run.job))
        if (run.job.kind != Kind::Smash && before < b.at && run.share >= b.at) robbery::noise(run.job.kind == Kind::Pull ? Noise::Rattle : Noise::Thud, at, b.last ? 1.f : 0.75f);
    if (run.job.kind == Kind::Lock || run.job.kind == Kind::Pry) {
        if ((clicks -= dt) <= 0 && run.share > 0.12f) robbery::noise(Noise::Scratch, at, 0.3f), clicks = 0.45f + 0.35f * std::abs(std::sin(run.time * 7));
        if (before < 0.93f && run.share >= 0.93f) robbery::noise(Noise::Turn, at, 0.8f);
    }
    if (run.job.kind == Kind::Reach) {
        if (before < 0.3f && run.share >= 0.3f) robbery::noise(Noise::Cloth, at, 0.35f);
        if (before < 0.5f && run.share >= 0.5f) robbery::noise(Noise::Scratch, at, 0.3f);
        if (before < 0.68f && run.share >= 0.68f) robbery::noise(Noise::Turn, at, 0.6f);
    }
}

static bool screenOpen(const Frame& f) { return f.covered || f.paused || il::value(il::call(f.camera, "get_ActiveUIElementCount"), 0) > 0; }

static bool readWork(const std::string& text, float seconds, moves::Doing& out);
static void showTools(Object* owner, const int (&tool)[2], Object* const (&hand)[2], float shown);

bool ready() { return !run.on || !run.retreat; }
bool refused() { return turnedAway; }
void hold(const Hold& now) { asked = now; }

void tick(const Frame& f) {
    static bool helped;
    if (!helped) helped = true, moves::help({readWork, showTools});
    std::optional<Hold> now = std::exchange(asked, std::nullopt);
    turnedAway = false;
    bool danger = !moves::free() || screenOpen(f);
    if (now && !run.on && !danger) {
        if (Job job = jobFor(*now, f); job.kind != Kind::None) {
            run.begin(job), current = *now, clicks = 0.2f;
            if (!blows(job).empty()) takeDoor(now->door);
            logf("breakin: %s, pose %d, way %d", now->verb.c_str(), (int)job.kind, job.style);
        }
    }
    if (!run.on) return;
    bool same = now && now->verb == current.verb && now->n == current.n;
    V feet = moves::feetNow(), gap = run.job.at - feet;
    float before = run.share, away = std::hypot(gap.x, gap.z);
    if (same && armIn(run.job.kind) && beatAt(now->share).s > 0.02f && away > 0.12f) same = false, turnedAway = true;
    run.step(now ? now->share : 0, same, danger, f.dt);
    if (run.done) run.share = 1, sounds(before, f.dt);
    if (!run.on) return end();
    sounds(before, f.dt);
    shake(shakeOf(run.job, run.share));
    moves::Task t;
    t.figure = run.figure(), t.root = run.root(feet), t.stand = run.job.at, t.hold = true;
    t.lean = use::turn(t.root.facing, eyeOf(t.figure) - standingEye()) + V{t.root.at.x - feet.x, 0, t.root.at.z - feet.z};
    if (float size = use::length(t.lean); size > 0.7f) t.lean = t.lean * (0.7f / size);
    Tools tools = toolsOf(run.job.kind);
    for (int i = 0; i < 2; i++) t.tool[i] = tools.shown ? tools.kind[i] : -1;
    t.shared = pack(run.job);
    moves::work(t);
}

static bool readWork(const std::string& text, float seconds, moves::Doing& out) {
    static std::map<std::string, Job> read;
    if (read.size() > 24) read.clear();
    auto [it, fresh] = read.try_emplace(text);
    if (fresh) unpack(text, it->second);
    const Job& job = it->second;
    if (job.kind == Kind::None || seconds > job.seconds + 1) return false;
    use::Place root = rootOf(job);
    if (V gap = root.at - out.root.at; use::length(gap) > 1.6f) return false;
    float share = use::clamp01(seconds / job.seconds);
    out.figure = figureOf(job, share, seconds, beatAt(share));
    out.root = {use::mix(out.root.at, root.at, use::ramp(share, 0, Run::approach)), root.facing};
    Tools tools = toolsOf(job.kind);
    for (int i = 0; i < 2; i++) out.tool[i] = tools.shown ? tools.kind[i] : -1;
    return true;
}

struct Grip { il::Held made; int kind = -1; };
struct Pair { Grip side[2]; };
static std::map<Object*, Pair>& grips = *new std::map<Object*, Pair>;

static void drop(Grip& g) {
    if (il::alive(g.made.object)) il::callStatic(il::cls("UnityEngine", "Object"), "Destroy", {g.made.object}, "Object");
    g.made.set(nullptr), g.kind = -1;
}

static Object* makeTool(int kind, Object* hand) {
    static const char* const files[ToolCount] = {"robbery/pick.mesh", "robbery/tension.mesh", "robbery/bar.mesh"};
    Object* gun = weapons::findDefinition("m1911");
    Object* donor = gun ? weapons::donorMaterial(il::get<Object*>(gun, "Equippable", nullptr)) : nullptr;
    Object* mesh = donor ? models::mesh(files[kind]) : nullptr;
    if (!mesh) return nullptr;
    std::vector<Object*> looks = {models::material(donor, "", 0.6f, 0.61f, 0.63f, 1, 0.62f)};
    if (models::submeshes(files[kind]) > 1) looks.push_back(kind == Bar ? models::material(donor, "", 0.42f, 0.07f, 0.05f, 0, 0.38f) : models::material(donor, "", 0.05f, 0.05f, 0.055f, 0, 0.3f));
    return models::attach(hand, "leet break tool", mesh, looks, 0);
}

static void showTools(Object* owner, const int (&tool)[2], Object* const (&hand)[2], float shown) {
    auto it = grips.find(owner);
    bool wanted = shown > 0.5f && (tool[0] >= 0 || tool[1] >= 0);
    if (it == grips.end() && !wanted) return;
    Pair& pair = grips[owner];
    for (int i = 0; i < 2; i++) {
        Grip& g = pair.side[i];
        int kind = wanted && il::alive(hand[i]) && tool[i] < ToolCount ? tool[i] : -1;
        if (kind != g.kind) {
            drop(g), g.kind = kind;
            if (kind >= 0) g.made.set(makeTool(kind, hand[i]));
        }
        if (kind < 0 || !il::alive(g.made.object)) continue;
        Object* t = camera::transformOf(g.made.object);
        Q turn = camera::quat(hand[i], "get_rotation");
        use::Place at = toolIn(kind);
        V size = camera::vec(hand[i], "get_lossyScale");
        camera::put(t, "set_localScale", V{1 / std::max(size.x, 1e-4f), 1 / std::max(size.y, 1e-4f), 1 / std::max(size.z, 1e-4f)});
        camera::put(t, "set_position", camera::vec(hand[i], "get_position") + use::turn(turn, at.at));
        camera::put(t, "set_rotation", turn * at.facing);
    }
    if (!wanted) grips.erase(owner);
}

void clear() {
    end();
    for (auto& [owner, pair] : grips) drop(pair.side[0]), drop(pair.side[1]);
    grips.clear(), known.clear(), asked.reset();
    turnedAway = false;
}
}
