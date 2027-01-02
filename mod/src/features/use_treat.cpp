#include "use_treat.hpp"

namespace use::treat {
using substances::Way;

struct Fore { V elbow, wrist, along; };

static const std::pair<const char*, Model> looks[] = {{"leet_bandage", Roll}, {"leet_splint", Slats}, {"leet_painkillers", PillBottle}, {"leet_first_aid_kit", KitBox}, {"leet_naloxone", Injector}};

bool plain(const std::string& item) {
    for (auto& [id, model] : looks)
        if (item == id) return true;
    return false;
}

bool lookFor(const substances::Dose& d, Look& look) {
    for (auto& [id, model] : looks)
        if (d.item == id) return look = {}, look.way = Way::Swallow, look.model = model, look.full = clamp01(d.amount), look.tint = {0.93f, 0.92f, 0.88f}, true;
    return false;
}

bool shows(Model m) { return m == Roll || m == Slats || m == PillBottle || m == KitBox || m == Injector; }

static bool onArm(const Look& l) { return l.full > 0.75f; }

static constexpr float fetch = 1.0f, shake = 1.25f;

static Look pillOf(Look l) {
    l.way = Way::Swallow, l.model = Pill, l.tint = {0.93f, 0.92f, 0.88f};
    return l;
}

Clip clipFor(const Look& l) {
    switch (l.model) {
    case Roll: return {4.8f, 3.9f, {}, 0};
    case KitBox: return {4.8f + fetch, 3.9f + fetch, {{0.35f, SoundOpen}}, 1};
    case Slats: return {4.9f, 4.0f, {{1.75f, SoundCut}, {2.45f, SoundCut}, {3.15f, SoundCut}}, 3};
    case Injector: return {3.0f, 2.25f, {{0.68f, SoundOpen}, {1.42f, SoundOpen}}, 2, 2.25f, true};
    default: return {3.6f + shake, 2.3f + shake, {}, 0};
    }
}

static Grip rod(Side side, V at, V up, V palm, float curl, float thumb, float thumbIn) {
    up = unit(up), palm = unit(palm - up * dot(palm, up));
    return {at, yz(side == Right ? cross(up, palm) : cross(palm, up), palm), curl, thumb, thumbIn, 0};
}

static Fore foreOf(const Grip& g, V hint) {
    static const Rig rig = standardRig();
    Arm3 arm = solve(rig, Left, g, hint);
    Q upper = rig.shoulder[Left] * arm.part[Arm], fore = upper * arm.part[Part::Fore];
    V elbow = rig.arm[Left] + turn(upper, {0, rig.upper, 0}), along = turn(fore, {0, 1, 0});
    return {elbow, elbow + along * rig.fore, along};
}

static Fore holdOut(float t, float in, float out, Scene& s) {
    float up = ramp(t, 0, in) * (1 - ramp(t, out, out + 0.8f));
    V at = mix(V{-0.05f, -0.15f, 0.04f}, V{0.03f, -0.012f, 0.085f}, up);
    s.shown[Left] = true;
    s.elbow[Left] = {-0.13f, -0.12f, 0.03f};
    Grip& g = s.grip[Left];
    g = {at, yz(V{0.72f, 0.5f, 0.42f}, V{0.2f, -0.6f, 0.4f}), 88, 40, 10, 0};
    return foreOf(g, s.elbow[Left]);
}

static void wind(float t, Fore arm, Scene& s) {
    float turns = ramp(t, 0.9f, 1.15f) * clamp01((t - 0.95f) / 2.35f), angle = turns * 4 * 6.2831853f - 1.2f, near = ramp(t, 0.35f, 0.95f) * (1 - ramp(t, 3.35f, 3.8f));
    V side = unit(cross(arm.along, V{0, 0, 1})), front = unit(cross(side, arm.along));
    if (front.z > 0) front = -front;
    V base = mix(arm.elbow, arm.wrist, 0.54f + 0.36f * turns);
    if (side.x < 0) side = -side;
    V on = base + side * 0.005f + front * 0.0095f;
    V roll = base + side * (0.024f + 0.013f * std::cos(angle)) + front * (0.012f + 0.017f * std::sin(angle));
    V low{0.05f, -0.13f, 0.06f}, at = mix(low, roll, near);
    float press = pulse(t, 3.45f, 3.75f, 4.3f);
    at = mix(at, base + front * 0.016f + side * 0.006f, press);
    s.shown[Right] = true;
    s.elbow[Right] = {0.12f, -0.15f, 0.02f};
    s.grip[Right] = rod(Right, at, mix(arm.along, V{0.1f, 1, 0}, 0.35f), V{-0.85f, 0.1f, 0.35f}, 52, 34, 8);
    if (turns > 0.02f) {
        V start = mix(arm.elbow, arm.wrist, 0.48f);
        s.add(Wrap, {start, yz(arm.along, front)}, V{1, 0.12f + 0.98f * turns, 1});
    }
    if (t > 3.55f) return;
    Place held{at - arm.along * 0.0075f, yz(arm.along, front)};
    s.add(Roll, held, V{1, 1, 1} * (1 - 0.35f * turns));
    V tail = on - at;
    if (near > 0.97f && length(tail) > 0.004f) s.add(Strip, {at, yz(tail, cross(tail, arm.along))}, V{1, length(tail) / viewSize, 1});
}

static void windLow(float t, Scene& s) {
    float up = ramp(t, 0.1f, 0.85f) * (1 - ramp(t, 3.9f, 4.7f)), turns = clamp01((t - 0.95f) / 2.6f), angle = turns * 4 * 6.2831853f;
    V low[2] = {{-0.05f, -0.15f, 0.05f}, {0.05f, -0.15f, 0.05f}};
    V left = mix(low[Left], V{-0.022f, -0.046f + 0.006f * std::sin(angle + 2.4f), 0.092f + 0.004f * std::cos(angle)}, up);
    V right = mix(low[Right], V{0.024f + 0.013f * std::cos(angle), -0.042f + 0.012f * std::sin(angle), 0.092f + 0.006f * std::sin(angle)}, up);
    s.shown[Left] = s.shown[Right] = true;
    s.elbow[Left] = {-0.12f, -0.14f, 0.02f}, s.elbow[Right] = {0.12f, -0.14f, 0.02f};
    s.grip[Left] = rod(Left, left, V{0.25f, 0.8f, 0.4f}, V{0.85f, -0.1f, 0.3f}, 60, 44, 8);
    s.grip[Right] = rod(Right, right, V{-0.25f, 0.8f, 0.4f}, V{-0.85f, -0.1f, 0.3f}, 52, 34, 8);
    V axis = unit(V{0.1f, 0.85f, 0.4f});
    if (t < 3.8f) s.add(Roll, {right - axis * 0.0075f, yz(axis, V{0, 0, -1})}, V{1, 1, 1} * (1 - 0.35f * turns));
    V tail = left - right;
    if (t > 0.7f && t < 3.8f) s.add(Strip, {right, yz(tail, cross(tail, axis))}, V{1, length(tail) / viewSize, 1});
    s.view = {24 * up, 0, 1.2f * std::sin(angle) * up};
}

static void bandage(const Look& l, float t, Scene& s) {
    if (!onArm(l)) return windLow(t, s);
    Fore arm = holdOut(t, 0.8f, 4.0f, s);
    wind(t, arm, s);
    float up = ramp(t, 0.2f, 0.9f) * (1 - ramp(t, 3.9f, 4.7f));
    s.view = {5 * up, -2 * up, 0.7f * std::sin(t * 9) * up * (1 - ramp(t, 3.2f, 3.5f))};
}

static float pulls(float t) { return pulse(t, 1.55f, 1.85f, 2.2f) + pulse(t, 2.25f, 2.55f, 2.9f) + pulse(t, 2.95f, 3.25f, 3.6f); }

static void splintHand(float t, V carry, V strap, V out, V up, V palm, Scene& s) {
    V low{0.05f, -0.14f, 0.06f};
    float leave = ramp(t, 3.75f, 4.5f);
    V at = mix(mix(low, carry, ramp(t, 0.15f, 1.05f)), strap, ramp(t, 1.15f, 1.5f));
    at = mix(at + out * (0.011f * pulls(t)), low, leave);
    s.shown[Right] = true;
    s.elbow[Right] = {0.12f, -0.15f, 0.02f};
    s.grip[Right] = rod(Right, at, up, palm, 56, 40, 8);
}

static void splint(const Look& l, float t, Scene& s) {
    float which = ramp(t, 2.15f, 2.35f) + ramp(t, 2.85f, 3.05f), tight = ramp(t, 1.55f, 3.25f), set = ramp(t, 0.6f, 1.15f), hurt = pulls(t);
    float up = ramp(t, 0.2f, 0.9f) * (1 - ramp(t, 4.0f, 4.8f));
    V along, base;
    if (onArm(l)) {
        Fore arm = holdOut(t, 0.8f, 4.1f, s);
        along = arm.along, base = mix(arm.elbow, arm.wrist, 0.2f);
        s.view = {5 * up + 0.9f * hurt, -2 * up, 1.1f * hurt};
    } else {
        along = unit(V{0.12f, 0.8f, 0.55f}), base = mix(V{-0.02f, -0.19f, 0.06f}, V{-0.004f, -0.074f, 0.082f}, up);
        s.shown[Left] = true;
        s.elbow[Left] = {-0.12f, -0.14f, 0.02f};
        s.grip[Left] = rod(Left, base + along * 0.034f + V{-0.013f, 0, -0.003f}, along, V{0.9f, 0, 0.3f}, 58, 44, 8);
        s.view = {24 * up + 0.9f * hurt, 0, 1.1f * hurt};
    }
    V side = unit(cross(along, V{0, 0, 1})), front = unit(cross(side, along));
    if (front.z > 0) front = -front;
    V from = base + V{0.05f, -0.05f, -0.005f} * (1 - set);
    Place frame{from, yz(along, front)};
    V size{mix(1.12f, 0.84f, tight), 1, mix(1.05f, 0.88f, tight)};
    s.add(Slats, frame, size);
    if (t > 1.2f) s.add(Straps, frame, size);
    V strap = base + along * (0.012f + 0.0195f * which) + front * 0.0155f + side * (side.x > 0 ? 0.004f : -0.004f);
    splintHand(t, from + along * 0.03f + front * 0.014f, strap, unit(front + V{0.8f, 0, 0}), mix(along, V{0, 1, 0}, 0.5f), V{-0.8f, 0, 0.5f}, s);
}

static void pills(const Look& l, float t, Scene& s) {
    if (t > shake) s = use::sceneAt(pillOf(l), t - shake);
    float in = ramp(t, 0, 0.55f), out = ramp(t, shake + 0.1f, shake + 0.75f), tip = ramp(t, 0.4f, 0.7f) * (1 - ramp(t, shake - 0.1f, shake + 0.25f)), rattle = std::sin(t * 34) * pulse(t, 0.65f, 0.85f, 1.15f);
    V low{-0.05f, -0.14f, 0.05f}, at = mix(mix(low, V{-0.006f, -0.018f, 0.074f}, in), low, out) + V{0, 0.0016f * rattle, 0};
    V up = unit(V{0.25f + 1.6f * tip, 1 - 1.35f * tip, 0.1f});
    if (t < shake + 0.8f) {
        s.shown[Left] = true;
        s.elbow[Left] = {-0.12f, -0.14f, 0.02f};
        Grip& g = s.grip[Left] = rod(Left, at, up, V{0.8f, 0, -0.35f}, 50, 26, 6);
        g.wrap = 0.0068f;
        s.add(PillBottle, {at - up * 0.0085f, yz(up, V{0, 0, -1})});
    }
    if (t > shake) return;
    V palm = mix(V{0.05f, -0.14f, 0.05f}, V{0.018f, -0.03f, 0.075f}, in);
    s.shown[Right] = true;
    s.elbow[Right] = {0.12f, -0.15f, 0.02f};
    Scene next = use::sceneAt(pillOf(l), 0.02f);
    s.grip[Right] = {palm, yz(V{-0.75f, 0.25f, 0.6f}, V{0.1f, 1, -0.2f}), 34, 18, 4, 0};
    float turnOver = ramp(t, shake - 0.3f, shake);
    s.grip[Right].at = mix(s.grip[Right].at, next.grip[Right].at, turnOver), s.grip[Right].facing = mix(s.grip[Right].facing, next.grip[Right].facing, turnOver);
    s.view = {4 * in * (1 - turnOver), 0, 0};
}

static void kit(const Look& l, float t, Scene& s) {
    float in = ramp(t, 0, 0.45f), gone = ramp(t, fetch + 0.2f, fetch + 0.9f);
    if (t > fetch) bandage(l, t - fetch, s);
    else {
        V box = V{0.012f, -0.05f, 0.092f}, low{0.05f, -0.15f, 0.05f};
        s.shown[Left] = s.shown[Right] = true;
        s.elbow[Left] = {-0.12f, -0.14f, 0.02f}, s.elbow[Right] = {0.12f, -0.15f, 0.02f};
        float drop = ramp(t, fetch - 0.3f, fetch);
        s.grip[Left] = rod(Left, mix(mix(V{-0.05f, -0.15f, 0.04f}, box + V{-0.032f, -0.002f, 0}, in), V{-0.05f, -0.15f, 0.04f}, drop), V{0, 0.3f, 1}, V{1, 0.2f, 0}, 40, 30, 0);
        s.grip[Right] = rod(Right, mix(mix(low, box + V{0.026f, 0.012f, -0.006f}, in), low, drop), V{0.1f, 0.4f, 1}, V{-1, -0.3f, 0}, 44, 30, 0);
        s.view = {9 * in * (1 - drop), 0, 0};
    }
    V at = mix(mix(V{0, -0.17f, 0.07f}, V{0.012f, -0.055f, 0.092f}, in), V{0.0f, -0.19f, 0.07f}, gone);
    if (gone < 0.98f) s.add(KitBox, {at, around({1, 0, 0}, -38)});
}

static void inject(float t, Scene& s) {
    float in = ramp(t, 0, 0.45f), out = ramp(t, 2.35f, 2.95f), pull = ramp(t, 0.6f, 0.85f), lowering = ramp(t, 0.9f, 1.28f) * (1 - ramp(t, 2.3f, 2.6f)), press = ramp(t, 1.34f, 1.44f) * (1 - ramp(t, 2.25f, 2.4f));
    V low{0.05f, -0.15f, 0.05f}, shown{0.016f, -0.036f, 0.09f}, leg{0.027f, -0.048f, 0.079f};
    V up = unit(mix(V{0.32f, 0.94f, -0.12f}, V{-0.03f, 0.96f, -0.27f}, lowering));
    V at = mix(mix(mix(low, shown, in), leg, lowering), low, out) - up * (0.0042f * press) + V{0.0003f * std::sin(t * 41) + 0.0007f * std::sin(t * 6.1f), 0.0006f * std::sin(t * 4.7f), 0.0004f * std::sin(t * 37)} * press;
    V tip = at - up * 0.0165f;
    s.shown[Left] = s.shown[Right] = true;
    s.elbow[Left] = {-0.18f, -0.132f, 0.042f}, s.elbow[Right] = mix(V{0.173f, -0.104f, 0.034f}, V{0.187f, -0.086f, 0.028f}, lowering);
    s.grip[Right] = rod(Right, at, up, mix(V{-0.61f, 0.11f, -0.78f}, V{-0.7f, -0.21f, -0.68f}, lowering), 104, 58, 14);
    s.grip[Right].wrap = 0.0048f;
    s.add(Injector, {tip, yz(up, V{0, 0, -1})});
    V away = unit(V{-0.8f, -0.5f, 0.1f}), cap = tip - up * (0.012f * ramp(pull, 0, 0.4f)) + away * (0.05f * pull);
    float gone = ramp(t, 0.85f, 1.25f);
    cap = mix(mix(V{-0.05f, -0.15f, 0.05f}, cap, in), V{-0.055f, -0.15f, 0.05f}, gone);
    s.grip[Left] = rod(Left, cap + up * 0.002f, up, V{0.73f, -0.31f, -0.6f}, 90, 52, 12);
    s.grip[Left].wrap = 0.0045f;
    if (gone < 0.98f) s.add(InjectorCap, {pull > 0 ? cap : tip, yz(up, V{0, 0, -1})});
    float jab = pulse(t, 1.34f, 1.44f, 1.85f), ease = ramp(t, 1.75f, 2.25f);
    s.view = {(20 * lowering + 5 * in * (1 - lowering)) * (1 - out) + 0.8f * press - 2.6f * jab - 2 * ease * (1 - out), 0.7f * jab * std::sin(t * 31), 0.6f * press + 1.8f * jab + 0.5f * press * std::sin(t * 5.2f)};
}

Scene sceneAt(const Look& l, float t) {
    Scene s;
    s.mouth = l.mouth + V{0, 0.002f, 0.014f};
    t = std::clamp(t, 0.f, treat::clipFor(l).length);
    switch (l.model) {
    case Roll: bandage(l, t, s); break;
    case Slats: splint(l, t, s); break;
    case KitBox: kit(l, t, s); break;
    case Injector: inject(t, s); break;
    default: pills(l, t, s);
    }
    return s;
}

const char* file(Model m) {
    switch (m) {
    case Roll: return "roll";
    case Wrap: return "wrap";
    case Strip: return "strip";
    case Slats: return "slats";
    case Straps: return "straps";
    case PillBottle: return "pillbottle";
    case KitBox: return "kitbox";
    case Injector: return "injector";
    case InjectorCap: return "injectorcap";
    default: return nullptr;
    }
}

std::vector<Finish> finish(Model m) {
    static const Finish gauze{{0.86f, 0.84f, 0.78f}, 0, 0.08f}, shade{{0.68f, 0.65f, 0.58f}, 0, 0.05f}, white{{0.9f, 0.9f, 0.88f}, 0, 0.4f}, dark{{0.09f, 0.1f, 0.11f}, 0, 0.25f}, steel{{0.72f, 0.73f, 0.75f}, 1, 0.65f};
    switch (m) {
    case Roll:
    case Wrap: return {gauze, shade};
    case Strip: return {gauze};
    case Slats: return {{{0.72f, 0.56f, 0.36f}, 0, 0.22f}, {{0.2f, 0.33f, 0.45f}, 0, 0.1f}};
    case Straps: return {dark, steel};
    case PillBottle: return {{{0.72f, 0.3f, 0.05f}, 0, 0.8f}, white, {{0.2f, 0.42f, 0.5f}, 0, 0.35f}};
    case KitBox: return {{{0.08f, 0.36f, 0.2f}, 0, 0.45f}, white, {{0.05f, 0.05f, 0.055f}, 0, 0.4f}, steel};
    case Injector: return {{{0.84f, 0.85f, 0.84f}, 0, 0.42f}, {{0.1f, 0.32f, 0.42f}, 0, 0.3f}, dark, {{0.55f, 0.66f, 0.68f}, 0, 0.9f}};
    case InjectorCap: return {{{0.78f, 0.2f, 0.08f}, 0, 0.45f}};
    default: return {};
    }
}
}
