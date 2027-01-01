#include "models.hpp"
#include "places_build.hpp"
#include "roulette.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace roulette {
namespace {
enum Shape { Chip0, Guest0 = kinds, Cell = kinds + colours, Zero, Dozen, Even, Ring, Marker, Shapes };
struct Kind3 {
    const char *name, *file;
    std::vector<std::string> looks;
    il::Held mesh;
    std::vector<il::Held> materials;
};
struct Thing {
    il::Held object, transform;
    ChipPose last;
    bool shown = true, set = false;
};
struct Props {
    il::Held root;
    std::vector<Thing> things[Shapes];
};
}
static const std::vector<std::string> bright{"neon-4A5A1E", "neon-C48A2C", "neon-FFF6DC"};
static Kind3* shapes = new Kind3[Shapes]{{"chip0", "chip0", {"roulette_chips"}, {}, {}}, {"chip1", "chip1", {"roulette_chips"}, {}, {}}, {"chip2", "chip2", {"roulette_chips"}, {}, {}}, {"chip3", "chip3", {"roulette_chips"}, {}, {}}, {"chip4", "chip4", {"roulette_chips"}, {}, {}}, {"chip5", "chip5", {"roulette_chips"}, {}, {}},
    {"chip6", "chip6", {"roulette_chips_big"}, {}, {}}, {"chip7", "chip7", {"roulette_chips_big"}, {}, {}}, {"chip8", "chip8", {"roulette_chips_big"}, {}, {}}, {"chip9", "chip9", {"roulette_chips_big"}, {}, {}}, {"chip10", "chip10", {"roulette_chips_big"}, {}, {}}, {"chip11", "chip11", {"roulette_chips_big"}, {}, {}}, {"chip12", "chip12", {"roulette_chips_big"}, {}, {}}, {"chip13", "chip13", {"roulette_chips_big"}, {}, {}},
    {"guest0", "chip0", {"paint-d98aa6"}, {}, {}}, {"guest1", "chip0", {"paint-d9b93a"}, {}, {}}, {"guest2", "chip0", {"paint-3fa7a0"}, {}, {}}, {"guest3", "chip0", {"paint-e4dfd0"}, {}, {}}, {"guest4", "chip0", {"paint-7a5233"}, {}, {}}, {"guest5", "chip0", {"paint-9dbb4a"}, {}, {}},
    {"glow_cell", "glow_cell", bright, {}, {}}, {"glow_zero", "glow_zero", bright, {}, {}}, {"glow_dozen", "glow_dozen", bright, {}, {}}, {"glow_even", "glow_even", bright, {}, {}}, {"glow_spot", "glow_spot", bright, {}, {}}, {"marker", "marker", {"brass", "paint-f2ece0"}, {}, {}}};
static Props* props = new Props[2];
static places::Built* kit = new places::Built;
static places::Place& kitPlace = *new places::Place;
static bool ready, broken;

static std::string meshFile(const Kind3& k) { return std::string("roulette/") + k.file + ".mesh"; }

static void readLooks() {
    std::ifstream in(std::filesystem::path(gameDir()) / L"leet-assets" / L"roulette" / L"loose.txt");
    for (std::string line; std::getline(in, line);) {
        std::istringstream s(line);
        std::string name;
        std::vector<std::string> looks;
        s >> name;
        for (std::string look; s >> look;) looks.push_back(look);
        for (int i = 0; i < Shapes; i++)
            if (name == shapes[i].name && !looks.empty()) shapes[i].looks = looks;
    }
}

static bool takeMaterials() {
    Object* root = places::transformOf(kit->root.object);
    for (int i = 0; i < Shapes; i++) {
        Object* child = root ? il::call(root, "GetChild", {&i}) : nullptr;
        Object* renderer = il::alive(child) ? il::call(child, "GetComponent", {il::typeOf(il::cls("UnityEngine", "MeshRenderer"))}, "Type") : nullptr;
        Object* mesh = models::mesh(meshFile(shapes[i]));
        auto all = il::alive(renderer) ? il::array(il::call(renderer, "get_sharedMaterials")) : std::vector<Object*>{};
        if (!mesh || all.empty()) return false;
        shapes[i].mesh.set(mesh);
        shapes[i].materials.clear();
        for (Object* m : all) shapes[i].materials.emplace_back().set(m);
    }
    return true;
}

static bool prepare(Vec3 at) {
    if (ready || broken) return ready;
    if (!kit->step) {
        readLooks();
        kitPlace = {};
        kitPlace.id = "roulette kit", kitPlace.at = {at.x, at.y - 6, at.z};
        for (int i = 0; i < Shapes; i++) kitPlace.levels.push_back({meshFile(shapes[i]), 0.9f - 0.04f * (float)i, shapes[i].looks});
    }
    places::buildStep(kitPlace, *kit);
    if (!kit->done && !kit->failed && kit->step <= Shapes) return false;
    ready = !kit->failed && takeMaterials(), broken = !ready;
    places::remove(*kit);
    logf("roulette: chips and marks %s", ready ? "ok" : "failed");
    return ready;
}

