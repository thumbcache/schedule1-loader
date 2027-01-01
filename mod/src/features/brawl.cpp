#include "brawl.hpp"
#include "game.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>
#include <utility>

namespace brawl {
enum Joint { Hips, Spine, Spine1, Spine2, Neck, Head, LeftArm, LeftFore, LeftHand, RightArm, RightFore, RightHand, JointCount };
static constexpr const char* paths[JointCount] = {"", "mixamorig:Spine", "mixamorig:Spine1", "mixamorig:Spine2", "mixamorig:Neck", "mixamorig:Head",
    "mixamorig:LeftShoulder/mixamorig:LeftArm", "mixamorig:LeftForeArm", "mixamorig:LeftHand", "mixamorig:RightShoulder/mixamorig:RightArm", "mixamorig:RightForeArm", "mixamorig:RightHand"};
static constexpr int parents[JointCount] = {-1, Hips, Spine, Spine1, Spine2, Neck, Spine2, LeftArm, LeftFore, Spine2, RightArm, RightFore};

struct Corner {
    bool on = false, whole = false;
    il::Held npc, root, agent, health, joint[JointCount];
    Brain brain;
    Setup setup;
    Pose shown;
    float weight = 0;
    Verdict answer = Verdict::Clean;
};
static Corner corners[2];
static il::Held fists;
static bool ours, playerMayHit;
static float playerPunch = 9;
static constexpr float toDegrees = 57.29578f;

static Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static float size(Vec3 a) { return std::sqrt(dot(a, a)); }
static Vec3 unit(Vec3 a) { return size(a) < 1e-5f ? Vec3{0, 0, 1} : a * (1 / size(a)); }
static Quat times(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
static Quat about(Vec3 axis, float degrees) {
    float half = degrees / toDegrees / 2;
    axis = unit(axis) * std::sin(half);
    return {axis.x, axis.y, axis.z, std::cos(half)};
}
static Quat between(Vec3 a, Vec3 b, float part) {
    Vec3 axis = cross(a, b);
    float angle = std::atan2(size(axis), dot(a, b)) * toDegrees;
    if (size(axis) < 1e-5f) return {};
    return about(axis, angle * part);
}

static Object* part(Object* o, const char* getter) {
    Object* found = il::alive(o) ? il::call(o, getter) : nullptr;
    return il::alive(found) ? found : nullptr;
}
static Vec3 at(Object* t) { return il::value(il::call(t, "get_position"), Vec3{}); }
static Quat turnOf(Object* t) { return il::value(il::call(t, "get_rotation"), Quat{}); }
static void turnTo(Object* t, Quat q) { il::call(t, "set_rotation", {&q}); }

static bool skeleton(Corner& c) {
    Object* avatar = part(c.npc.object, "get_Avatar");
    Object* hips = avatar ? il::get<Object*>(avatar, "HipBone", nullptr) : nullptr;
    if (!il::alive(hips)) return false;
    c.joint[Hips].set(hips);
    for (int i = Spine; i < JointCount; i++) {
        Object* t = il::call(c.joint[parents[i]].object, "Find", {il::str(paths[i])});
        if (!il::alive(t)) return false;
        c.joint[i].set(t);
    }
    return true;
}

using HurtFn = void (*)(Object*, float, bool, Method*);
static HurtFn originalHurt;
static void onHurt(Object* self, float damage, bool lethal, Method* m) {
    if (!ours)
        for (auto& c : corners) {
            if (!c.on || self != c.health.object) continue;
            if (!playerMayHit) return;
            Verdict how = judge(c.brain.move, c.brain.clock, Move::Cross);
            if (how == Verdict::Missed) return;
            if (how == Verdict::Blocked) damage *= 0.25f;
            else hurt(c.brain, damage > 27 ? Move::Uppercut : Move::Cross);
        }
    originalHurt(self, damage, lethal, m);
}
static void hook() {
    static bool tried;
    if (std::exchange(tried, true)) return;
    Method* m = il::method(il::cls("ScheduleOne.NPCs", "NPCHealth"), "TakeDamage", 2);
    logf("fights: guard hook %s", m && il::detour(il::code(m), (void*)onHurt, (void**)&originalHurt) ? "ok" : "failed, fighters cannot block your punches");
}

bool taken(int corner) { return corners[corner].on; }

bool take(int corner, Object* npc, const Setup& setup) {
    Corner& c = corners[corner];
    if (c.on && c.npc.object == npc) return true;
    drop(corner);
    if (!il::alive(npc)) return false;
    hook();
    Object *movement = part(npc, "get_Movement"), *agent = movement ? il::get<Object*>(movement, "_agent", nullptr) : nullptr;
    c.npc.set(npc), c.root.set(part(npc, "get_transform")), c.health.set(part(npc, "get_Health")), c.agent.set(il::alive(agent) ? agent : nullptr);
    c.whole = skeleton(c);
    c.setup = setup, c.brain = {}, c.brain.skill = setup.skill, c.brain.pace = setup.pace, c.brain.luck = setup.seed * 2654435u + 17, c.brain.wait = 0.8f;
    c.shown = poseOf(Move::Guard, 0, 0), c.weight = 0;
    static bool told;
    if (!told) told = true, logf("fights: fighter bones %s, moving %s", c.whole ? "ok" : "failed", c.agent.object ? "ok" : "failed");
    return c.on = c.root.object && c.health.object;
}

void drop(int corner) {
    Corner& c = corners[corner];
    for (auto* h : {&c.npc, &c.root, &c.agent, &c.health}) h->set(nullptr);
    for (auto& j : c.joint) j.set(nullptr);
    c.on = c.whole = false, c.weight = 0;
}
void dropAll() { drop(0), drop(1), fists.set(nullptr), playerMayHit = false; }

static bool sound(Corner& c) { return c.on && il::alive(c.npc.object) && il::alive(c.root.object) && il::alive(c.health.object); }

static void aim(Object* bone, Object* child, Vec3 want, float amount) { turnTo(bone, times(between(unit(at(child) - at(bone)), want, amount), turnOf(bone))); }

static void wear(Corner& c, float dt) {
    if (!c.whole) return;
    for (auto& j : c.joint)
        if (!il::alive(j.object)) return void(c.whole = false);
    c.weight = std::min(1.f, c.weight + dt * 4);
    c.shown = mix(c.shown, poseOf(c.brain.move, c.brain.clock, c.brain.breath), std::min(1.f, dt * 40));
    Quat facing = turnOf(c.root.object);
    auto in = [&](Vec3 v) {
        Quat q = times(times(facing, {v.x, v.y, v.z, 0}), {-facing.x, -facing.y, -facing.z, facing.w});
        return Vec3{q.x, q.y, q.z};
    };
    const Pose& p = c.shown;
    float w = c.weight * c.weight * (3 - 2 * c.weight);
    Vec3 up{0, 1, 0}, side = in({1, 0, 0}), ahead = in({0, 0, 1});
    Vec3 low = at(c.joint[Hips].object) - up * (p.drop * 0.35f * w);
    il::call(c.joint[Hips].object, "set_position", {&low});
    for (int i : {Spine, Spine1, Spine2}) {
        float share = w / 3;
        Quat bend = times(times(about(up, p.twist * share), about(side, p.lean * share)), about(ahead, p.tilt * share));
        turnTo(c.joint[i].object, times(bend, turnOf(c.joint[i].object)));
    }
    Quat level = times(times(about(ahead, -p.tilt * 0.6f * w), about(up, -p.twist * 0.8f * w)), about(side, (p.head - p.lean * 0.6f) * w));
    turnTo(c.joint[Neck].object, times(level, turnOf(c.joint[Neck].object)));
    for (int s = 0; s < 2; s++) {
        int arm = s ? RightArm : LeftArm;
        Way u = p.upper[s], f = p.fore[s];
        aim(c.joint[arm].object, c.joint[arm + 1].object, in({u.x, u.y, u.z}), w);
        aim(c.joint[arm + 1].object, c.joint[arm + 2].object, in({f.x, f.y, f.z}), w);
    }
}

static void face(Corner& c, Vec3 towards, float dt) {
    Vec3 way = towards - at(c.root.object), ahead = il::value(il::call(c.root.object, "get_forward"), Vec3{0, 0, 1});
    way.y = ahead.y = 0;
    if (size(way) < 0.05f) return;
    turnTo(c.root.object, times(between(unit(ahead), unit(way), std::min(1.f, dt * 9)), turnOf(c.root.object)));
}

static void step(Corner& c, Vec3 towards, const Step& s, float dt) {
    if (!il::alive(c.agent.object)) return;
    if (!il::value(il::call(c.agent.object, "get_isOnNavMesh"), false)) return;
    Vec3 way = towards - at(c.root.object);
    way.y = 0, way = unit(way);
    Vec3 aside{way.z, 0, -way.x}, by = (way * s.ahead + aside * s.aside) * dt;
    il::call(c.agent.object, "Move", {&by}, "Vector3");
}

static bool playerSwings(Object* player, float dt) {
    playerPunch += dt;
    static float looked;
    if (!il::alive(fists.object) && (looked += dt) > 1) {
        looked = 0;
        for (Object* o : il::array(il::callStatic(il::cls("UnityEngine", "Resources"), "FindObjectsOfTypeAll", {il::typeOf(il::cls("ScheduleOne.Combat", "PunchController"))}, "Type")))
            if (il::alive(o) && il::get<Object*>(o, "player", nullptr) == player) fists.set(o);
    }
    if (!il::alive(fists.object)) return false;
    static bool was;
    bool now = il::value(il::call(fists.object, "get_IsPunching"), false);
    if (now && !was) playerPunch = 0;
    was = now;
    return il::value(il::call(fists.object, "get_IsLoading"), false) || playerPunch < 0.15f;
}

static void smack(Vec3 where) {
    Object* noise = il::alive(fists.object) ? il::get<Object*>(fists.object, "PunchSound", nullptr) : nullptr;
    if (!il::alive(noise)) return;
    il::call(il::call(noise, "get_transform"), "set_position", {&where});
    il::call(noise, "Play");
}

static void strike(Corner& to, float damage) {
    bool lethal = false;
    ours = true;
    il::call(to.health.object, "TakeDamage", {&damage, &lethal});
    ours = false;
}
static void strikePlayer(Object* player, float damage) {
    Object* body = il::get<Object*>(player, "Health", nullptr);
    bool flinch = true, mist = false;
    damage = std::min(damage, 18.f);
    if (il::alive(body)) il::call(body, "TakeDamage", {&damage, &flinch, &mist});
}

void round(Object* player, float dt, const std::function<void(int, Verdict)>& landed) {
    dt = std::min(dt, 0.05f);
    bool alone = !sound(corners[1]);
    playerMayHit = player != nullptr;
    if (alone && !il::alive(player)) return;
    bool swing = player && playerSwings(player, dt);
    for (int i = 0; i < 2; i++) {
        Corner &me = corners[i], &other = corners[1 - i];
        if (!sound(me)) continue;
        Vec3 rival = alone ? at(il::call(player, "get_transform")) : at(other.root.object), gap = rival - at(me.root.object);
        gap.y = 0;
        bool threat = alone ? swing && size(gap) < 2.2f : attack(other.brain.move) && other.brain.clock < impactOf(other.brain.move);
        Step s = think(me.brain, {size(gap), threat}, dt);
        face(me, rival, dt), step(me, rival, s, dt), wear(me, dt);
        if (!s.hit) continue;
        Verdict how = alone ? Verdict::Clean : judge(other.brain.move, other.brain.clock, s.with);
        landed(i, how);
        if (how == Verdict::Missed) continue;
        float damage = me.setup.damage * strengthOf(s.with) * (how == Verdict::Blocked ? 0.25f : 1);
        smack(at(me.root.object) + Vec3{0, 1.5f, 0} + unit(gap) * 0.8f);
        if (alone) strikePlayer(player, damage);
        else {
            if (how == Verdict::Clean) hurt(other.brain, s.with);
            strike(other, damage);
        }
    }
}

void rest(float dt) {
    playerMayHit = false;
    for (auto& c : corners) {
        if (!sound(c)) continue;
        c.brain.clock += dt, c.brain.breath += dt;
        if (c.brain.clock > lengthOf(c.brain.move)) c.brain.move = Move::Guard, c.brain.clock = 0;
        wear(c, dt);
    }
}

void winner(int corner) {
    if (sound(corners[corner])) celebrate(corners[corner].brain);
}
}
