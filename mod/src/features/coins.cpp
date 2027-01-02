#include <algorithm>
#include "coins.hpp"
#include "camera_cast.hpp"
#include "club_door.hpp"
#include "frame.hpp"
#include "glass_break.hpp"
#include "il2cpp.hpp"
#include "models.hpp"
#include "props_world.hpp"
#include "robbery.hpp"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>

namespace coins {
using breakin::Coins;
using use::Place;
using use::Q;
enum Part { Body, Lid, Extra, Money0, Money1, Money2, Pouch, Handful, Parts };
constexpr int drops = 6;
struct Shown {
    Pot pot;
    il::Held root, part[Parts], drop[drops];
    bool built = false, failed = false, settled = false;
    float time = 0, wait = 0;
};
static auto& all = *new std::vector<std::unique_ptr<Shown>>;
static bool ready;
static float wait_;

const Pot* of(int key) {
    for (auto& s : all)
        if (key && s->pot.key == key && !s->failed) return &s->pot;
    return nullptr;
}

static const char* nameOf(int style, int part) {
    static const char* const names[breakin::CoinStyles][Parts] = {
        {"jar_label", "jar_lid", nullptr, "coins_jar", nullptr, nullptr, "coin_pouch", "coins_hand"},
        {"box_body", "box_lid", "box_tray", "coins_cup0", "coins_cup1", "coins_cup2", "coin_pouch", "coins_hand"},
        {"coin_front", "coin_bucket", "coin_hole", "coins_bucket", nullptr, nullptr, "coin_pouch", "coins_hand"}};
    return names[style][part];
}

static Object* glassJar(Object* parent) {
    Object *mesh = models::mesh("locks/jar_glass.mesh"), *clear = panes::look(panes::Clear);
    return mesh && clear ? models::attach(parent, "leet jar_glass", mesh, {clear}, 0) : nullptr;
}

static void want(Shown& s, int part, bool on) {
    const char* name = nameOf(s.pot.style, part);
    if (!name) return;
    if (!on) return props::drop(s.part[part]);
    if (!il::alive(s.part[part].object)) s.part[part].set(props::make(camera::transformOf(s.root.object), name));
}

static void build(Shown& s) {
    s.built = true, s.settled = false;
    Object* root = props::anchor("leet coins", placeOf(s.pot));
    if (!root) return void(s.failed = true);
    s.root.set(root);
    want(s, Body, !(s.pot.style == breakin::Jar && s.pot.plain)), want(s, Lid, true), want(s, Extra, true);
    if (!il::alive(s.part[Lid].object)) return s.failed = true, logf("coins: one could not be made");
    if (s.pot.style == breakin::Jar) s.part[Extra].set(glassJar(camera::transformOf(root)));
}

static void lay(Shown& s, int part, Place root, Place at, V off = {}, Q turn = {}) {
    if (!il::alive(s.part[part].object)) return;
    V where = at.at + use::turn(at.facing, off);
    props::put(s.part[part].object, {root.at + use::turn(root.facing, where), root.facing * at.facing * turn * use::around({0, 1, 0}, 180)});
}

static void fall(Shown& s, const Coins& c, Place root) {
    bool on = c.pour > 0.05f;
    for (int i = 0; i < drops; i++) {
        if (!on || (float)i > c.pour * drops) {
            props::drop(s.drop[i]);
            continue;
        }
        if (!il::alive(s.drop[i].object)) s.drop[i].set(props::make(camera::transformOf(s.root.object), "coin" + std::to_string(i % 4)));
        if (!il::alive(s.drop[i].object)) continue;
        V from = s.pot.style == breakin::Jar ? c.body.at + use::turn(c.body.facing, {-0.03f, 0.15f, 0}) : c.handful.at, to = c.pouch.at + V{0, 0.12f, 0};
        props::put(s.drop[i].object, {root.at + use::turn(root.facing, fallAt(from, to, s.time, i)), use::around({1, 0, 0}, s.time * 700 + (float)i * 70) * use::around({0, 0, 1}, (float)i * 50)});
    }
}

static void lower(Shown& s, float left) {
    V size{1, std::clamp(left, 0.06f, 1.f), 1};
    Object* t = il::alive(s.part[Money0].object) ? camera::transformOf(s.part[Money0].object) : nullptr;
    if (t) il::call(t, "set_localScale", {&size});
}

static void layAll(Shown& s, const Coins& c, Place root) {
    int style = s.pot.style;
    if (style == breakin::Jar) {
        want(s, Money0, c.left > 0.02f), lower(s, c.left);
        lay(s, Body, root, c.body), lay(s, Extra, root, c.body), lay(s, Lid, root, c.lid), lay(s, Money0, root, c.body, {0, 0.0125f, 0});
    } else if (style == breakin::Box) {
        lay(s, Body, root, c.body), lay(s, Extra, root, c.body, {0, 0.0365f, 0}), lay(s, Lid, root, c.body, {0, 0.077f, 0.0916f}, use::around({1, 0, 0}, 100 * c.turn));
        for (int i = 0; i < 3; i++) want(s, Money0 + i, c.left * 3 > 2.5f - (float)i), lay(s, Money0 + i, root, c.body, {-0.079f + 0.079f * (float)i, 0.0385f, 0.05f});
    } else {
        V out{0, 0, -breakin::pullLong * c.out};
        want(s, Money0, c.left > 0.02f), lower(s, c.left);
        lay(s, Body, root, c.body, out), lay(s, Lid, root, c.body, out + V{0, -0.06f, 0.1f}), lay(s, Extra, root, c.body), lay(s, Money0, root, c.body, out + V{0, -0.058f, 0.1f});
    }
    want(s, Pouch, c.pouched), want(s, Handful, c.full);
    lay(s, Pouch, root, c.pouch), lay(s, Handful, root, c.handful);
    fall(s, c, root);
}

static void sounds(const Shown& s, float before) {
    using robbery::Noise;
    static constexpr struct { Noise noise; float loud; } heard[] = {{Noise::Cloth, 0}, {Noise::Lid, 0.45f}, {Noise::Set, 0.5f}, {Noise::Shake, 0.5f}, {Noise::Pour, 0.8f}, {Noise::Set, 0.55f}, {Noise::Latch, 0.6f}, {Noise::Slide, 0.7f}, {Noise::Dig, 0.6f}, {Noise::Drop, 0.7f}};
    for (auto& b : beatsOf(s.pot.style))
        if (before < b.at && s.time >= b.at) {
            auto& h = heard[(int)b.cue];
            robbery::noise(h.noise, {s.pot.base.x, s.pot.base.y - 1, s.pot.base.z}, h.loud);
        }
}

static void pose(Shown& s, const breakin::Work* w, float dt) {
    float end = breakin::coinTime(s.pot.style);
    if (w) {
        float before = s.time;
        s.time = w->share * w->job.seconds, s.wait = 0, s.settled = false;
        if (s.time > before && s.time - before < 0.5f) sounds(s, before);
        return layAll(s, breakin::coinsAt(w->job, s.time), breakin::rootOf(w->job));
    }
    bool full = robbery::safeFull(s.pot.key);
    if (full && s.time > end - 0.1f && (s.wait += dt) < 2) return;
    float goal = full ? 0 : end;
    if (s.settled && s.time == goal) return;
    s.time += std::clamp(goal - s.time, -dt * 6, dt * 6);
    s.settled = s.time == goal;
    Coins c = breakin::coinsAt(lying(s.pot), s.time);
    c.pouched = c.full = false, c.pour = 0;
    if (full) c.left = 1;
    layAll(s, c, placeOf(s.pot));
}

static void takeDown(Shown& s) {
    for (auto& d : s.drop) d.set(nullptr);
    for (auto& p : s.part) p.set(nullptr);
    props::drop(s.root), s.built = s.failed = s.settled = false, s.time = s.wait = 0;
}

static void moveTo(int key, V at) { insides::rooms()[(size_t)(key / insides::step - 1)].takes[(size_t)(key % insides::step)].at = {at.x, at.y, at.z}; }

static bool load(const Frame& f) {
    if (ready) return true;
    if ((wait_ += f.dt) < 3) return false;
    ready = true;
    std::ifstream in(std::filesystem::path(gameDir()) / L"leet-assets" / L"locks" / L"coins.list");
    std::string text{std::istreambuf_iterator<char>(in), {}};
    std::vector<Line> lines = read(text);
    std::vector<Pot> pots = placed(lines, insides::rooms());
    for (auto& p : pots) moveTo(p.key, aimAt(p)), all.emplace_back(std::make_unique<Shown>())->pot = p;
    std::vector<int> none = lines.empty() ? std::vector<int>{} : bare(pots, insides::rooms());
    for (int key : none) moveTo(key, {0, -5000, 0});
    logf("coins: %d jars, boxes and drawers placed, %d places left out", (int)all.size(), (int)none.size());
    return true;
}

void tick(const Frame& f, const std::vector<breakin::Work>& works) {
    if (!load(f) || f.paused) return;
    Vec3 me = nights::feet(f);
    for (auto& s : all) {
        float away = use::length(s->pot.base - V{me.x, me.y, me.z});
        if (away > 35) {
            if (s->built && away > 48) takeDown(*s);
            continue;
        }
        if (!s->built) build(*s);
        if (s->failed || !il::alive(s->part[Lid].object)) continue;
        const breakin::Work* hands = nullptr;
        for (auto& w : works)
            if (touches(s->pot, w.job)) hands = &w;
        pose(*s, hands, f.dt);
    }
}

void leave() {
    for (auto& s : all) takeDown(*s);
    all.clear(), ready = false, wait_ = 0;
}
}
