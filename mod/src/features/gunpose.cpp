#include "gunpose.hpp"
#include "gunpose_parts.hpp"
#include "attach.hpp"

namespace gunpose {
static const char* fingerNames[6] = {"Thumb1", "Thumb1/%Thumb2", "Thumb1/%Thumb2/%Thumb3", "Index1", "Index1/%Index2", "Index1/%Index2/%Index3"};

struct Side { il::Held arm, fore, hand, fingers[6]; V armRest; };
struct Arms {
    il::Held avatar, eye, holder;
    Side right, left;
    V avatarRest;
    float handScale = 25, upper = 0.0629f, fore = 0.0649f;
    bool ready = false, placed = false;
};
struct Carried {
    il::Held gun;
    void* native = nullptr;
    Fit fit;
    Wish wish;
    Joint given;
    V size{1, 1, 1};
    Movers movers;
    Settle left, right;
    Elbows elbows;
    float dt = 0;
    bool ready = false, wanted = false, placed = false, hidden = false;
};
struct Leaving {
    Copy copy;
    Fit fit;
    Wish wish;
    Elbows elbows;
    bool active = false, stepped = false, shown = false;
};
static Arms arms;
static Carried now;
static Leaving old;
static int quiet;

using UpdateFn = void (*)(Object*, Method*);
static UpdateFn original;
using UnequipFn = void (*)(Object*, Method*);
static UnequipFn originalUnequip;

static Joint jointOf(Object* t) { return {vec(t, "get_position"), quat(t, "get_rotation")}; }
static Object* parentOf(Object* t) { return il::alive(t) ? il::call(t, "get_parent") : nullptr; }
static Object* find(Object* t, const std::string& path) {
    Object* found = il::alive(t) ? il::call(t, "Find", {il::str(path)}, "String") : nullptr;
    return il::alive(found) ? found : nullptr;
}

static bool takeSide(Side& side, Object* hand, const std::string& prefix) {
    if (!il::alive(hand)) return false;
    Object *fore = parentOf(hand), *arm = parentOf(fore);
    if (!il::alive(arm)) return false;
    side.hand.set(hand), side.fore.set(fore), side.arm.set(arm);
    side.armRest = vec(arm, "get_localPosition");
    for (int i = 0; i < 6; i++) {
        std::string path = prefix + "Hand" + fingerNames[i];
        for (size_t at; (at = path.find('%')) != std::string::npos;) path.replace(at, 1, prefix + "Hand");
        Object* finger = find(hand, path);
        if (!finger) return false;
        side.fingers[i].set(finger);
    }
    return true;
}

static bool armsAlive() {
    if (!arms.ready || !il::alive(arms.avatar.object) || !il::alive(arms.eye.object)) return false;
    for (Side* s : {&arms.right, &arms.left})
        if (!il::alive(s->arm.object) || !il::alive(s->hand.object)) return false;
    return true;
}
static bool gunAlive() { return il::alive(now.gun.object) && il::nativePtr(now.gun.object) == now.native; }

static void letGo() {
    for (Side* s : {&arms.right, &arms.left}) {
        if (arms.placed && il::alive(s->arm.object)) put(s->arm.object, "set_localPosition", s->armRest);
        for (auto* h : {&s->arm, &s->fore, &s->hand}) h->set(nullptr);
        for (auto& finger : s->fingers) finger.set(nullptr);
    }
    if (arms.placed && il::alive(arms.avatar.object)) put(arms.avatar.object, "set_localPosition", arms.avatarRest);
    arms.avatar.set(nullptr), arms.eye.set(nullptr), arms.holder.set(nullptr);
    arms = {};
}

static bool takeArms(Object* avatar, Object* camera) {
    Object* t = transformOf(avatar);
    if (armsAlive() && arms.avatar.object == t && arms.eye.object == camera) return true;
    letGo();
    Object* hand = il::get<Object*>(avatar, "RightHandContainer", nullptr);
    Object* chest = parentOf(parentOf(parentOf(parentOf(hand))));
    Object* other = find(chest, "mixamorig:LeftShoulder/mixamorig:LeftArm/mixamorig:LeftForeArm/mixamorig:LeftHand");
    if (!t || !takeSide(arms.right, hand, "mixamorig:Right") || !takeSide(arms.left, other, "mixamorig:Left")) return letGo(), false;
    arms.avatar.set(t), arms.eye.set(camera), arms.holder.set(avatar);
    arms.avatarRest = vec(t, "get_localPosition");
    float scale = vec(hand, "get_lossyScale").x;
    if (scale > 1) arms.handScale = scale;
    float upper = feel::size(vec(arms.right.fore.object, "get_position") - vec(arms.right.arm.object, "get_position"));
    float fore = feel::size(vec(arms.right.hand.object, "get_position") - vec(arms.right.fore.object, "get_position"));
    if (upper > 0.03f && upper < 0.12f && fore > 0.03f && fore < 0.12f) arms.upper = upper, arms.fore = fore;
    return arms.ready = true;
}

static void putArm(Side& side, const Arm& arm, const Joint& eye) {
    put(side.arm.object, "set_position", eye.at + feel::turn(eye.turn, arm.shoulder));
    put(side.arm.object, "set_rotation", feel::unit(eye.turn * arm.upper));
    put(side.fore.object, "set_rotation", feel::unit(eye.turn * arm.fore));
    put(side.hand.object, "set_rotation", feel::unit(eye.turn * arm.hand));
}

static void curl(Side& side, const Q (&rest)[6], const Q (&busy)[6], float amount) {
    for (int i = 0; i < 6; i++)
        if (il::alive(side.fingers[i].object)) put(side.fingers[i].object, "set_localRotation", feel::mix(rest[i], busy[i], amount));
}

static void pose(const Fit& fit, const Result& r, Object* gun) {
    Joint eye = jointOf(arms.eye.object);
    put(gun, "set_localPosition", r.gunInHand.at * (1 / arms.handScale));
    put(gun, "set_localRotation", r.gunInHand.turn);
    V middle = (vec(arms.right.arm.object, "get_position") + vec(arms.left.arm.object, "get_position")) * 0.5f;
    V target = eye.at + feel::turn(eye.turn, (r.right.shoulder + r.left.shoulder) * 0.5f);
    put(arms.avatar.object, "set_position", vec(arms.avatar.object, "get_position") + target - middle);
    putArm(arms.right, r.right, eye), putArm(arms.left, r.left, eye);
    const Grip& grip = grips[fit.hold.style];
    curl(arms.right, grip.rightFingers, grips[PistolGrip].rightFingers, r.rightOff);
    curl(arms.left, (fit.hold.under ? grips[Wrist] : grip).leftFingers, grips[Wrist].leftFingers, r.leftOff);
    arms.placed = true;
}

static void applyGun() {
    Wish wish = now.wish;
    now.movers.read(wish.clock);
    Result free = solve(now.fit, wish, arms.upper, arms.fore);
    Joint left = now.left.step(free.leftHand, now.dt), right = now.right.step(free.rightHand, now.dt);
    now.elbows.dt = now.dt, now.dt = 0;
    Result r = solve(now.fit, wish, arms.upper, arms.fore, &left, &right, &now.elbows);
    pose(now.fit, r, now.gun.object);
    now.movers.apply(r.parts, now.fit.hold, wish.clock);
    now.placed = true;
}

static void onLateUpdate(Object* self, Method* method) {
    original(self, method);
    bool going = old.active && old.stepped;
    if (!going && (!now.ready || !now.wanted)) return;
    if (!armsAlive()) return leaveNow(), drop();
    if (going) {
        if (!il::alive(old.copy.root.object)) return leaveNow();
        old.elbows.dt = 0;
        pose(old.fit, solve(old.fit, old.wish, arms.upper, arms.fore, nullptr, nullptr, &old.elbows), old.copy.root.object);
        quiet = 0;
        return;
    }
    if (!gunAlive()) return drop();
    applyGun();
    static bool told;
    if (!told) told = true, logf("gunpose: hands follow the gun");
    quiet = 0;
}

static void onUnequip(Object* self, Method* method) {
    if (now.ready && now.placed && !now.hidden && quiet < 5 && gunAlive() && armsAlive() && transformOf(self) == now.gun.object) {
        leaveNow();
        now.movers.apply({}, now.fit.hold, {});
        old.active = old.copy.make(arms.right.hand.object, now.gun.object);
        old.fit = now.fit, old.wish = now.wish, old.elbows = now.elbows;
        Clock was = now.wish.clock;
        old.wish.clock = {}, old.wish.clock.holster = 0;
        old.wish.clock.inspect = was.inspect, old.wish.clock.look = was.look, old.wish.clock.calm = was.calm;
        old.wish.reload = 0;
        static bool told;
        if (!told) told = true, logf("gunpose: holster copy %s", old.active ? "ok" : "failed, guns vanish at once as before");
    }
    originalUnequip(self, method);
}

void install(Object* avatar) {
    static bool tried;
    if (tried || !il::alive(avatar)) return;
    tried = true;
    original = (UpdateFn)il::swapMethod(il::method(il::classOf(avatar), "LateUpdate", 0), (void*)onLateUpdate);
    logf("gunpose: arm hook %s", original ? "ok" : "failed, guns keep the game's own pose");
    if (!original) return;
    Method* unequip = il::method(il::cls("ScheduleOne.Equipping", "Equippable_RangedWeapon"), "Unequip", 0);
    bool ok = il::detour(il::code(unequip), (void*)onUnequip, (void**)&originalUnequip);
    logf("gunpose: holster hook %s", ok ? "ok" : "failed, no holster motion");
}

static void hide(bool hidden) {
    if (now.hidden == hidden || !gunAlive()) return;
    put(now.gun.object, "set_localScale", hidden ? now.size * 0.001f : now.size);
    now.hidden = hidden;
}

bool take(Object* avatar, Object* camera, Object* gun, const About& about) {
    drop();
    install(avatar);
    if (!original || !takeArms(avatar, camera)) {
        logf("gunpose: %s keeps the game's pose, %s", about.id.c_str(), original ? "hands or fingers not found" : "no hook");
        return false;
    }
    now.gun.set(gun);
    now.native = il::nativePtr(gun);
    now.given = {vec(gun, "get_localPosition"), quat(gun, "get_localRotation")};
    now.size = vec(gun, "get_localScale");
    float top = 0, rear = 0;
    std::string bare = attach::gunOf(about.id);
    if (!holdOf(bare.c_str())) {
        extents(gun, top, rear);
        Object* muzzle = about.sightUp > 0 ? named(gun, "MuzzlePoint", 5) : nullptr;
        if (muzzle) top = vec(muzzle, "get_localPosition").y + about.sightUp;
        logf("gunpose: %s has no table row, held by its shape, sight %.4f, rear %.4f", about.id.c_str(), top, rear);
    }
    now.fit = fitOf(attach::holdFor(about.id, holdFor(bare.c_str(), about.shape, top, rear)));
    now.movers.find(gun);
    now.ready = true;
    quiet = 0;
    logf("gunpose: %s held as %s, arm %.4f and %.4f, hand scale %.1f", about.id.c_str(), now.fit.hold.id, arms.upper, arms.fore, arms.handScale);
    return true;
}

const Hold* holding() { return now.ready ? &now.fit.hold : nullptr; }

void want(const Wish& wish, float dt) {
    if (!now.ready) return;
    now.wish = wish;
    now.dt += dt;
    now.wanted = true;
    static bool told;
    if (++quiet == 60 && !told) told = true, logf("gunpose: arm hook never ran, guns keep the game's own pose");
}

bool showing() { return now.ready && now.placed && quiet < 5; }

void drop() {
    if (now.ready && gunAlive()) {
        hide(false);
        if (now.placed) {
            put(now.gun.object, "set_localPosition", now.given.at);
            put(now.gun.object, "set_localRotation", now.given.turn);
            now.movers.apply({}, now.fit.hold, {});
        }
    }
    now.gun.set(nullptr);
    now.movers.forget();
    now = {};
    if (!old.active) letGo();
}

bool leaving() { return old.active; }

static void showArms(bool visible) {
    if (old.shown == visible || !il::alive(arms.holder.object)) return;
    il::call(arms.holder.object, "SetVisibility", {&visible});
    old.shown = visible;
}

void leaveStep(Object* avatar, float dt, bool free, bool gunNext, bool otherNext) {
    if (!old.active) return;
    bool same = il::alive(avatar) && arms.holder.object == avatar && armsAlive();
    if (!same || !free || otherNext) {
        if (gunNext || otherNext) old.shown = false;
        return leaveNow();
    }
    if (gunNext) old.shown = false;
    else showArms(true);
    hide(gunNext);
    if (old.stepped) old.wish.clock.holster += dt;
    old.stepped = true;
    Clock& clock = old.wish.clock;
    clock.calm = std::max(clock.calm - dt / 0.12f, 0.f);
    if (clock.calm <= 0) clock.inspect = -1;
    if (old.wish.clock.holster >= holsterTime(old.fit.hold)) return leaveNow();
    old.elbows.dt = dt;
    if (il::alive(old.copy.root.object)) pose(old.fit, solve(old.fit, old.wish, arms.upper, arms.fore, nullptr, nullptr, &old.elbows), old.copy.root.object);
}

void leaveNow() {
    bool was = old.active;
    if (was) showArms(false);
    old.copy.destroy();
    old = {};
    hide(false);
    if (was && !now.ready) letGo();
}
}
