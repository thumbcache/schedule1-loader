#include "breakin.hpp"
#include <random>
#include "camera.hpp"
#include "camera_cast.hpp"
#include "il2cpp.hpp"
#include "models.hpp"
#include "moves.hpp"
#include "places_build.hpp"
#include "props_world.hpp"
#include "safes_core.hpp"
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
struct Through { panes::Body* body = nullptr; int site = -1; std::string key; Doorway way; std::future<Reach> coming; Reach reach; bool ready = false; };
static auto& through = *new Through;
static std::optional<Hold> asked;
static Run run;
static Hold current;
static Leaf leaf;
static bool turnedAway;
static float clicks;
struct Ride { il::Held car; use::Place was; float moved = 0; };
static auto& ride = *new Ride;
struct Told { int part = -1; bool seen = false; };
static Told told;
static const char* const names[] = {"none", "reach", "lock", "ram", "kick", "pull", "pry", "grab", "rummage", "smash", "grind", "snip", "crack", "open", "scoop", "till", "unlatch", "drag", "climb", "sow", "water", "harvest", "bench", "tug", "lift", "fetch", "coins"};
static_assert(std::size(names) == (size_t)Kind::Count);
static const char* nameOf(Kind kind) { return names[(size_t)kind]; }
static auto& running = *new std::vector<Work>;
std::vector<Work> works() { return std::exchange(running, {}); }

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