static Object* rootOf(int desk) {
    Props& p = props[desk];
    if (il::alive(p.root.object)) return places::transformOf(p.root.object);
    Desk3 d;
    if (!deskSpace(desk, d)) return nullptr;
    for (auto& many : p.things) many.clear();
    Object* made = il::create(il::cls("UnityEngine", "GameObject"));
    bool ok = false;
    il::call(made, ".ctor", {il::str("leet roulette props")}, "String", &ok);
    if (!ok) return nullptr;
    p.root.set(made);
    Object* t = places::transformOf(made);
    Vec3 at = vec(d.out({})), size{d.scale, d.scale, d.scale};
    float half = d.yaw * 0.00872665f;
    Quat q{0, std::sin(half), 0, std::cos(half)};
    il::call(t, "set_position", {&at}), il::call(t, "set_rotation", {&q}), il::call(t, "set_localScale", {&size});
    return t;
}

static bool same(const ChipPose& a, const ChipPose& b) {
    return a.at.x == b.at.x && a.at.y == b.at.y && a.at.z == b.at.z && a.turn == b.turn && a.lean == b.lean && a.size == b.size;
}

static void show(Thing& t, bool on) {
    if (t.shown == on) return;
    il::call(t.object.object, "SetActive", {&on});
    t.shown = on;
}

static void put(int desk, int shape, size_t index, const ChipPose& pose) {
    auto& many = props[desk].things[shape];
    if (index >= many.size()) {
        std::vector<Object*> materials;
        for (auto& m : shapes[shape].materials) materials.push_back(m.object);
        Object* made = models::attach(rootOf(desk), shapes[shape].name, shapes[shape].mesh.object, materials, 0);
        if (!made) return;
        Thing& fresh = many.emplace_back();
        fresh.object.set(made), fresh.transform.set(places::transformOf(made));
    }
    if (index >= many.size() || !il::alive(many[index].object.object)) return;
    Thing& t = many[index];
    show(t, true);
    if (t.set && same(t.last, pose)) return;
    float yaw = pose.turn * 0.00872665f, tip = pose.lean * 0.00872665f;
    Vec3 at = vec(pose.at), size{pose.size, pose.size, pose.size};
    Quat q{std::sin(tip) * std::cos(yaw), std::cos(tip) * std::sin(yaw), std::sin(tip) * std::sin(yaw), std::cos(tip) * std::cos(yaw)};
    il::call(t.transform.object, "set_localPosition", {&at});
    il::call(t.transform.object, "set_localRotation", {&q});
    if (!t.set || t.last.size != pose.size) il::call(t.transform.object, "set_localScale", {&size});
    t.last = pose, t.set = true;
}

static int glowFor(const Spot& s) {
    if (s.kind == Kind::Straight) return s.numbers == 1 ? Zero : Cell;
    return s.kind == Kind::Column ? Cell : s.kind == Kind::Dozen ? Dozen : Even;
}

void propsTick(int desk, const std::vector<ChipPose>& chips, const Showing& s) {
    Vec3 at;
    float yaw = 0;
    if (!deskPlace(desk, at, yaw) || !prepare(at) || !rootOf(desk)) return;
    size_t used[Shapes]{};
    auto next = [&](int shape, const ChipPose& pose) { put(desk, shape, used[shape]++, pose); };
    for (auto& c : chips) next(c.kind, c);
    std::vector<int> bright = lit(s.hover >= 0 ? s.hover : s.number);
    for (int i : bright) next(glowFor(spots()[(size_t)i]), {0, spotPlace(i), 0, 0, 1});
    if (s.hover >= 0) {
        Kind kind = spots()[(size_t)s.hover].kind;
        if (kind >= Kind::Split && kind <= Kind::Line) next(Ring, {0, spotPlace(s.hover), 0, 0, 1});
    }
    if (s.number >= 0 && s.marker > 0.01f) next(Marker, {0, spotPlace(s.number) + P3{0, s.markerHigh, 0}, 0, 0, s.marker});
    for (int i = 0; i < Shapes; i++)
        for (size_t k = used[i]; k < props[desk].things[i].size(); k++)
            if (il::alive(props[desk].things[i][k].object.object)) show(props[desk].things[i][k], false);
}

void clearProps(int desk) {
    Props& p = props[desk];
    if (il::alive(p.root.object)) il::callStatic(il::cls("UnityEngine", "Object"), "Destroy", {p.root.object}, "Object");
    for (auto& many : p.things) {
        for (auto& t : many) t.object.set(nullptr), t.transform.set(nullptr);
        many.clear();
    }
    p.root.set(nullptr);
}

void forgetProps() {
    clearProps(0), clearProps(1);
    if (kit->step) places::remove(*kit);
    for (int i = 0; i < Shapes; i++) {
        shapes[i].mesh.set(nullptr);
        for (auto& m : shapes[i].materials) m.set(nullptr);
        shapes[i].materials.clear();
    }
    ready = broken = false;
}
}
