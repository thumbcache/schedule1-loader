#include "moves_look.hpp"
#include "camera.hpp"
#include "camera_cast.hpp"
#include "moves_math.hpp"
#include "substances.hpp"
#include <map>

namespace moves::look {
using camera::put;
using camera::quat;
using camera::transformOf;
using camera::vec;
using use::Place;

struct Skeleton {
    il::Held avatar, root, bone[BoneCount];
    float shown = 0, away = 0, speed = 0, fast = 0, climb = 0;
    Figure last;
    Doing doing;
    V before;
    int told = 0;
    bool known = false, beside = false;
};
struct Rung { il::Held ladder; Place at; float width = 0, tall = 0, first = 0.15f, step = 0.3f; };

static std::map<Object*, Skeleton> bodies;
static std::vector<Rung> ladders;
static il::Held self, officer;
static Object* seen;
static float dt, lungeTime = -1, lungeLength, asked;

static bool learn(Skeleton& s, Object* avatar) {
    Object* t = il::get<Object*>(avatar, "HipBone", nullptr);
    if (!il::alive(t) || !transformOf(avatar)) return false;
    s.avatar.set(avatar), s.root.set(transformOf(avatar)), s.bone[Hips].set(t);
    for (int i = Spine; i < BoneCount; i++) {
        t = il::call(s.bone[boneParents[i]].object, "Find", {il::str(std::string("mixamorig:") + boneNames[i])});
        if (!il::alive(t)) return false;
        s.bone[i].set(t);
    }
    return true;
}

static void forget(Skeleton& s) {
    s.avatar.set(nullptr), s.root.set(nullptr);
    for (auto& b : s.bone) b.set(nullptr);
}

static Skeleton* bodyOf(Object* owner) {
    Object* avatar = il::alive(owner) ? il::get<Object*>(owner, "Avatar", nullptr) : nullptr;
    if (!il::alive(avatar)) return nullptr;
    Skeleton& s = bodies[owner];
    bool whole = s.avatar.object == avatar && il::alive(s.root.object);
    for (auto& b : s.bone) whole &= il::alive(b.object);
    if (whole || learn(s, avatar)) return &s;
    static bool told;
    if (!told) told = true, logf("moves: a body without the usual bones, left alone");
    forget(s);
    return nullptr;
}

static void curl(Skeleton& s, float degrees, float amount) {
    static const float share[3] = {0.42f, 0.36f, 0.22f};
    if (amount < 0.02f) return;
    for (int side = 0; side < 2; side++) {
        Object* t = s.bone[side ? RightHand : LeftHand].object;
        for (int i = 0; i < 3; i++) {
            t = il::call(t, "Find", {il::str(std::string("mixamorig:") + (side ? "Right" : "Left") + "HandIndex" + char('1' + i))});
            if (!il::alive(t)) return;
            put(t, "set_localRotation", use::mix(quat(t, "get_localRotation"), use::around({1, 0, 0}, degrees * share[i]), amount));
        }
    }
}

static void wear(Skeleton& s, const Figure& f, Place root, float amount) {
    Body b = build(f);
    Q now[BoneCount];
    for (int i = 0; i < BoneCount; i++) now[i] = quat(s.bone[i].object, "get_rotation");
    float legs = b.share[Hips] * amount;
    put(s.bone[Hips].object, "set_position", use::mix(vec(s.bone[Hips].object, "get_position"), root.at + use::turn(root.facing, b.hips), legs));
    for (int i = 0; i < BoneCount; i++) put(s.bone[i].object, "set_rotation", use::mix(now[i], root.facing * b.turn[i], b.share[i] * amount));
    curl(s, f.curl, std::min(f.arms[0], f.arms[1]) * amount);
}

static bool holding(Skeleton& s) { return il::alive(il::get<Object*>(s.avatar.object, "<CurrentEquippable>k__BackingField", nullptr)); }

static Figure figureOf(Skeleton& s, const Doing& d) {
    Figure f;
    switch (d.act) {
    case Act::Slide:
        f = sliding(d.time, d.lean);
        if (holding(s)) f.arms[0] = f.arms[1] = 0;
        return f;
    case Act::Climb: return climbing({d.rung, d.height, d.distance, 0.16f, s.climb, d.top});
    case Act::Vault: return vaulting(d.height, d.reach, d.risen, d.share);
    default: return fallen(d.down, d.time);
    }
}

static Place standing(Skeleton& s) {
    V forward = camera::ahead(quat(s.root.object, "get_rotation"));
    return {vec(s.root.object, "get_position"), camera::looking(flat(forward))};
}

static void dressOne(Skeleton& s, const Doing& d) {
    bool on = d.act != Act::None;
    s.shown = std::clamp(s.shown + (on ? dt : -dt) / 0.16f, 0.f, 1.f);
    if (s.shown <= 0) return;
    if (on) s.last = figureOf(s, d), s.doing = d;
    wear(s, s.last, on ? d.root : standing(s), use::smooth(s.shown));
    int bit = 1 << (int)s.doing.act;
    if (!(s.told & bit)) s.told |= bit, logf("moves: body pose %d shown", (int)s.doing.act);
}

static void measureRungs(Rung& r, Object* ladder) {
    struct Kind { const char* path; float first, step; V axis; };
    static const Kind kinds[] = {{"ladder_a/Yellow Ladder", 1.64f, 8.66f, {0, 1, 0}}, {"SM_Ladder", 0.08f, 0.2024f, {0, 0, 1}}};
    for (auto& k : kinds) {
        Object* t = il::call(ladder, "Find", {il::str(k.path)});
        if (!il::alive(t)) continue;
        float size = use::dot(vec(t, "get_lossyScale"), k.axis), step = k.step * size;
        if (step < 0.2f || step > 0.5f) continue;
        r.step = step, r.first = vec(t, "get_position").y - r.at.at.y + k.first * size;
        return;
    }
}

static void findLadders() {
    Class* c = il::cls("ScheduleOne.Map", "Ladder");
    il::Uncollected keep;
    Object* found = c ? il::callStatic(il::cls("UnityEngine", "Object"), "FindObjectsOfType", {il::typeOf(c)}, "Type") : nullptr;
    for (Object* o : il::array(found)) {
        Object* t = il::alive(o) ? il::call(o, "get_LadderTransform") : nullptr;
        if (!il::alive(t)) continue;
        Vec2 size = il::value(il::call(o, "get_LadderSize"), Vec2{});
        Rung r;
        r.at = {vec(o, "get_BottomCenter"), quat(t, "get_rotation")}, r.width = size.x, r.tall = size.y;
        measureRungs(r, t);
        ladders.push_back(r), ladders.back().ladder.set(o);
    }
    logf("moves: %d ladders", (int)ladders.size());
}

static Doing climbOn(const Rung& r, V feet) {
    Doing d;
    V ahead = use::unit(flat(camera::ahead(r.at.facing))), side = use::cross({0, 1, 0}, ahead), offset = r.at.at - feet;
    float across = use::dot(offset, side), room = std::max(0.f, r.width / 2 - 0.24f);
    d.act = Act::Climb, d.rung = r.step, d.height = -offset.y - r.first, d.top = r.tall + offset.y + 0.05f;
    d.distance = std::clamp(use::dot(offset, ahead), 0.3f, 0.7f);
    d.root = {feet + side * (across - std::clamp(across, -room, room)), camera::looking(ahead)};
    return d;
}

bool climb(Object* ladder, V feet, Doing& out) {
    for (auto& r : ladders)
        if (r.ladder.object == ladder) return out = climbOn(r, feet), true;
    return false;
}

static const Rung* ladderAt(V feet) {
    for (auto& r : ladders) {
        V offset = feet - r.at.at, ahead = camera::ahead(r.at.facing), side = use::turn(r.at.facing, {1, 0, 0});
        if (std::abs(use::dot(offset, side)) < r.width / 2 + 0.35f && std::abs(use::dot(offset, ahead)) < 0.9f && offset.y > 0.12f && offset.y < r.tall) return &r;
    }
    return nullptr;
}

static void settle(Skeleton& s, bool moving) { s.climb = std::clamp(s.climb + (moving ? -dt : dt) / 0.2f, 0.f, 1.f); }

static uint64_t lobby() {
    Object* l = il::singleton(il::cls("ScheduleOne.Networking", "Lobby"));
    return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0;
}
static Class* rooms() { return il::cls("Steamworks", "SteamMatchmaking"); }

static bool fallShared(Object* player) {
    uint64_t room = lobby(), who = strtoull(il::text(il::call(player, "get_PlayerCode")).c_str(), nullptr, 10);
    return room && who && il::text(il::callStatic(rooms(), "GetLobbyMemberData", {&room, &who, il::str("leet.move")})) == "fall";
}

void share(Act act) {
    static bool sent;
    bool down = act == Act::Fall;
    uint64_t room = down != sent ? lobby() : 0;
    sent = down;
    if (room) il::callStatic(rooms(), "SetLobbyMemberData", {&room, il::str("leet.move"), il::str(down ? "fall" : "")});
}

static Doing guess(Object* player, Skeleton& s, bool ask) {
    Place at = standing(s);
    V moved = at.at - s.before;
    float rate = s.known && dt > 0 ? use::length(flat(moved)) / dt : 0, rise = s.known && dt > 0 ? moved.y / dt : 0;
    s.before = at.at, s.known = true;
    s.speed = rate > 15 ? 0 : toward(s.speed, rate, 10, dt);
    bool crouched = il::get<bool>(player, "<Crouched>k__BackingField", false);
    s.fast = crouched && s.speed > (s.doing.act == Act::Slide && s.shown > 0 ? 2.3f : 4) ? s.fast + dt : 0;
    if (ask) s.beside = fallShared(player);
    Doing d;
    d.root = at;
    if (s.beside) d.act = Act::Fall, d.time = s.away += dt, d.down = use::ramp(s.away, 0.05f, Fall::down);
    else if (s.away = 0; s.fast > 0.08f) d.act = Act::Slide, d.time = s.fast;
    else if (const Rung* r = ladderAt(at.at); r && !il::get<bool>(player, "<IsGrounded>k__BackingField", true)) d = climbOn(*r, at.at), settle(s, std::abs(rise) > 0.2f);
    return d;
}

static void others() {
    static Class* c = il::cls("ScheduleOne.PlayerScripts", "Player");
    Object* all = nullptr;
    if (!il::getStatic(c, "PlayerList", &all)) return;
    bool ask = (asked += dt) > 0.4f;
    if (ask) asked = 0;
    for (Object* p : il::list(all)) {
        if (!il::alive(p) || p == self.object) continue;
        Object* car = il::get<Object*>(p, "<CurrentVehicle>k__BackingField", nullptr);
        if (il::alive(car)) continue;
        if (Skeleton* s = bodyOf(p)) dressOne(*s, guess(p, *s, ask));
    }
}

static void officerLunge() {
    if (lungeTime < 0 || !il::alive(officer.object) || !il::alive(self.object)) return;
    lungeTime += dt;
    if (lungeTime > lungeLength + 0.3f) return void(lungeTime = -1);
    Skeleton* s = bodyOf(officer.object);
    if (!s) return;
    Place at = standing(*s);
    V way = vec(transformOf(self.object), "get_position") - at.at;
    at.facing = camera::looking(flat(way));
    float fade = use::ramp(lungeTime, 0, 0.15f) * (1 - use::ramp(lungeTime, lungeLength, lungeLength + 0.3f));
    wear(*s, lunging(lungeTime, {0, 0, use::length(flat(way))}), at, fade);
}

static void dress() {
    if (dt <= 0 || !il::alive(self.object)) return;
    if (Skeleton* s = bodyOf(self.object)) {
        const Doing& d = doing();
        if (d.act == Act::Climb) settle(*s, std::abs(d.lean) > 0.2f);
        dressOne(*s, d);
    }
    others();
    officerLunge();
    dt = 0;
}

void prepare(const Frame& f) {
    self.set(f.player);
    dt = f.paused ? 0 : f.dt;
    if (seen != f.player) seen = f.player, ladders.clear(), findLadders();
    camera::beforeDraw(dress);
}

void lunge(Object* who, float seconds) { officer.set(who), lungeTime = 0, lungeLength = seconds; }

void leave() {
    for (auto& [owner, s] : bodies) forget(s);
    for (auto& r : ladders) r.ladder.set(nullptr);
    bodies.clear(), ladders.clear();
    self.set(nullptr), officer.set(nullptr);
    lungeTime = -1, seen = nullptr;
}
}