enum class Plan { None, Coming, Ready };
static Plan throughWindow(const Hold& h, V feet, Job& j) {
    if (!h.body || h.site < 0 || h.site >= (int)h.body->sites.size() || !open(h.body->sites[h.site])) return Plan::None;
    const panes::Site& site = h.body->sites[h.site];
    panes::Pose pose = panes::frameOf(*h.body, site.owner);
    V centre = plain(pose.out(site.flat.at(cut::middle(site.flat.rim)))), out = plain(panes::turned(pose.turn, site.flat.n));
    if (std::abs(out.y) > 0.75f) return Plan::None;
    if (use::dot(out, feet - centre) < 0) out = -out;
    Doorway way = facing(centre, out);
    std::string key = std::to_string((int)site.state) + "," + std::to_string((int)(site.hit.x * 500)) + "," + std::to_string((int)(site.hit.y * 500)) + "," + std::to_string((int)std::lround((feet.y - centre.y) * 25)) + "," + std::to_string((int)std::lround(way.yaw() / 4));
    bool same = through.body == h.body && through.site == h.site && through.key == key;
    if (through.coming.valid()) {
        if (through.coming.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return Plan::Coming;
        through.reach = through.coming.get(), through.ready = true;
    }
    if (!same) {
        through.body = h.body, through.site = h.site, through.key = key, through.way = way, through.reach = {}, through.ready = false;
        through.coming = std::async(std::launch::async, [hole = holeOf(*h.body, h.site, way, 0.03f), floor = feet.y - centre.y] {
            Reach r;
            cut::Box box(hole.rim);
            for (float low : {0.16f, 0.06f, -0.06f})
                if (r = plan(hole, {{0, box.low.y - low, hole.back + 0.2f}, floor, false}); r.why == Why::Fine) break;
            return r;
        });
        return Plan::Coming;
    }
    if (!through.ready || through.reach.why != Why::Fine) return Plan::None;
    const Reach& r = through.reach;
    j.kind = Kind::Grab, j.reach = r, j.yaw = way.yaw(), j.at = way.to(standOf(r)), j.at.y = feet.y, j.floor = r.floor;
    return Plan::Ready;
}

static Job jobFor(const Hold& h, const Frame& f) {
    V feet = moves::feetNow(), look = faceOf(f.camera);
    const std::string& v = h.verb;
    bool shop = v == "door" || v == "pry" || v == "reach", home = v == "pick" || v == "kick" || v == "unlatch";
    const Front* front = shop ? frontOf(h.n, -1) : home ? frontOf(-1, h.n) : v == "heist" ? frontOf(-1, -1) : nullptr;
    Job j = h.job;
    if (j.kind != Kind::None) {
    } else if (front && (v == "reach" || v == "unlatch")) {
        const Known& k = knownFor(*front, feet.y);
        if (k.reach.why != Why::Fine) return j;
        Doorway way = facing(front->lock, front->out);
        j.kind = Kind::Reach, j.reach = k.reach, j.yaw = way.yaw(), j.at = way.to(standOf(k.reach));
        j.at.y = front->lock.y + k.reach.floor, j.floor = k.reach.floor;
    } else if (front) j = atDoor(*front, v == "door" ? Kind::Ram : v == "kick" ? Kind::Kick : h.bar ? Kind::Pry : Kind::Lock, feet);
    else if (v == "carforce") j = atCar(h, Kind::Pull, feet, look, 0.92f);
    else if (v == "carpry") j = atCar(h, Kind::Pry, feet, look, 1.28f);
    else if (v == "glove") {
        Plan plan = throughWindow(h, feet, j);
        if (plan == Plan::Coming) return {};
        if (plan == Plan::None) j = atCar(h, Kind::Rummage, feet, look, 0.95f);
    }
    else if (v == "take") j = atCar(h, Kind::Rummage, feet, look, std::clamp(h.hand.y - feet.y, 0.35f, 1.5f));
    else if (v == "snip" || v == "grind") j = atCar(h, v == "snip" ? Kind::Snip : Kind::Grind, feet, look, std::clamp(h.hand.y - feet.y, 0.3f, 1.2f));
    else if (v == "takelock") j = atCar(h, Kind::Lock, feet, look, 1.05f);
    else if (v == "takedoor") j = atCar(h, h.bar ? Kind::Pry : Kind::Ram, feet, look, h.bar ? 1.15f : 1.05f);
    else if (v == "trunk") j = atCar(h, Kind::Rummage, feet, look, 0.85f);
    static std::map<Kind, int> last;
    static std::minstd_rand dice{std::random_device{}()};
    j.seconds = h.seconds;
    if (v == "smash") j.kind = Kind::Smash;
    auto [before, first] = last.try_emplace(j.kind, -1);
    if (!placedIn(j.kind)) j.style = before->second = nextStyle(j.kind, before->second, (uint32_t)dice());
    if (j.kind == Kind::Smash) {
        float high = std::clamp(h.hand.y - feet.y, 0.5f, 1.45f);
        j.style = j.style % 2 + (high < 1 ? 2 : 0);
        Doorway way = facing({h.hand.x, feet.y + high, h.hand.z}, use::unit(V{h.out.x, 0, h.out.z}));
        j.yaw = way.yaw(), j.at = way.origin + way.out * gapOf(j.kind, j.style), j.at.y = feet.y, j.floor = -high;
    }
    V gap = j.at - feet;
    if (float away = std::hypot(gap.x, gap.z); away > 2.4f) {
        static std::string last_;
        if (std::exchange(last_, h.verb) != h.verb) logf("breakin: %s not started, %.1f m from its place", h.verb.c_str(), away);
        j.kind = Kind::None;
    }
    return j;
}

static use::Place placeOf(Object* car) {
    Object* t = camera::transformOf(car);
    return {camera::vec(t, "get_position"), camera::quat(t, "get_rotation")};
}

static void mount(Object* car) {
    ride.car.set(il::alive(car) ? car : nullptr), ride.moved = 0;
    if (ride.car.object) ride.was = placeOf(ride.car.object);
}

static void follow(Job& job) {
    if (!il::alive(ride.car.object)) return;
    use::Place now = placeOf(ride.car.object);
    Q turned = now.facing * use::inverse(ride.was.facing);
    V to = now.at + use::turn(turned, job.at - ride.was.at), way = use::turn(turned, {0, 0, 1});
    ride.moved += use::length(now.at - ride.was.at);
    job.at = {to.x, job.at.y + now.at.y - ride.was.at.y, to.z}, job.yaw += std::atan2(way.x, way.z) / use::turnsToRadians;
    ride.was = now;
}

static void tellPart(float away, const Frame& f) {
    int part = (int)(run.share * 4);
    if (part != told.part && part < 4) logf("breakin: %s %d%%, %.1f s, %.2f m from its place", nameOf(run.job.kind), part * 25, run.time, away);
    told.part = part;
    if (run.time < 0.5f || std::exchange(told.seen, true)) return;
    logf("breakin: view %d, own body %s, arms %.1f and %.1f", (int)camera::mode(), il::get<bool>(f.player, "<ThirdPersonMeshesVisibleToLocalPlayer>k__BackingField", false) ? "shown" : "hidden", run.figure().arms[0], run.figure().arms[1]);
}

static std::string whyStopped(const std::optional<Hold>& now, const Frame& f) {
    if (run.share >= 1) return "done";
    if (!moves::free()) return "the player fell, was hurt or got in a car";
    if (f.paused || f.covered) return "a menu is open";
    if (il::value(il::call(f.camera, "get_ActiveUIElementCount"), 0) > 0) return "a screen of the game is open";
    return !now ? "let go" : turnedAway ? "pushed away" : "next step";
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

static void end(bool chained = false) {
    if (!chained) moves::rest();
    letDoor(), ride.car.set(nullptr), run.stop();
}

static void sounds(float before, float dt) {
    robbery::Spot at = spot(run.job.at);
    for (auto& b : blows(run.job))
        if (run.job.kind != Kind::Smash && before < b.at && run.share >= b.at) robbery::noise(run.job.kind == Kind::Pull ? Noise::Rattle : Noise::Thud, at, b.last ? 1.f : 0.75f);
    if (run.job.kind == Kind::Lock || run.job.kind == Kind::Pry) {
        if ((clicks -= dt) <= 0 && run.share > 0.12f && (!run.job.own || run.share != before)) robbery::noise(Noise::Scratch, at, 0.3f), clicks = 0.45f + 0.35f * std::abs(std::sin(run.time * 7));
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
void hold(const Hold& now) {
    if (!asked || !asked->firm || now.firm) asked = now;
}

void tick(const Frame& f) {
    static bool helped;
    if (!helped) helped = true, moves::help({readWork, showTools});
    std::optional<Hold> now = std::exchange(asked, std::nullopt);
    turnedAway = false;
    bool danger = !moves::free() || (!(now ? now->calm : current.calm) && screenOpen(f));
    if (now && !run.on && !danger && now->share < 1) {
        if (Job job = jobFor(*now, f); job.kind != Kind::None) {
            run.begin(job), current = *now, clicks = 0.2f, told = {}, mount(now->car);
            if (!blows(job).empty() || job.kind == Kind::Reach) takeDoor(now->door);
            V gap = job.at - moves::feetNow();
            logf("breakin: %s starts, %s, way %d, %.2f m to go", now->verb.c_str(), nameOf(job.kind), job.style, std::hypot(gap.x, gap.z));
        }
    }
    if (!run.on) return run.rest(f.dt);
    bool same = now && now->verb == current.verb && now->n == current.n;
    follow(run.job);
    V feet = moves::feetNow(), gap = run.job.at - feet;
    float before = run.share, away = std::hypot(gap.x, gap.z);
    if (same && armIn(run.job.kind) && beatAt(now->share).s > 0.02f && away > 0.12f) same = false, turnedAway = true;
    if (now && (now->mine || now->job.kind == run.job.kind)) {
        Job& to = run.job;
        const Job& from = now->mine ? now->live : now->job;
        to.own = from.own, to.handX = from.handX, to.handY = from.handY, to.tilt = from.tilt, to.press = from.press, to.spin = from.spin, to.kick = from.kick, to.dial = from.dial;
    }
    Job was = run.job;
    float took = run.time;
    bool firm = current.firm;
    run.step(now ? now->share : 0, same, danger, f.dt);
    if (run.done) run.share = 1;
    if (!run.on) {
        std::string why = run.done ? "done" : whyStopped(now, f);
        logf("breakin: %s ends at %d%% after %.1f s, %s%s", nameOf(was.kind), (int)std::lround((run.done ? 1 : before) * 100), took, why.c_str(), ride.moved > 0.1f ? ", the car moved" : "");
        if (run.done) std::swap(run.job, was), sounds(before, f.dt);
        return end(firm && was.kind != Kind::Climb && (why == "done" || why == "next step"));
    }
    sounds(before, f.dt), tellPart(away, f);
    shake(run.job.kind == Kind::Reach ? 0.8f * run.job.kick * std::cos(run.time * 55) : shakeOf(run.job, run.share));
    moves::Task t;
    t.figure = run.figure(), t.root = run.root(feet), t.stand = run.job.at, t.hold = true;
    t.lean = use::turn(t.root.facing, eyeOf(t.figure) - standingEye()) + V{t.root.at.x - feet.x, 0, t.root.at.z - feet.z};
    float most = run.job.kind == Kind::Climb ? 1.25f : 0.7f;
    if (float size = use::length(t.lean); size > most) t.lean = t.lean * (most / size);
    if (run.job.kind == Kind::Climb) t.wide = 95;
    Tools tools = toolsOf(run.job.kind);
    for (int i = 0; i < 2; i++) t.tool[i] = tools.shown ? tools.kind[i] : -1;
    t.shared = pack(run.job), t.focus = focusOf(run.job), t.gaze = gazeOf(run.job.kind);
    if (run.job.own && run.job.kind != Kind::Reach && blows(run.job).empty()) t.focus = t.focus + use::turn(run.root(feet).facing, V{run.job.handX, run.job.handY, 0}) * 0.8f, t.gaze = 1;
    running.push_back({run.job, run.share, run.time, true});
    moves::work(t);
}

static bool readWork(const std::string& text, float seconds, moves::Doing& out) {
    static std::map<std::string, Job> read;
    if (read.size() > 24) read.clear();
    auto [it, fresh] = read.try_emplace(text);
    if (fresh) unpack(text, it->second);
    const Job& job = it->second;
    bool slow = job.kind == Kind::Ram || job.kind == Kind::Kick || job.kind == Kind::Pry || job.kind == Kind::Snip || job.kind == Kind::Reach;
    if (job.kind == Kind::None || (!slow && seconds > job.seconds + 1)) return false;
    use::Place root = rootOf(job);
    if (V gap = root.at - out.root.at; use::length(gap) > 1.6f) return false;
    float share = lateShare(job, seconds);
    out.figure = arriving(standing(), job, figureOf(job, share, seconds, beatAt(share)), seconds);
    out.root = {use::mix(out.root.at, root.at, stepping(seconds)), root.facing};
    if (running.size() < 32) running.push_back({job, share, seconds, false});
    Tools tools = toolsOf(job.kind);
    for (int i = 0; i < 2; i++) out.tool[i] = tools.shown ? tools.kind[i] : -1;
    return true;
}

struct Grip { il::Held made, disc, water; int kind = -1; float turned = 0; };
struct Pair { Grip side[2]; };
static std::map<Object*, Pair>& grips = *new std::map<Object*, Pair>;

static void drop(Grip& g) {
    if (il::alive(g.made.object)) il::callStatic(il::cls("UnityEngine", "Object"), "Destroy", {g.made.object}, "Object");
    if (il::alive(g.water.object)) il::callStatic(il::cls("UnityEngine", "Object"), "Destroy", {g.water.object}, "Object");
    g.made.set(nullptr), g.disc.set(nullptr), g.water.set(nullptr), g.kind = -1;
}

static Object* ofFarm(Object* parent, const char* name, const char* file, const char* look) {
    Object* paint = places::paint(look);
    Object* mesh = il::alive(paint) ? models::mesh(file) : nullptr;
    return mesh ? models::attach(parent, name, mesh, {paint}, 0) : nullptr;
}

static bool closeUp(Object* hand) {
    Object* eye = camera::transformOf(il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerCamera")));
    return il::alive(eye) && use::length(camera::vec(eye, "get_position") - camera::vec(hand, "get_position")) < 9;
}

static Object* makeTool(int kind, Object* hand) {
    static const char* const ours[ToolCount] = {nullptr, nullptr, "crowbar", "grinder_body", "cutter_right", "cutter_left", nullptr};
    Object* parent = il::call(hand, "get_parent");
    if (kind == Can) return ofFarm(parent, "leet watering can", closeUp(hand) ? "farm/can.mesh" : "farm/can_far.mesh", "farm_steel");
    if (ours[kind]) return props::make(parent, ours[kind]);
    const char* file = kind == Pick ? "robbery/pick.mesh" : "robbery/tension.mesh";
    Object* gun = weapons::findDefinition("m1911");
    Object* donor = gun ? weapons::donorMaterial(il::get<Object*>(gun, "Equippable", nullptr)) : nullptr;
    Object* mesh = donor ? models::mesh(file) : nullptr;
    if (!mesh) return nullptr;
    std::vector<Object*> looks = {models::material(donor, "", 0.6f, 0.61f, 0.63f, 1, 0.62f)};
    if (models::submeshes(file) > 1) looks.push_back(models::material(donor, "", 0.05f, 0.05f, 0.055f, 0, 0.3f));
    return models::attach(parent, "leet break tool", mesh, looks, 0);
}

static void turnDisc(Grip& g, Object* owner) {
    static auto& spins = *new std::map<Object*, std::pair<double, float>>;
    if (!il::alive(g.disc.object)) {
        g.disc.set(props::make(camera::transformOf(g.made.object), "grinder_disc"));
        if (!il::alive(g.disc.object)) return;
    }
    double now = il::value(il::callStatic(il::cls("UnityEngine", "Time"), "get_time"), 0.f);
    auto& [before, spin] = spins[owner];
    float dt = std::clamp((float)(now - before), 0.f, 0.05f), want = 1;
    bool self = run.on && run.job.kind == Kind::Grind && il::get<bool>(owner, "<IsLocalPlayer>k__BackingField", true) && run.job.own;
    if (self) want = run.job.spin;
    before = now, spin = self ? want : spin + (want - spin) * (1 - std::exp(-4 * dt));
    g.turned = std::fmod(g.turned + spin * 2900 * dt, 360.f);
    props::set(g.disc.object, {{0, -0.0515f, 0.138f}, use::around({0, 1, 0}, g.turned)});
}

static void pour(Grip& g, Object* hand, use::Place can, V size) {
    float much = use::ramp(std::asin(std::clamp(-use::turn(can.facing, {0, 0, 1}).y, -1.f, 1.f)) / use::turnsToRadians, 12, 32);
    if (much < 0.02f && !il::alive(g.water.object)) return;
    if (!il::alive(g.water.object)) g.water.set(ofFarm(il::call(hand, "get_parent"), "leet water", closeUp(hand) ? "farm/can_water.mesh" : "farm/can_water_far.mesh", "clear"));
    if (!il::alive(g.water.object)) return;
    Object* t = camera::transformOf(g.water.object);
    float now = il::value(il::callStatic(il::cls("UnityEngine", "Time"), "get_time"), 0.f), wide = much < 0.02f ? 0 : 0.6f + 0.4f * much;
    camera::put(t, "set_localScale", V{wide / std::max(size.x, 1e-4f), 0.4f * much / std::max(size.y, 1e-4f), wide / std::max(size.z, 1e-4f)});
    camera::put(t, "set_position", can.at + use::turn(can.facing, {0, 0.262f, 0.372f}));
    camera::put(t, "set_rotation", use::around({0, 1, 0}, std::fmod(now * 260, 360.f)));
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
        V size = camera::vec(il::call(hand[i], "get_parent"), "get_lossyScale");
        camera::put(t, "set_localScale", V{1 / std::max(size.x, 1e-4f), 1 / std::max(size.y, 1e-4f), 1 / std::max(size.z, 1e-4f)});
        camera::put(t, "set_position", camera::vec(hand[i], "get_position") + use::turn(turn, at.at));
        camera::put(t, "set_rotation", turn * at.facing);
        if (kind == Grinder) turnDisc(g, owner);
        if (kind == Can) pour(g, hand[i], {camera::vec(hand[i], "get_position") + use::turn(turn, at.at), turn * at.facing}, size);
    }
    if (!wanted) grips.erase(owner);
}

void clear() {
    end();
    for (auto& [owner, pair] : grips) drop(pair.side[0]), drop(pair.side[1]);
    grips.clear(), known.clear(), through = {}, asked.reset();
    turnedAway = false;
}
}
