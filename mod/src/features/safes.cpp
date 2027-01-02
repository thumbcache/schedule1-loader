#include "sparks.hpp"
#include "safes.hpp"
#include "tills.hpp"
#include "coins.hpp"
#include "breakin.hpp"
#include "camera.hpp"
#include "camera_cast.hpp"
#include "frame.hpp"
#include "club_door.hpp"
#include "lamps.hpp"
#include "models.hpp"
#include "places_build.hpp"
#include "module.hpp"
#include "props_world.hpp"
#include "robbery.hpp"
#include "use_math.hpp"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>

namespace safes {
using breakin::Kind;
using use::Place;
using use::Q;
struct Shown {
    Safe safe;
    il::Held root, door, dial, handle, bolts, item[breakin::shelfCount], bag, groove[2], grooveMesh[2];
    float swing = 0, turned = 0, dialAt = 0, wait = 0;
    bool built = false, open = false, failed = false;
    int taken = 0, drawn = -1;
};
static auto& all = *new std::vector<std::unique_ptr<Shown>>;
static bool ready;
static float wait_;

static const V doorAt{hingeX, 0, front + 0.008f};
static V local(float x, float y, float z) { return V{x, y, z} - doorAt; }

const Safe* of(int key) {
    for (auto& s : all) if (key && s->safe.key == key) return &s->safe;
    return nullptr;
}
bench::Sheet sheetOf() {
    bench::Sheet s;
    s.bolts = {{0, 0.5f}, {0, 0.35f}, {0, 0.2f}};
    return s;
}
breakin::Job cuttingJob(const Safe& s, const bench::Bench& b, float floor) {
    breakin::Job j = jobAt(s, Kind::Grind, floor);
    j.own = true, j.handX = b.x, j.handY = b.y - 0.44f, j.tilt = b.tilt, j.press = b.press, j.spin = b.spin, j.kick = b.kick;
    return j;
}
void opened(int key, bool open, int taken) {
    for (auto& s : all) if (key && s->safe.key == key) s->open = open, s->taken = std::max(open ? s->taken : 0, taken);
}

static Object* piece(Object* parent, const char* name, Place at) {
    Object* made = props::make(parent, name);
    if (il::alive(made)) props::set(made, at);
    return made;
}

static const char* const prizes[breakin::PrizeCount] = {"prize_cash", "prize_gold", "prize_case", "prize_watch"};

static void build(Shown& s) {
    s.built = true;
    Object* root = props::anchor("leet safe", placeOf(s.safe));
    if (!root) return void(s.failed = true);
    s.root.set(root);
    Object* t = camera::transformOf(root);
    Object *body = piece(t, "safe_body", {}), *door = piece(t, "safe_door", {doorAt, {}});
    if (!il::alive(body) || !il::alive(door)) return s.failed = true, logf("safes: one could not be made");
    s.door.set(door);
    Object* d = camera::transformOf(door);
    s.bolts.set(piece(d, "safe_bolts", {})), s.dial.set(piece(d, "safe_dial", {local(dialX, knobY, front + 0.037f), {}})), s.handle.set(piece(d, "safe_handle", {local(handleX, knobY, front + 0.037f), {}}));
}

static void stock(Shown& s, bool want) {
    Object* t = camera::transformOf(s.root.object);
    for (int i = 0; i < breakin::shelfCount; i++) {
        bool on = want && i >= s.taken;
        if (on && !il::alive(s.item[i].object)) s.item[i].set(piece(t, prizes[breakin::shelf[i].kind], {breakin::shelf[i].at, use::around({0, 1, 0}, breakin::shelf[i].turn)}));
        if (!on) props::drop(s.item[i]);
    }
}

static Object* strip(Object* parent, il::Held& mesh, const char* name, const char* paint) {
    (void)name;
    Object* m = il::create(il::cls("UnityEngine", "Mesh"));
    bool ok = false;
    if (m) il::call(m, ".ctor", {}, nullptr, &ok);
    Object* look = ok ? places::paint(paint) : nullptr;
    if (!look) return nullptr;
    il::call(m, "MarkDynamic");
    mesh.set(m);
    return models::attach(parent, name, m, {look}, 0);
}

static void fill(Object* mesh, const std::vector<V>& p) {
    Object *points = il::newArray(il::cls("UnityEngine", "Vector3"), p.size()), *index = il::newArray(il::cls("System", "Int32"), p.size() / 4 * 6);
    if (!points || !index) return;
    memcpy((char*)points + 0x20, p.data(), p.size() * sizeof(V));
    int* out = (int*)((char*)index + 0x20);
    for (int q = 0; q < (int)p.size() / 4; q++) for (int k : {0, 1, 2, 0, 2, 3}) *out++ = q * 4 + k;
    il::call(mesh, "Clear");
    if (p.empty()) return;
    il::call(mesh, "set_vertices", {points}), il::call(mesh, "set_triangles", {index});
    il::call(mesh, "RecalculateNormals"), il::call(mesh, "RecalculateBounds");
}

void groove(int key, const bench::Bench* b) {
    for (auto& s : all) {
        if (!key || s->safe.key != key || !il::alive(s->door.object)) continue;
        if (!b) return props::drop(s->groove[0]), props::drop(s->groove[1]), props::drop(s->grooveMesh[0]), props::drop(s->grooveMesh[1]);
        Object* d = camera::transformOf(s->door.object);
        static const char *const names[2] = {"leet cut", "leet hot cut"}, *const paints[2] = {"paint-08080a", "neon-ff7a1c"};
        for (int k = 0; k < 2; k++) if (!il::alive(s->groove[k].object)) s->groove[k].set(strip(d, s->grooveMesh[k], names[k], paints[k])), s->drawn = -1;
        std::vector<V> cells[2];
        float c = bench::Bench::cell / 2;
        for (int j = 0; j < b->tall; j++)
            for (int i = 0; i < b->wide; i++) {
                size_t at = size_t(j) * b->wide + i;
                if (b->depth[at] < 0.06f) continue;
                int hot = b->heat[at] > 0.45f;
                V mid = local(latchX - (b->sheet.left + (i + 0.5f) * 2 * c), b->sheet.low + (j + 0.5f) * 2 * c, front + 0.0342f + hot * 0.0003f);
                float w = c * (0.55f + 0.5f * b->depth[at]);
                for (V o : {V{-w, -c, 0}, V{w, -c, 0}, V{w, c, 0}, V{-w, c, 0}}) cells[hot].push_back(mid + o);
            }
        for (int k = 0; k < 2; k++) if (il::alive(s->grooveMesh[k].object)) fill(s->grooveMesh[k].object, cells[k]);
    }
}

static struct { il::Held root, part[2], mesh[2]; } ring;
void marks(const Place& at, float originX, float z, const bench::Bench* b) {
    if (!b) {
        for (auto* h : {&ring.part[0], &ring.part[1], &ring.mesh[0], &ring.mesh[1], &ring.root}) props::drop(*h);
        return;
    }
    static const char* const paints[2] = {"neon-ffffff", "neon-4fd45a"};
    if (!il::alive(ring.root.object)) {
        ring.root.set(props::anchor("leet marks", at));
        if (!il::alive(ring.root.object)) return;
        Object* t = camera::transformOf(ring.root.object);
        for (int k = 0; k < 2; k++) ring.part[k].set(strip(t, ring.mesh[k], "leet mark", paints[k]));
    }
    std::vector<V> quads[2];
    constexpr int steps = 40;
    for (int i = 0; i < (int)b->sheet.bolts.size(); i++) {
        V mid{originX - b->sheet.bolts[i].x, b->sheet.bolts[i].y, z};
        float done = b->progress(i);
        bool next = i == b->nearest();
        float in = next ? 0.03f : 0.026f, out = next ? 0.036f : 0.029f;
        for (int k = 0; k < steps; k++) {
            float a = 6.2831853f * k / steps, c = 6.2831853f * (k + 1) / steps;
            auto p = [&](float turn, float r) { return mid + V{std::sin(turn) * r, std::cos(turn) * r, 0}; };
            for (V v : {p(a, in), p(c, in), p(c, out), p(a, out)}) quads[k < done * steps].push_back(v);
        }
    }
    for (int k = 0; k < 2; k++) if (il::alive(ring.mesh[k].object)) fill(ring.mesh[k].object, quads[k]);
}

static void pose(Shown& s, const breakin::Work* w, float dt) {
    float swing = s.open ? 1 : 0, turned = s.open ? 1 : 0;
    Kind kind = w ? w->job.kind : Kind::None;
    if (kind == Kind::Open) {
        breakin::Swung now = breakin::swungAt(w->share * w->job.seconds);
        swing = now.door, turned = now.handle;
        if (w->share > 0.96f) s.open = true;
        s.swing = swing, s.turned = turned;
    } else if (kind == Kind::Scoop) swing = turned = 1, s.open = true;
    s.swing += std::clamp(swing - s.swing, -dt * 1.6f, dt * 1.6f), s.turned += std::clamp(turned - s.turned, -dt * 3, dt * 3);
    if (kind == Kind::Crack) s.dialAt = w->job.dial != 0 ? w->job.dial : s.dialAt + 60 * std::sin(w->time * 0.8f) * dt;
    props::set(s.door.object, {doorAt, use::around({0, 1, 0}, -breakin::doorWide * s.swing)});
    if (il::alive(s.handle.object)) props::set(s.handle.object, {local(handleX, knobY, front + 0.037f), use::around({0, 0, 1}, 58 * s.turned)});
    if (il::alive(s.dial.object)) props::set(s.dial.object, {local(dialX, knobY, front + 0.037f), use::around({0, 0, 1}, s.dialAt)});
    if (il::alive(s.bolts.object)) props::set(s.bolts.object, {V{-0.022f * s.turned, 0, 0}, {}});
    bool inside = s.swing > 0.01f;
    if (kind == Kind::Scoop) {
        Place root = breakin::rootOf(w->job);
        stock(s, true);
        for (int i = 0; i < breakin::shelfCount; i++) {
            breakin::Item it = breakin::itemAt(w->job, w->share, i);
            if (it.gone) s.taken = std::max(s.taken, i + 1);
            if (it.gone) props::drop(s.item[i]);
            else if (it.held && il::alive(s.item[i].object)) props::put(s.item[i].object, {root.at + use::turn(root.facing, it.place.at), root.facing * it.place.facing * use::around({0, 1, 0}, 180)});
        }
        if (!il::alive(s.bag.object)) s.bag.set(props::make(camera::transformOf(s.root.object), "bag"));
        if (il::alive(s.bag.object)) props::put(s.bag.object, {root.at + use::turn(root.facing, breakin::bagAt(w->job)), root.facing});
    } else {
        props::drop(s.bag);
        stock(s, inside && robbery::safeFull(s.safe.key));
    }
}

static void grinding(const std::vector<breakin::Work>& works, float dt) {
    const breakin::Work* loud = nullptr;
    for (auto& w : works) if (w.job.kind == Kind::Grind && (!loud || w.self)) loud = &w;
    if (!loud) return robbery::grinder(0, 0, {}, dt);
    Place root = breakin::rootOf(loud->job);
    V at = root.at + use::turn(root.facing, breakin::cutAt(loud->job, loud->share, loud->time)), out = use::turn(root.facing, {0, 0, -1});
    float spin = loud->job.own ? loud->job.spin : grinderTurns(loud->job, loud->share, loud->time), on = spin > 0.2f ? breakin::cutting(loud->job, loud->share) : 0;
    robbery::grinder(spin, on, {at.x, at.y, at.z}, dt);
    if (on > 0.3f) {
        float a = loud->job.own ? loud->job.tilt * use::turnsToRadians : 0;
        V way = use::turn(root.facing, V{-std::sin(a), -std::cos(a), 0}) + out * 0.34f;
        ::sparks::grind(at + out * 0.004f, way, on, dt);
    }
}

static void takeDown(Shown& s) {
    for (auto& i : s.item) i.set(nullptr);
    for (auto* h : {&s.door, &s.dial, &s.handle, &s.bolts, &s.bag, &s.groove[0], &s.groove[1]}) h->set(nullptr);
    for (auto& m : s.grooveMesh) props::drop(m);
    props::drop(s.root), s.built = false, s.drawn = -1;
}

static void tick(const Frame& f) {
    if (!il::alive(f.player)) return;
    if (!ready) {
        if ((wait_ += f.dt) < 3) return;
        ready = true;
        std::ifstream in(std::filesystem::path(gameDir()) / L"leet-assets" / L"locks" / L"safes.list");
        std::string text{std::istreambuf_iterator<char>(in), {}};
        int known = 0;
        for (auto& s : placed(read(text), insides::rooms())) all.emplace_back(std::make_unique<Shown>())->safe = s, known += s.key != 0;
        logf("safes: %d placed, %d can be opened", (int)all.size(), known);
    }
    std::vector<breakin::Work> works = breakin::works();
    tills::works(works), coins::tick(f, works);
    if (f.paused) return robbery::grinder(0, 0, {}, f.dt);
    Vec3 me = nights::feet(f);
    for (auto& s : all) {
        float away = use::length(s->safe.floor - V{me.x, me.y, me.z});
        if (away > 45) {
            if (s->built && away > 60) {
                takeDown(*s);
            }
            continue;
        }
        if (!s->built) build(*s);
        if (s->failed || !il::alive(s->door.object)) continue;
        const breakin::Work* mine = nullptr;
        for (auto& w : works) if (touches(s->safe, w.job)) mine = &w;
        bool full = robbery::safeFull(s->safe.key);
        if (!full) s->open = true, s->taken = breakin::shelfCount;
        else if (s->taken >= breakin::shelfCount && !mine && (s->wait += f.dt) > 4) s->open = false, s->taken = 0, s->wait = 0, groove(s->safe.key, nullptr);
        if (full && s->taken < breakin::shelfCount) s->wait = 0;
        pose(*s, mine, f.dt);
    }
    grinding(works, f.dt);
}

static void leave() {
    coins::leave();
    for (auto& s : all) takeDown(*s);
    marks({}, 0, 0, nullptr);
    all.clear(), ready = false, wait_ = 0;
}
}

extern const Module safesModule;
const Module safesModule{.name = "Safes", .tick = safes::tick, .leave = safes::leave};
