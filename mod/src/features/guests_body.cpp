#include "guests.hpp"
#include <algorithm>
#include <cmath>

namespace guests {
using use::Q;
using use::V;

static V v(Vec3 a) { return {a.x, a.y, a.z}; }

static V spotOf(Object* t) {
    static auto quick = (void (*)(Object*, V*))il::engine("UnityEngine.Transform::get_position_Injected");
    V out;
    if (!quick) return v(il::value(il::call(t, "get_position"), Vec3{}));
    quick(t, &out);
    return out;
}
static void spotTo(Object* t, V at) {
    static auto quick = (void (*)(Object*, V*))il::engine("UnityEngine.Transform::set_position_Injected");
    quick ? quick(t, &at) : void(il::call(t, "set_position", {&at}));
}
static Q turnOf(Object* t) {
    static auto quick = (void (*)(Object*, Q*))il::engine("UnityEngine.Transform::get_rotation_Injected");
    Q out;
    if (!quick) return il::value(il::call(t, "get_rotation"), Q{});
    quick(t, &out);
    return out;
}
static void turnTo(Object* t, Q q) {
    static auto quick = (void (*)(Object*, Q*))il::engine("UnityEngine.Transform::set_rotation_Injected");
    quick ? quick(t, &q) : void(il::call(t, "set_rotation", {&q}));
}
Vec3 placeOf(Object* t) {
    V at = spotOf(t);
    return {at.x, at.y, at.z};
}

static Object* part(Object* o, const char* getter) {
    Object* found = il::alive(o) ? il::call(o, getter) : nullptr;
    return il::alive(found) ? found : nullptr;
}

bool Rig::take(Object* body) {
    forget();
    Object *look = part(body, "get_Avatar"), *movement = part(body, "get_Movement"), *legs = movement ? il::get<Object*>(movement, "_agent", nullptr) : nullptr;
    npc.set(body), avatar.set(look), root.set(part(body, "get_transform")), agent.set(il::alive(legs) ? legs : nullptr);
    Object* hips = look ? il::get<Object*>(look, "HipBone", nullptr) : nullptr;
    whole = il::alive(hips) && root.object;
    if (whole) bone[0].set(hips);
    for (int i = 1; i < count && whole; i++) {
        Object* t = il::call(bone[moves::boneParents[i]].object, "Find", {il::str(std::string("mixamorig:") + moves::boneNames[i])});
        whole = il::alive(t);
        if (whole) bone[i].set(t);
    }
    static bool told;
    if (!told) told = true, logf("guests: bones %s, moving %s", whole ? "ok" : "failed", agent.object ? "ok" : "failed");
    return root.object != nullptr;
}

void Rig::forget() {
    for (auto* h : {&npc, &avatar, &root, &agent}) h->set(nullptr);
    for (auto& b : bone) b.set(nullptr);
    shown = {}, weight = looked = 0, sole = moves::sizes.sole, whole = held = false;
}

bool Rig::measured(float dt) {
    if (looked > 0.5f || !whole) return true;
    looked += dt;
    if (!il::alive(bone[moves::LeftFoot].object) || !il::alive(bone[moves::RightFoot].object)) return false;
    float low = std::min(spotOf(bone[moves::LeftFoot].object).y, spotOf(bone[moves::RightFoot].object).y) - spotOf(root.object).y;
    if (low > 0.05f && low < 0.16f) sole = use::mix(sole, low, 1 - std::exp(-dt * 10));
    return false;
}

void Rig::hold(bool on) {
    static auto place = (void (*)(Object*, bool))il::engine("UnityEngine.AI.NavMeshAgent::set_updatePosition");
    static auto turn = (void (*)(Object*, bool))il::engine("UnityEngine.AI.NavMeshAgent::set_updateRotation");
    if (held == on || !il::alive(agent.object) || !place || !turn) return;
    held = on;
    if (!on && il::alive(root.object)) {
        Vec3 at = placeOf(root.object);
        il::call(agent.object, "set_nextPosition", {&at});
    }
    place(agent.object, !on), turn(agent.object, !on);
}

void Rig::stand(Vec3 at, float yaw, float dt) {
    if (!il::alive(root.object)) return;
    V now = spotOf(root.object), to = v(at);
    float part = 1 - std::exp(-dt * 7), off = std::hypot(now.x - to.x, now.z - to.z);
    if (off > 0.004f || std::fabs(now.y - to.y) > 0.02f) spotTo(root.object, off > 1.2f || off < 0.01f ? to : use::mix(now, to, part));
    Q was = turnOf(root.object), want = use::around({0, 1, 0}, yaw);
    if (std::fabs(use::dot(was, want)) < 0.99999f) turnTo(root.object, use::mix(was, want, part));
}

void Rig::wear(const Stance& want, bool on, float dt) {
    if (!whole) return;
    for (auto& b : bone)
        if (!il::alive(b.object)) return void(whole = false);
    if (weight <= 0) shown = want;
    weight = std::clamp(weight + (on ? dt : -dt) / 0.35f, 0.f, 1.f);
    toward(shown, want, 1 - std::exp(-dt * 16));
    if (weight <= 0) return;
    moves::Body b = moves::build(shown.figure);
    V at = spotOf(root.object), ahead = use::turn(turnOf(root.object), {0, 0, 1});
    ahead.y = 0;
    Q facing = use::yz({0, 1, 0}, use::unit(ahead, {0, 0, 1})), now[count];
    float amount = use::smooth(weight), neck = use::clamp01(shown.neck) * amount;
    b.share[moves::Neck] = b.share[moves::Head] = shown.neck;
    if (amount * std::max({b.share[moves::Hips], b.share[moves::Spine], b.share[moves::LeftArm], b.share[moves::RightArm], neck}) < 0.004f) return;
    for (int i = 0; i < count; i++) now[i] = turnOf(bone[i].object);
    V hips = spotOf(bone[0].object);
    spotTo(bone[0].object, use::mix(hips, at + use::turn(facing, b.hips), b.share[moves::Hips] * amount));
    for (int i = 0; i < count; i++) turnTo(bone[i].object, use::mix(now[i], facing * b.turn[i], use::clamp01(b.share[i] * amount)));
}

void Rig::swing(const Stagger& s) {
    if (!whole || std::fabs(s.roll) + std::fabs(s.pitch) < 0.1f) return;
    for (auto i : {moves::Spine, moves::Spine1, moves::Spine2, moves::Neck, moves::Head})
        if (!il::alive(bone[i].object)) return void(whole = false);
    Q facing = turnOf(root.object);
    V side = use::turn(facing, {1, 0, 0}), ahead = use::turn(facing, {0, 0, 1});
    for (auto i : {moves::Spine, moves::Spine1, moves::Spine2}) turnTo(bone[i].object, use::around(side, s.pitch / 3) * use::around(ahead, s.roll / 3) * turnOf(bone[i].object));
    turnTo(bone[moves::Head].object, use::around(ahead, s.head) * turnOf(bone[moves::Head].object));
}

static void holdItem(Object* npc, const char* what) { il::call(npc, "SetEquippable_Networked_Return", {nullptr, il::str(what)}); }

void express(const Rig& rig, Face& shown, const Face& want) {
    if (!il::alive(rig.npc.object) || !il::alive(rig.avatar.object)) return;
    if (shown.glass != want.glass || shown.joint != want.joint) {
        holdItem(rig.npc.object, want.joint ? "Avatar/Equippables/Joint" : want.glass ? "Avatar/Equippables/Beer" : "");
        shown.glass = want.glass, shown.joint = want.joint;
    }
    if (shown.feeling != want.feeling) {
        Object* face = il::get<Object*>(rig.avatar.object, "EmotionManager", nullptr);
        if (il::alive(face)) {
            float always = 0;
            int first = 5;
            il::call(face, "RemoveEmotionOverride", {il::str("leet_guest")});
            if (!want.feeling.empty()) il::call(face, "AddEmotionOverride", {il::str(want.feeling), il::str("leet_guest"), &always, &first});
        }
        shown.feeling = want.feeling;
    }
    if (shown.eyes == want.eyes) return;
    shown.eyes = want.eyes;
    Object* eyes = il::get<Object*>(rig.avatar.object, "Eyes", nullptr);
    if (!il::alive(eyes)) return;
    if (!want.eyes) return void(il::call(eyes, "ResetEyeballColor")), void(il::call(eyes, "ResetPupilDilation"));
    float wide = want.eyes == 1 ? 0.35f : want.eyes == 2 ? 0.95f : 0.85f, shine = 0.115f;
    float red[4] = {1, 0.72f, 0.7f, 1};
    bool keep = false;
    il::call(eyes, "SetPupilDilation", {&wide, &keep}, "Single");
    if (want.eyes == 1) il::call(eyes, "SetEyeballColor", {red, &shine, &keep}, "Color");
}

void voice(Object* npc, Sound sound) {
    static constexpr int lines[] = {9, 10, 7, 18, 11, 3};
    int line = lines[(int)sound];
    bool everyone = true;
    if (il::alive(npc)) il::call(npc, "PlayVO", {&line, &everyone}, "EVOLineType");
}

void aware(Object* npc, bool on) {
    Object* senses = part(npc, "get_Awareness");
    if (senses) il::call(senses, "SetAwarenessActive", {&on});
}

float healthOf(Object* npc) {
    Object* health = part(npc, "get_Health");
    return health ? il::value(il::call(health, "get_Health"), 0.f) : 0;
}
}
