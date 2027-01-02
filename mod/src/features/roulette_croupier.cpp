#include "character_library.hpp"
#include "npcs.hpp"
#include "places_build.hpp"
#include "roulette.hpp"
#include <algorithm>
#include <cmath>

namespace roulette {
namespace {
enum Joint { Hips, Spine, Spine1, Spine2, Neck, Head, LeftArm, LeftFore, LeftHand, RightArm, RightFore, RightHand, Joints };
struct Worker {
    npcs::Id id = 0;
    il::Held npc, root, agent, joint[Joints];
    float waited = 9, weight = 0, dressIn = 0;
    int dressed = 0;
    bool whole = false, gone = false, down = false;
};
}
static constexpr const char* paths[Joints] = {"", "mixamorig:Spine", "mixamorig:Spine1", "mixamorig:Spine2", "mixamorig:Neck", "mixamorig:Head",
    "mixamorig:LeftShoulder/mixamorig:LeftArm", "mixamorig:LeftForeArm", "mixamorig:LeftHand", "mixamorig:RightShoulder/mixamorig:RightArm", "mixamorig:RightForeArm", "mixamorig:RightHand"};
static constexpr int parents[Joints] = {-1, Hips, Spine, Spine1, Spine2, Neck, Spine2, LeftArm, LeftFore, Spine2, RightArm, RightFore};
static constexpr float palm = palmLong, degree = 0.01745329f;
static Worker* workers = new Worker[2];

static Object* part(Object* o, const char* getter) {
    Object* found = il::alive(o) ? il::call(o, getter) : nullptr;
    return il::alive(found) ? found : nullptr;
}
static P3 placeOf(Object* t) { return local(il::value(il::call(t, "get_position"), Vec3{})); }
static Quat turnOf(Object* t) { return il::value(il::call(t, "get_rotation"), Quat{}); }
static void turnTo(Object* t, Quat q) { il::call(t, "set_rotation", {&q}); }
static Quat times(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
static Quat about(P3 axis, float degrees) {
    float half = degrees * degree / 2;
    axis = unit(axis) * std::sin(half);
    return {axis.x, axis.y, axis.z, std::cos(half)};
}
static Quat swing(P3 from, P3 to, float share) {
    P3 axis = cross(from, to);
    return length(axis) < 1e-5f ? Quat{} : about(axis, std::atan2(length(axis), dot(from, to)) / degree * share);
}

static bool skeleton(Worker& w) {
    Object* avatar = part(w.npc.object, "get_Avatar");
    Object* hips = avatar ? il::get<Object*>(avatar, "HipBone", nullptr) : nullptr;
    if (!il::alive(hips)) return false;
    w.joint[Hips].set(hips);
    for (int i = Spine; i < Joints; i++) {
        Object* t = il::call(w.joint[parents[i]].object, "Find", {il::str(paths[i])});
        if (!il::alive(t)) return false;
        w.joint[i].set(t);
    }
    return true;
}

static void steer(Object* agent, bool on) {
    static auto place = (void (*)(Object*, bool))il::engine("UnityEngine.AI.NavMeshAgent::set_updatePosition");
    static auto turn = (void (*)(Object*, bool))il::engine("UnityEngine.AI.NavMeshAgent::set_updateRotation");
    if (il::alive(agent) && place && turn) place(agent, on), turn(agent, on);
}

static void aware(Object* npc, bool on) {
    Object* senses = part(npc, "get_Awareness");
    if (senses) il::call(senses, "SetAwarenessActive", {&on});
}

static void dress(Worker& w) {
    static constexpr struct { const char* id; character::Tint tint; } clothes[] = {{"buttonupshirt", {0.92f, 0.92f, 0.9f}}, {"openvest", {0.09f, 0.08f, 0.09f}}, {"jeans", {0.08f, 0.08f, 0.09f}}, {"belt", {0.07f, 0.06f, 0.06f}}, {"dressshoes", {0.08f, 0.07f, 0.07f}}};
    Object* appearance = part(part(w.npc.object, "get_Avatar"), "get_Appearance");
    if (!appearance) return;
    il::Held outfit, all;
    outfit.set(il::callStatic(il::cls("UnityEngine", "ScriptableObject"), "CreateInstance", {il::typeOf(il::cls("ScheduleOne.Core.Avatar", "Outfit"))}, "Type"));
    all.set(il::newArray(il::cls("ScheduleOne.Core.Avatar", "SerializedAvatarObject"), std::size(clothes)));
    bool ok = outfit.object && all.object;
    for (size_t i = 0; ok && i < std::size(clothes); i++) {
        character::Packed p;
        ok = character::avatarObject(clothes[i].id) && character::packed(clothes[i].id, &clothes[i].tint, p);
        if (ok) ((character::Packed*)((char*)all.object + 0x20))[i] = p;
    }
    if (ok) il::stored(all.object, std::size(clothes) * sizeof(character::Packed));
    if (ok) ok = il::setRef(outfit.object, "AvatarObjects", all.object);
    bool worn = false;
    if (ok) il::call(appearance, "ApplyOutfit", {outfit.object}, "Outfit", &worn);
    if (il::alive(outfit.object)) il::callStatic(il::cls("UnityEngine", "Object"), "Destroy", {outfit.object}, "Object");
    outfit.set(nullptr), all.set(nullptr);
    if (w.dressed++ == 0) logf("roulette: the croupier's clothes %s", worn ? "ok" : "failed");
}

static void forget(Worker& w) {
    for (auto* h : {&w.npc, &w.root, &w.agent}) h->set(nullptr);
    for (auto& j : w.joint) j.set(nullptr);
    w = {};
}

void clearCroupier(int desk) {
    Worker& w = workers[desk];
    npcs::Id id = w.id;
    if (il::alive(w.npc.object)) {
        aware(w.npc.object, true);
        steer(w.agent.object, true);
    }
    forget(w);
    if (id) npcs::remove(id);
}

static bool call(Worker& w, int desk, P3 post, float yaw) {
    if (w.waited < 5 || !npcs::ready()) return false;
    w.waited = 0;
    npcs::Spec s;
    s.name = "Croupier", s.place = vec(post), s.yaw = yaw, s.look = npcs::Look::Office, s.seed = 7310u + (unsigned)desk * 7;
    w.id = npcs::spawn(s), w.gone = w.down = false;
    if (!w.id) return false;
    npcs::whenOver(w.id, [&w, id = w.id](npcs::End how) {
        if (w.id == id) w.gone = how == npcs::End::Removed, w.down = !w.gone;
    });
    logf("roulette: a croupier was called to table %d", desk);
    return true;
}

static bool wake(Worker& w, int desk) {
    if (w.npc.object) return il::alive(w.npc.object) && il::alive(w.root.object);
    Object* npc = npcs::object(w.id);
    if (!il::alive(npc)) return false;
    Object *movement = part(npc, "get_Movement"), *agent = movement ? il::get<Object*>(movement, "_agent", nullptr) : nullptr;
    w.npc.set(npc), w.root.set(part(npc, "get_transform")), w.agent.set(il::alive(agent) ? agent : nullptr);
    aware(npc, false);
    steer(w.agent.object, false);
    w.whole = skeleton(w), w.dressIn = 0.5f;
    logf("roulette: croupier %d, bones %s", desk, w.whole ? "ok" : "failed");
    return w.root.object != nullptr;
}

static void stand(Worker& w, P3 post, float yaw) {
    P3 at = placeOf(w.root.object);
    if (std::hypot(at.x - post.x, at.z - post.z) > 0.01f || std::fabs(at.y - post.y) > 0.25f) {
        Vec3 there = vec(post);
        il::call(w.root.object, "set_position", {&there});
    }
    turnTo(w.root.object, about({0, 1, 0}, yaw));
}

static P3 arm(Worker& w, int upper, P3 tip, P3 side, float share) {
    Object *a = w.joint[upper].object, *b = w.joint[upper + 1].object, *c = w.joint[upper + 2].object;
    P3 shoulder = placeOf(a), elbow = placeOf(b), wrist = placeOf(c), goal = tip - unit(tip - shoulder) * palm;
    Arm to = reach(shoulder, goal, length(elbow - shoulder), length(wrist - elbow), side);
    turnTo(a, times(swing(unit(elbow - shoulder), to.upper, share), turnOf(a)));
    turnTo(b, times(swing(unit(placeOf(c) - placeOf(b)), to.fore, share), turnOf(b)));
    P3 now = placeOf(c);
    return now + unit(now - placeOf(b)) * palm;
}

static P3 pose(Worker& w, const Desk3& d, const Croupier& p, float dt) {
    w.weight = std::min(1.f, w.weight + dt * 2);
    float share = ease(w.weight);
    P3 up{0, 1, 0}, ahead = d.wayOut({0, 0, -1}), side = cross(up, ahead);
    for (int i : {Spine, Spine1, Spine2}) turnTo(w.joint[i].object, times(times(about(up, p.twist * share / 3), about(side, p.lean * share / 3)), turnOf(w.joint[i].object)));
    turnTo(w.joint[Neck].object, times(about(side, p.head * share), turnOf(w.joint[Neck].object)));
    arm(w, LeftArm, d.out(p.left), side * -0.7f + up * -1 + ahead * -0.4f, share);
    return d.in(arm(w, RightArm, d.out(p.right), side * 0.7f + up * -1 + ahead * -0.4f, share));
}

bool croupierTick(const Frame& f, int desk, bool wanted, const Croupier& p, P3& hand) {
    Worker& w = workers[desk];
    Desk3 d;
    if (!wanted || !deskSpace(desk, d)) {
        if (w.id) clearCroupier(desk);
        return false;
    }
    w.waited += f.dt;
    P3 post = d.at + d.wayOut(croupierPost(d.scale) * d.scale);
    float yaw = d.yaw + 180;
    if (w.gone || (w.id && !npcs::exists(w.id))) forget(w);
    if (!w.id) return call(w, desk, post, yaw), false;
    if (w.down || !wake(w, desk)) return false;
    stand(w, post, yaw);
    if (w.dressIn > 0 && (w.dressIn -= f.dt) <= 0) dress(w);
    for (auto& j : w.joint)
        if (w.whole && !il::alive(j.object)) w.whole = false;
    if (!w.whole) return false;
    hand = pose(w, d, p, std::min(f.dt, 0.05f));
    return true;
}
}
