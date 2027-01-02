#include "tills.hpp"
#include "camera_cast.hpp"
#include "frame.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include "club_door.hpp"
#include "places_build.hpp"
#include "glass_break.hpp"
#include "props_world.hpp"
#include "robbery.hpp"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>

namespace tills {
using breakin::Kind;
using use::Place;
struct Shown {
    Till till;
    il::Held root, drawer, item[breakin::tillCount];
    float out = 0, wait = 0;
    bool built = false, failed = false;
    int taken = 0;
};
static auto& all = *new std::vector<std::unique_ptr<Shown>>;
static auto& now = *new std::vector<breakin::Work>;
static bool ready;
static float wait_;

const Till* of(int shop, int key) {
    for (auto& s : all)
        if ((key && s->till.key == key) || (shop >= 0 && s->till.shop == shop)) return &s->till;
    return nullptr;
}
void works(const std::vector<breakin::Work>& works) { now = works; }

static Place drawerAt(float out) { return {{0, 0, breakin::drawerFront + breakin::drawerLong * out}, {}}; }

static void hideOld(const Till& t) {
    static const char* const old[] = {
        "Map/Hyland Point/Region_Downtown/HardwardStore/Cash Register",
        "Map/Hyland Point/Region_Northtown/Hardware Store/Small hardware store/Shop/Ornate Desk/Cash Register",
        "Map/Hyland Point/Region_Downtown/Gas Station/gas station/Interior/Cash Register",
        "Map/Hyland Point/Region_Westville/Slums Gas Station/slums gas station/Shop (Content Disabler)/Cash Register"};
    std::string path = t.shop >= 0 && t.shop < 4 ? old[t.shop] : t.shop == 8 ? "Map/Hyland Point/Region_Westville/Tattoo Parlour New/Interior/PaymentTypeSign_Card" : "";
    if (path.empty()) return;
    Object* thing = il::callStatic(il::cls("UnityEngine", "GameObject"), "Find", {il::str(path)});
    if (!il::alive(thing)) return logf("tills: nothing to replace at shop %d", t.shop);
    std::vector<Object*> next{camera::transformOf(thing)};
    bool off = false;
    for (size_t i = 0; i < next.size() && i < 60; i++) {
        if (Object* part = panes::component(next[i], "MeshRenderer"); il::alive(part)) il::call(part, "set_enabled", {&off});
        int count = il::value(il::call(next[i], "get_childCount"), 0);
        for (int k = 0; k < count; k++) next.push_back(il::call(next[i], "GetChild", {&k}));
    }
}

static void build(Shown& s) {
    s.built = true;
    Object* root = props::anchor("leet till", placeOf(s.till));
    if (!root) return void(s.failed = true);
    s.root.set(root);
    Object *t = camera::transformOf(root), *body = props::make(t, "till_body"), *drawer = props::make(t, "till_drawer");
    if (!il::alive(body) || !il::alive(drawer)) return s.failed = true, logf("tills: one could not be made");
    props::set(body, {}), props::set(drawer, drawerAt(0)), s.drawer.set(drawer);
    hideOld(s.till);
}

static void stock(Shown& s, bool want) {
    Object* d = camera::transformOf(s.drawer.object);
    for (int i = 0; i < breakin::tillCount; i++) {
        if (!want || i < s.taken) {
            props::drop(s.item[i]);
            continue;
        }
        if (!il::alive(s.item[i].object)) s.item[i].set(props::make(d, breakin::slots[i].coins ? "till_coins" : "till_notes"));
        if (il::alive(s.item[i].object)) props::set(s.item[i].object, {breakin::slots[i].at, {}});
    }
}

static void pose(Shown& s, const breakin::Work* w, float dt) {
    robbery::Drawer state = robbery::drawerOf(s.till.shop, s.till.key);
    if (w) {
        float t = w->share * w->job.seconds;
        s.out = breakin::drawerAt(t), s.wait = 0;
        if (t < breakin::tillLead) s.taken = 0;
    } else {
        int gone = std::clamp(int((1 - state.left) * breakin::tillCount + 0.5f), 0, breakin::tillCount);
        if (gone >= s.taken || (s.wait += dt) > 2) s.taken = gone, s.wait = 0;
        float want = state.open || s.taken >= breakin::tillCount ? 1 : 0;
        s.out += std::clamp(want - s.out, -dt * 1.5f, dt * 7);
    }
    props::set(s.drawer.object, drawerAt(s.out));
    stock(s, s.out > 0.01f);
    if (!w) return;
    Place root = breakin::rootOf(w->job);
    for (int i = 0; i < breakin::tillCount; i++) {
        breakin::Item it = breakin::tillItemAt(w->job, w->share, i);
        if (it.gone) s.taken = std::max(s.taken, i + 1), props::drop(s.item[i]);
        else if (it.held && il::alive(s.item[i].object)) props::put(s.item[i].object, {root.at + use::turn(root.facing, it.place.at), root.facing * it.place.facing * use::around({0, 1, 0}, 180)});
    }
}

static void takeDown(Shown& s) {
    for (auto& i : s.item) i.set(nullptr);
    s.drawer.set(nullptr), props::drop(s.root), s.built = s.failed = false;
}

static void tick(const Frame& f) {
    std::vector<breakin::Work> mine = std::exchange(now, {});
    if (!il::alive(f.player)) return;
    if (!ready) {
        if ((wait_ += f.dt) < 3) return;
        ready = true;
        std::ifstream in(std::filesystem::path(gameDir()) / L"leet-assets" / L"locks" / L"tills.list");
        std::string text{std::istreambuf_iterator<char>(in), {}};
        int known = 0;
        for (auto& t : placed(read(text), insides::rooms())) all.emplace_back(std::make_unique<Shown>())->till = t, known += t.key != 0 || t.shop >= 0;
        logf("tills: %d placed, %d can be emptied", (int)all.size(), known);
    }
    if (f.paused) return;
    Vec3 me = nights::feet(f);
    for (auto& s : all) {
        float away = use::length(s->till.base - use::V{me.x, me.y, me.z});
        if (away > 45) {
            if (s->built && away > 60) {
                takeDown(*s);
            }
            continue;
        }
        if (!s->built) build(*s);
        if (s->failed || !il::alive(s->drawer.object)) continue;
        const breakin::Work* hands = nullptr;
        for (auto& w : mine)
            if (touches(s->till, w.job)) hands = &w;
        pose(*s, hands, f.dt);
    }
}

static void leave() {
    for (auto& s : all) takeDown(*s);
    all.clear(), now.clear(), ready = false, wait_ = 0;
}
}

extern const Module tillsModule;
const Module tillsModule{.name = "Registers", .tick = tills::tick, .leave = tills::leave};
