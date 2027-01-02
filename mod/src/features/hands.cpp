#include "hands.hpp"
#include "breakin_core.hpp"
#include "camera.hpp"
#include "camera_cast.hpp"
#include "models.hpp"
#include "props_world.hpp"
#include "weapons.hpp"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <utility>

namespace hands {
using camera::put;
using camera::quat;
using camera::vec;
struct Tint { float r = 0, g = 0, b = 0, a = 1; };
struct Side {
    il::Held made, mesh, points, normals, bone;
    Fingers now;
    Q fore;
    bool known = false, away = false;
};
struct Pair { Side side[2]; Tint skin; bool failed = false; };
static auto& pairs = *new std::map<Object*, Pair>;
static Skin skins[2];
static bool loaded, usable;

static bool load() {
    if (loaded) return usable;
    loaded = true;
    std::ifstream in(std::filesystem::path(gameDir()) / L"leet-assets" / L"hands" / L"hand.skin", std::ios::binary);
    std::string bytes{std::istreambuf_iterator<char>(in), {}};
    usable = read(bytes, skins[0]);
    if (usable) skins[1] = mirrored(skins[0]);
    logf("hands: %s, %d points", usable ? "ok" : "missing", (int)skins[0].points.size());
    return usable;
}

static const Fingers& gripOf(int side, int grasp) {
    static Fingers known[2][breakin::GraspCount];
    static bool solved[2][breakin::GraspCount];
    if (!std::exchange(solved[side][grasp], true)) known[side][grasp] = breakin::fingersFor(skins[side], grasp);
    return known[side][grasp];
}

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }

static bool build(Side& s, int side, Object* parent, Tint skin) {
    const Skin& k = skins[side];
    Object *mesh = il::create(unity("Mesh")), *points = il::newArray(unity("Vector3"), k.points.size()), *normals = il::newArray(unity("Vector3"), k.points.size()), *index = il::newArray(il::cls("System", "Int32"), k.index.size());
    bool ok = false;
    if (mesh) il::call(mesh, ".ctor", {}, nullptr, &ok);
    if (!ok || !points || !normals || !index) return false;
    s.mesh.set(mesh), s.points.set(points), s.normals.set(normals);
    memcpy((char*)points + 0x20, k.points.data(), k.points.size() * sizeof(V)), memcpy((char*)normals + 0x20, k.normals.data(), k.normals.size() * sizeof(V)), memcpy((char*)index + 0x20, k.index.data(), k.index.size() * 4);
    il::call(mesh, "MarkDynamic");
    il::call(mesh, "set_vertices", {points}), il::call(mesh, "set_normals", {normals}), il::call(mesh, "set_triangles", {index});
    Object* gun = weapons::findDefinition("m1911");
    Object* donor = gun ? weapons::donorMaterial(il::get<Object*>(gun, "Equippable", nullptr)) : nullptr;
    Object* look = donor ? models::material(donor, "", skin.r, skin.g, skin.b, 0, 0.36f) : nullptr;
    Object* made = look ? models::attach(parent, side ? "leet right hand" : "leet left hand", mesh, {look}, 0) : nullptr;
    s.made.set(made);
    return il::alive(made);
}

static void tuck(Side& s, Object* bone, bool away) {
    if (s.away == away && s.bone.object == bone) return;
    if (il::alive(bone)) put(bone, "set_localScale", away ? V{0.001f, 0.001f, 0.001f} : V{1, 1, 1});
    s.bone.set(bone), s.away = away;
}

static void remove(Side& s) {
    if (s.away) tuck(s, s.bone.object, false);
    props::drop(s.made), props::drop(s.mesh);
    s.points.set(nullptr), s.normals.set(nullptr), s.bone.set(nullptr);
    s.known = false;
}

static float apart(const Fingers& a, const Fingers& b) {
    float most = std::abs(a.across - b.across);
    for (int i = 0; i < 5; i++) for (int k = 0; k < 3; k++) most = std::max(most, std::abs(a.bend[i][k] - b.bend[i][k]));
    return most;
}

void wear(Object* avatar, Object* const (&hand)[2], Object* const (&fore)[2], const moves::Figure& f, float shown, float dt) {
    if (!load()) return;
    if (shown < 0.5f) return off(avatar);
    Pair& p = pairs[avatar];
    if (p.failed) return;
    Object* appearance = il::call(avatar, "get_Appearance");
    Tint skin = il::alive(appearance) ? il::get(appearance, "_appliedSkinColor", Tint{0.72f, 0.53f, 0.42f, 1}) : Tint{0.72f, 0.53f, 0.42f, 1};
    if (std::memcmp(&skin, &p.skin, sizeof skin)) remove(p.side[0]), remove(p.side[1]), p.skin = skin;
    for (int i = 0; i < 2; i++) {
        Side& s = p.side[i];
        if (f.arms[i] < 0.5f) {
            if (il::alive(s.made.object)) tuck(s, hand[i], false), props::show(s.made.object, false);
            continue;
        }
        if (!il::alive(s.made.object) && (remove(s), !build(s, i, fore[i], skin))) return p.failed = true, logf("hands: could not be made");
        Q turn = quat(hand[i], "get_rotation"), bent = use::inverse(turn) * quat(fore[i], "get_rotation");
        Fingers want = loose(f.curl);
        if (f.grasp[i] > 0 && f.grasp[i] < breakin::GraspCount) want = mixed(want, gripOf(i, f.grasp[i]), use::clamp01(f.grasped[i]));
        Fingers next = s.known ? mixed(s.now, want, 1 - std::exp(-16 * dt)) : want;
        if (!s.known || apart(next, s.now) > 0.05f || std::abs(use::dot(bent, s.fore)) < 0.99995f) {
            shape(skins[i], next, bent, (V*)((char*)s.points.object + 0x20), (V*)((char*)s.normals.object + 0x20));
            il::call(s.mesh.object, "set_vertices", {s.points.object}), il::call(s.mesh.object, "set_normals", {s.normals.object}), il::call(s.mesh.object, "RecalculateBounds");
            s.now = next, s.fore = bent, s.known = true;
        }
        V size = vec(fore[i], "get_lossyScale");
        Object* t = camera::transformOf(s.made.object);
        put(t, "set_localScale", V{1 / std::max(size.x, 1e-4f), 1 / std::max(size.y, 1e-4f), 1 / std::max(size.z, 1e-4f)});
        props::put(s.made.object, {vec(hand[i], "get_position"), turn});
        if (!s.away) props::show(s.made.object, true);
        tuck(s, hand[i], true);
    }
}

void off(Object* avatar) {
    auto it = pairs.find(avatar);
    if (it == pairs.end()) return;
    for (Side& s : it->second.side)
        if (s.away) tuck(s, s.bone.object, false), props::show(s.made.object, false), s.known = false;
}

void clear() {
    for (auto& [avatar, p] : pairs) remove(p.side[0]), remove(p.side[1]);
    pairs.clear();
}
}
