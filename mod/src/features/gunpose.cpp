#include "gunpose.hpp"
#include "il2cpp.hpp"

namespace gunpose {
static const char* fingerNames[6] = {"Thumb1", "Thumb1/%Thumb2", "Thumb1/%Thumb2/%Thumb3", "Index1", "Index1/%Index2", "Index1/%Index2/%Index3"};

struct Side { il::Held arm, fore, hand, fingers[6]; V armRest; };
struct Pawn {
    il::Held avatar, eye, gun;
    void* native = nullptr;
    Side right, left;
    Fit fit;
    Wish wish;
    Joint given;
    V avatarRest;
    float handScale = 25, upper = 0.0629f, fore = 0.0649f;
    bool ready = false, wanted = false, placed = false;
};
static Pawn now;
static int quiet;

using UpdateFn = void (*)(Object*, Method*);
static UpdateFn original;

static V vec(Object* t, const char* getter) { return il::value(il::call(t, getter), V{}); }
static Q quat(Object* t, const char* getter) { return il::value(il::call(t, getter), Q{}); }
static Joint jointOf(Object* t) { return {vec(t, "get_position"), quat(t, "get_rotation")}; }
static void put(Object* t, const char* setter, V v) { il::call(t, setter, {&v}); }
static void put(Object* t, const char* setter, Q q) { il::call(t, setter, {&q}); }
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

static bool aliveAll() {
    if (!il::alive(now.avatar.object) || !il::alive(now.eye.object) || !il::alive(now.gun.object) || il::nativePtr(now.gun.object) != now.native) return false;
    for (Side* s : {&now.right, &now.left})
        if (!il::alive(s->arm.object) || !il::alive(s->hand.object)) return false;
    return true;
}

static Joint gameLeft() {
    Joint hand = jointOf(now.right.hand.object);
    Joint gun = hand * Joint{now.given.at * now.handScale, now.given.turn};
    return inverse(gun) * jointOf(now.left.hand.object);
}

static void putArm(Side& side, const Arm& arm, const Joint& eye) {
    put(side.arm.object, "set_position", eye.at + feel::turn(eye.turn, arm.shoulder));
    put(side.arm.object, "set_rotation", feel::unit(eye.turn * arm.upper));
    put(side.fore.object, "set_rotation", feel::unit(eye.turn * arm.fore));
    put(side.hand.object, "set_rotation", feel::unit(eye.turn * arm.hand));
}

static void curl(Side& side, const Q (&turns)[6], float loose) {
    for (int i = 0; i < 6; i++) {
        Object* finger = side.fingers[i].object;
        put(finger, "set_localRotation", loose > 0.01f ? feel::mix(turns[i], quat(finger, "get_localRotation"), loose) : turns[i]);
    }
}

static void apply() {
    Wish wish = now.wish;
    wish.useGameLeft = wish.gameLeft > 0.01f;
    if (wish.useGameLeft) {
        put(now.right.arm.object, "set_localPosition", now.right.armRest);
        put(now.left.arm.object, "set_localPosition", now.left.armRest);
        wish.gameHand = gameLeft();
    }
    Joint eye = jointOf(now.eye.object);
    Result r = solve(now.fit, wish, now.upper, now.fore);
    if (!now.placed) {
        put(now.gun.object, "set_localPosition", r.gunInHand.at * (1 / now.handScale));
        put(now.gun.object, "set_localRotation", r.gunInHand.turn);
        now.placed = true;
    }
    V middle = (vec(now.right.arm.object, "get_position") + vec(now.left.arm.object, "get_position")) * 0.5f;
    V target = eye.at + feel::turn(eye.turn, (r.right.shoulder + r.left.shoulder) * 0.5f);
    put(now.avatar.object, "set_position", vec(now.avatar.object, "get_position") + target - middle);
    putArm(now.right, r.right, eye);
    putArm(now.left, r.left, eye);
    const Grip& grip = grips[now.fit.hold.style];
    curl(now.right, grip.rightFingers, 0);
    curl(now.left, (now.fit.hold.under ? grips[Wrist] : grip).leftFingers, wish.useGameLeft ? wish.gameLeft : 0);
}

static void onLateUpdate(Object* self, Method* method) {
    original(self, method);
    if (!now.ready || !now.wanted) return;
    if (!aliveAll()) return drop();
    apply();
    static bool told;
    if (!told) told = true, logf("gunpose: hands follow the gun");
    quiet = 0;
}

void install(Object* avatar) {
    static bool tried;
    if (tried || !il::alive(avatar)) return;
    tried = true;
    original = (UpdateFn)il::swapMethod(il::method(il::classOf(avatar), "LateUpdate", 0), (void*)onLateUpdate);
    logf("gunpose: arm hook %s", original ? "ok" : "failed, guns keep the game's own pose");
}

bool take(Object* avatar, Object* camera, Object* gun, const std::string& id, bool longGun) {
    drop();
    install(avatar);
    Object* hand = il::get<Object*>(avatar, "RightHandContainer", nullptr);
    Object* chest = parentOf(parentOf(parentOf(parentOf(hand))));
    Object* other = find(chest, "mixamorig:LeftShoulder/mixamorig:LeftArm/mixamorig:LeftForeArm/mixamorig:LeftHand");
    bool found = original && takeSide(now.right, hand, "mixamorig:Right") && takeSide(now.left, other, "mixamorig:Left");
    if (!found) {
        logf("gunpose: %s keeps the game's pose, %s", id.c_str(), !original ? "no hook" : !il::alive(other) ? "left hand not found" : "fingers not found");
        drop();
        return false;
    }
    now.avatar.set(il::call(avatar, "get_transform")), now.eye.set(camera), now.gun.set(gun);
    now.native = il::nativePtr(gun);
    now.avatarRest = vec(now.avatar.object, "get_localPosition");
    now.given = {vec(gun, "get_localPosition"), quat(gun, "get_localRotation")};
    float scale = vec(hand, "get_lossyScale").x;
    if (scale > 1) now.handScale = scale;
    float upper = feel::size(vec(now.right.fore.object, "get_position") - vec(now.right.arm.object, "get_position"));
    float fore = feel::size(vec(now.right.hand.object, "get_position") - vec(now.right.fore.object, "get_position"));
    if (upper > 0.03f && upper < 0.12f && fore > 0.03f && fore < 0.12f) now.upper = upper, now.fore = fore;
    now.fit = fitOf(*holdOf(id.c_str(), longGun));
    now.ready = true;
    quiet = 0;
    logf("gunpose: %s held as %s, arm %.4f and %.4f, hand scale %.1f", id.c_str(), now.fit.hold.id, now.upper, now.fore, now.handScale);
    return true;
}

const Hold* holding() { return now.ready ? &now.fit.hold : nullptr; }

void want(const Wish& wish) {
    if (!now.ready) return;
    now.wish = wish;
    now.wanted = true;
    static bool told;
    if (++quiet == 60 && !told) told = true, logf("gunpose: arm hook never ran, guns keep the game's own pose");
}

bool showing() { return now.ready && now.placed && quiet < 5; }

void drop() {
    if (now.placed && il::alive(now.gun.object) && il::nativePtr(now.gun.object) == now.native) {
        put(now.gun.object, "set_localPosition", now.given.at);
        put(now.gun.object, "set_localRotation", now.given.turn);
    }
    for (Side* s : {&now.right, &now.left}) {
        if (now.placed && il::alive(s->arm.object)) put(s->arm.object, "set_localPosition", s->armRest);
        for (auto* h : {&s->arm, &s->fore, &s->hand}) h->set(nullptr);
        for (auto& finger : s->fingers) finger.set(nullptr);
    }
    if (now.placed && il::alive(now.avatar.object)) put(now.avatar.object, "set_localPosition", now.avatarRest);
    now.avatar.set(nullptr), now.eye.set(nullptr), now.gun.set(nullptr);
    now = {};
}
}
