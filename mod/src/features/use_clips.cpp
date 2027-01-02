#include "use_clips.hpp"
#include "use_treat.hpp"
#include <vector>

namespace use {
using substances::Kind;
using substances::Way;

struct Key { float t; Grip grip; };
struct Point { float t, v; };

static float slope(float a, float b, float c, float before, float after) {
    float left = (b - a) / std::max(before, 1e-4f), right = (c - b) / std::max(after, 1e-4f);
    return left * right <= 0 ? 0 : 2 * left * right / (left + right);
}

static float curve(const float* v, const float* t, float at) {
    float h = t[2] - t[1], u = clamp01((at - t[1]) / std::max(h, 1e-4f)), u2 = u * u, u3 = u2 * u;
    float in = slope(v[0], v[1], v[2], t[1] - t[0], h), out = slope(v[1], v[2], v[3], h, t[3] - t[2]);
    return (2 * u3 - 3 * u2 + 1) * v[1] + (u3 - 2 * u2 + u) * h * in + (3 * u2 - 2 * u3) * v[2] + (u3 - u2) * h * out;
}

template <class T> static void around4(const std::vector<T>& keys, float t, const T** k) {
    int last = (int)keys.size() - 1, i = 0;
    while (i < last - 1 && t >= keys[i + 1].t) i++;
    for (int j = 0; j < 4; j++) k[j] = &keys[std::clamp(i - 1 + j, 0, last)];
}

static Grip along(const std::vector<Key>& keys, float t) {
    const Key* k[4];
    around4(keys, t, k);
    float times[4];
    for (int j = 0; j < 4; j++) times[j] = k[j]->t;
    auto each = [&](auto get) {
        float v[4];
        for (int j = 0; j < 4; j++) v[j] = get(k[j]->grip);
        return curve(v, times, t);
    };
    Grip g;
    g.at = {each([](const Grip& a) { return a.at.x; }), each([](const Grip& a) { return a.at.y; }), each([](const Grip& a) { return a.at.z; })};
    g.curl = each([](const Grip& a) { return a.curl; });
    g.thumb = each([](const Grip& a) { return a.thumb; });
    g.thumbIn = each([](const Grip& a) { return a.thumbIn; });
    g.wrap = each([](const Grip& a) { return a.wrap; });
    g.facing = mix(k[1]->grip.facing, k[2]->grip.facing, ramp(t, times[1], times[2]));
    return g;
}

static float track(const std::vector<Point>& keys, float t) {
    const Point* k[4];
    around4(keys, t, k);
    float v[4], times[4];
    for (int j = 0; j < 4; j++) v[j] = k[j]->v, times[j] = k[j]->t;
    return curve(v, times, t);
}

static V across(V v, V axis) { return unit(v - axis * dot(v, axis)); }

static Grip rod(Side side, V at, V up, V palm, float curl = 60, float thumb = 50, float thumbIn = 10) {
    up = unit(up), palm = across(palm, up);
    return {at, yz(side == Right ? cross(up, palm) : cross(palm, up), palm), curl, thumb, thumbIn, 0};
}

static Grip around(Side side, V at, V up, V palm, float radius, float curl = 86, float thumb = 60) {
    Grip g = rod(side, at, up, palm, curl, thumb, 0);
    g.wrap = radius;
    return g;
}

static Grip between(V at, V ahead, V fingers) {
    ahead = unit(ahead);
    return {at, yz(across(fingers, ahead), -ahead), 26, 14, 24, -1};
}

V mouthFor(float tangent) { return {0, -std::max(0.0178f, 0.02f * std::clamp(tangent, 0.3f, 1.4f) + 0.0015f), 0.010f}; }

static const V restElbow[2] = {{-0.09f, -0.14f, 0.01f}, {0.11f, -0.14f, 0.01f}};

static Look plain(const substances::Dose& d) {
    Look l;
    l.way = d.way;
    float amount = clamp01(d.amount);
    l.full = amount, l.left = 0;
    return l;
}

static bool names(const std::string& id, const char* word) { return id.find(word) != std::string::npos; }

Look lookFor(const substances::Dose& d) {
    Look l = plain(d);
    if (treat::lookFor(d, l)) return l;
    const std::string& id = d.item;
    switch (d.way) {
    case Way::Joint: l.model = Joint; break;
    case Way::Snort:
        l.model = Powder;
        l.tint = d.kind == Kind::Meth ? V{0.62f, 0.82f, 0.9f} : V{0.95f, 0.95f, 0.93f};
        break;
    case Way::Blotter: l.model = Blotter; break;
    case Way::Swallow: l.model = Pill, l.tint = d.kind == Kind::Mdma ? V{0.85f, 0.45f, 0.62f} : V{0.9f, 0.89f, 0.85f}; break;
    case Way::Eat:
        l.model = d.kind == Kind::Mushroom ? Mushroom : names(id, "brownie") || names(id, "cookie") ? Brownie : Gummy;
        l.tint = {0.8f, 0.14f, 0.16f};
        break;
    case Way::Vape:
        l.model = d.kind == Kind::Dmt ? Vaporiser : Pen;
        l.tint = d.kind == Kind::Dmt ? V{0.86f, 0.5f, 0.16f} : V{0.05f, 0.05f, 0.055f};
        break;
    case Way::Pipe: l.model = GlassPipe, l.tint = {0.68f, 0.86f, 0.93f}; break;
    case Way::Bong: l.model = Bong, l.tint = {0.8f, 0.87f, 0.85f}; break;
    case Way::Shot: l.model = ShotGlass, l.tint = {0.78f, 0.4f, 0.08f}; break;
    default:
        l.model = names(id, "can") ? Can : d.kind == Kind::Beer ? Bottle : d.kind == Kind::Wine ? WineGlass : d.kind == Kind::Spirit ? Liquor : Tumbler;
        l.tint = d.kind == Kind::Wine ? V{0.34f, 0.02f, 0.07f} : d.kind == Kind::Cocktail ? V{0.9f, 0.4f, 0.2f} : V{0.78f, 0.45f, 0.1f};
    }
    return l;
}

static constexpr float prepared = 5.7f;

bool supported(Way way) { return way == Way::Vape || way == Way::Pipe || way == Way::Bong || way == Way::Joint || way == Way::Snort || way == Way::Blotter || way == Way::Swallow || way == Way::Eat || way == Way::Drink || way == Way::Shot; }

Clip clipFor(const Look& l) {
    if (treat::shows(l.model)) return treat::clipFor(l);
    switch (l.way) {
    case Way::Joint: return {7.9f, 4.4f, {{1.05f, SoundLighter}, {1.75f, SoundBurn}}, 2};
    case Way::Snort: return {prepared + (l.style == 1 ? 6.2f : 5.7f), prepared + 3.4f, {{2.6f, SoundCut}, {3.15f, SoundCut}, {3.95f, SoundCut}, {4.55f, SoundCut}, {prepared + 2.05f, SoundSnort}, {prepared + 2.8f, SoundSnort}}, 6, prepared + 0.1f};
    case Way::Blotter: return {3.7f, 2.8f, {}, 0};
    case Way::Swallow: return {3.6f, 2.3f, {}, 0};
    case Way::Eat: return {4.2f, 3.2f, {{1.35f, SoundEat}}, 1};
    case Way::Vape: return l.model == Vaporiser ? Clip{7.4f, 4.7f, {{1.5f, SoundBurn}}, 1} : Clip{5.2f, 3.0f, {{0.95f, SoundBurn}}, 1};
    case Way::Pipe: return {7.4f, 4.5f, {{1.05f, SoundLighter}, {1.9f, SoundBurn}}, 2};
    case Way::Bong: return {8.8f, 4.5f, {{1.05f, SoundLighter}, {1.75f, SoundBurn}, {1.8f, SoundBubble}}, 3};
    case Way::Shot: return {3.8f, 1.9f, {{1.35f, SoundSlurp}}, 1};
    default: return l.model == Can ? Clip{5.6f, 3.9f, {{0.95f, SoundOpen}, {2.1f, SoundSlurp}}, 2} : l.model == Bottle ? Clip{5.6f, 3.9f, {{0.95f, SoundOpen}, {2.1f, SoundSlurp}}, 2} : Clip{4.9f, 3.2f, {{1.4f, SoundSlurp}}, 1};
    }
}

static void lighter(float t, V flameAt, Scene& s, float stay = 0, V swing = {0, 0, 0}) {
    float near = during(t, 0.65f, 1.25f, 2.35f + stay, 3.05f + stay);
    if (t < 0.6f || t > 3.2f + stay) return;
    V up = unit(V{0.36f - 0.6f * (1 - near), 1, -0.4f});
    V reach = up * -0.0208f + V{0.0004f, 0, 0.0016f};
    V base = mix(V{-0.05f, -0.125f, 0.05f}, flameAt + reach, near) + swing * (4 * near * (1 - near));
    Place body{base, yz(up, V{-0.35f, 0, -1})};
    s.shown[Left] = true;
    s.grip[Left] = around(Left, base + up * 0.0065f, up, V{0.45f, 0, -0.85f}, 0.0024f, 100, 34);
    s.add(Lighter, body);
    s.flame = ramp(t, 1.12f, 1.2f) * (1 - ramp(t, 2.3f + stay, 2.38f + stay));
    if (s.flame <= 0.02f) return;
    float flicker = 1 + 0.08f * std::sin(t * 31) + 0.06f * std::sin(t * 47 + 1);
    Place fire = body * Place{{0.0009f, 0.0192f, 0}, {}};
    fire.facing = yz(V{0.05f * std::sin(t * 9), 1, 0.06f * std::sin(t * 13)}, V{0, 0, 1});
    s.add(Flame, fire, V{1, s.flame * flicker, 1});
}

static float cough(float t, float at) { return pulse(t, at, at + 0.07f, at + 0.24f) + 0.7f * pulse(t, at + 0.34f, at + 0.41f, at + 0.6f); }

static void joint(V mouth, float t, Scene& s) {
    V mouthAim{0.06f, 0.2f, 1}, restAim{-0.45f, 0.3f, 0.85f}, low{0.045f, -0.115f, 0.05f}, rest{0.013f, -0.015f, 0.056f};
    V atLips = mouth + unit(mouthAim) * 0.0110f;
    V mouthFingers{-0.62f, 0.78f, 0}, restFingers{-0.6f, 0.75f, 0.3f};
    std::vector<Key> right = {{0, between(low, restAim, restFingers)}, {0.85f, between(atLips, mouthAim, mouthFingers)}, {3.55f, between(atLips, mouthAim, mouthFingers)},
        {4.25f, between(rest, restAim, restFingers)}, {7.0f, between(rest + V{0.001f, 0.001f, 0}, restAim, restFingers)}, {7.9f, between(V{0.045f, -0.14f, 0.095f}, V{-1, 0, 0}, V{0, 0.3f, 1})}};
    float tap = pulse(t, 6.3f, 6.42f, 6.54f) + pulse(t, 6.62f, 6.74f, 6.86f), turned = pulse(t, 5.95f, 6.5f, 7.25f);
    s.shown[Right] = true;
    s.elbow[Right] = {0.075f, -0.2f, 0.085f};
    Grip& g = s.grip[Right];
    g = along(right, t);
    g.facing = g.facing * around(V{0, 1, 0}, turned * 26) * around(V{1, 0, 0}, tap * -9);
    g.at = g.at + V{0.004f, -0.003f, 0.004f} * turned;
    Place stick = Place{g.at, g.facing * around(V{0, 1, 0}, 180)} * Place{{0, 0, -0.0110f}, {}};
    s.add(Joint, stick);
    s.end = stick.at;
    Place end = stick * Place{{0, 0, 0.0198f}, {}};
    s.tip = end.at;
    float lit = ramp(t, 1.5f, 1.9f), draw = pulse(t, 1.7f, 2.3f, 2.65f) + pulse(t, 2.6f, 3.1f, 3.5f);
    s.glow = lit * (0.3f + 0.7f * clamp01(draw));
    if (s.glow > 0.02f) s.add(Ember, end, V{1, 1, 1} * (0.8f + 0.2f * s.glow));
    s.wisp = lit * (1 - 0.6f * clamp01(draw));
    s.exhale = pulse(t, 4.6f, 5.0f, 6.0f);
    lighter(t, (Place{atLips, yz(across(V{0, 1, 0}, unit(mouthAim)), mouthAim)} * Place{{0, 0, 0.0093f}, {}}).at, s);
    float hack = cough(t, 5.7f);
    s.exhale = std::max(s.exhale, 0.7f * hack);
    s.view = {-2.5f * clamp01(draw) - 5 * pulse(t, 4.3f, 5.0f, 5.7f) + 3.2f * hack, 0.8f * hack, 1.2f * hack};
}

static constexpr float realMetre = viewSize, strawLength = 0.0268f;

struct Smoking { float grip, at, back, out, end, thumbIn; V mouthAim; };
static Place smokingHand(const Smoking& w, float t, V mouth, V rest, Scene& s) {
    V restAim{-0.45f, 0.25f, 0.88f}, mouthFingers{-0.62f, 0.78f, 0}, restFingers{-0.6f, 0.75f, 0.3f}, low{0.045f, -0.12f, 0.05f};
    V held = mouth + unit(w.mouthAim) * (w.grip * realMetre);
    std::vector<Key> keys = {{0, between(low, restAim, restFingers)}, {w.at, between(held, w.mouthAim, mouthFingers)}, {w.back, between(held, w.mouthAim, mouthFingers)},
        {w.back + 0.75f, between(rest, restAim, restFingers)}, {w.out, between(rest + V{0.001f, 0.001f, 0}, restAim, restFingers)}, {w.end, between(V{0.045f, -0.14f, 0.095f}, V{-1, 0, 0}, V{0, 0.3f, 1})}};
    s.shown[Right] = true;
    s.elbow[Right] = {0.075f, -0.2f, 0.085f};
    Grip& g = s.grip[Right];
    g = along(keys, t);
    g.thumbIn = w.thumbIn;
    return Place{g.at, g.facing * around(V{0, 1, 0}, 180)} * Place{{0, 0, -w.grip * realMetre}, {}};
}

static void vape(const Look& l, float t, Scene& s) {
    bool slow = l.model == Vaporiser;
    float from = slow ? 1.3f : 0.95f, until = slow ? 3.5f : 2.35f, out = until + (slow ? 1.35f : 0.75f);
    Smoking w = slow ? Smoking{0.088f, 0.95f, 3.55f, 6.4f, 7.4f, 46, {0.05f, -0.02f, 1}} : Smoking{0.06f, 0.8f, 2.4f, 4.3f, 5.2f, 27, {0.06f, 0.04f, 1}};
    Place body = smokingHand(w, t, l.mouth, slow ? V{0.013f, -0.022f, 0.062f} : V{0.012f, -0.019f, 0.058f}, s);
    s.add(l.model, body);
    s.end = body.at;
    float draw = during(t, from, from + 0.25f, until - 0.2f, until);
    s.glow = draw;
    if (slow) {
        float full = during(t, from + 0.1f, from + 1.0f, until - 0.5f, until + 0.35f);
        if (full > 0.03f) s.add(Fog, body * Place{{0, 0, 0.0465f * realMetre}, {}}, V{1.12f, 1.12f, 1.05f} * full);
    } else if (draw > 0.05f) s.add(Led, body * Place{{0, 0, 0.1f * realMetre}, {}}, V{1, 1, 1} * (0.6f + 0.4f * draw));
    s.exhale = during(t, out, out + 0.25f, out + (slow ? 1.2f : 0.8f), out + (slow ? 1.7f : 1.2f));
    s.tip = body.at;
    float sink = slow ? pulse(t, until + 0.6f, until + 1.6f, w.end) : 0;
    s.view = {-2.5f * draw - (slow ? 6.f : 5.f) * pulse(t, out - 0.2f, out + 0.5f, out + 1.3f) + 2 * sink, slow ? 1.4f * sink * std::sin(t * 2.1f) : 0, slow ? 3.2f * sink * std::sin(t * 1.7f) : 0};
}

static void pipe(V mouth, float t, Scene& s) {
    Smoking w{0.040f, 0.85f, 3.55f, 6.4f, 7.4f, 24, {0.05f, 0.06f, 1}};
    Place body = smokingHand(w, t, mouth, {0.013f, -0.018f, 0.056f}, s);
    float hot = during(t, 1.2f, 1.9f, 3.1f, 4.4f), draw = during(t, 1.9f, 2.4f, 3.2f, 3.5f), roll = 9 * std::sin((t - 1.3f) * 3.4f) * during(t, 1.3f, 1.6f, 2.9f, 3.2f);
    body = body * Place{{}, around({0, 0, 1}, roll)};
    s.add(GlassPipe, body);
    s.end = body.at;
    if (hot > 0.03f) s.add(Fog, body * Place{{0, 0, 0.103f * realMetre}, {}}, V{1.4f, 1.4f, 1.4f} * hot);
    s.tip = (body * Place{{0, 0.016f * realMetre, 0.103f * realMetre}, {}}).at;
    s.wisp = 0.7f * during(t, 1.8f, 2.4f, 3.6f, 5.2f);
    s.exhale = during(t, 4.75f, 5.0f, 5.7f, 6.3f);
    s.glow = draw;
    V bulb = mouth + unit(w.mouthAim) * (0.103f * realMetre);
    lighter(t, bulb + V{-0.0004f, -0.0055f, 0}, s, 0.75f);
    float hack = cough(t, 6.0f);
    s.view = {-2 * draw - 5 * pulse(t, 4.5f, 5.1f, 5.9f) + 3 * hack, 0.7f * hack, 1.4f * hack + 1.2f * std::sin(t * 31) * pulse(t, 4.4f, 4.6f, 5.0f)};
}

struct Lean { V base, up, bowl; float held; };
static Lean bongAt(V mouth, float t) {
    constexpr float tall = 0.2690f * realMetre;
    V mouthUp = unit(V{-0.52f, 0.47f, -0.72f}), restUp = unit(V{-0.10f, 0.96f, -0.22f}), below{0.045f, -0.175f, 0.075f};
    V atMouth = mouth - mouthUp * tall, rest{0.012f, -0.082f, 0.105f};
    float in = ramp(t, 0, 0.95f), back = ramp(t, 4.5f, 5.3f), out = ramp(t, 7.7f, 8.7f);
    V base = mix(mix(mix(below, atMouth, in), rest, back), below, out);
    float held = in * (1 - back);
    V up = unit(mix(restUp, mouthUp, held));
    return {base, up, across(mix(V{-0.7f, 0, 1}, V{-0.5f, 1, 0.1f}, held), up), held};
}

static void bubbling(Place body, V tip, float t, float force, Scene& s) {
    if (force < 0.05f) return;
    int i = 0;
    for (Model m : {Bubbles, Froth}) {
        float turns = t * 4.5f + 0.5f * i++, cycle = std::floor(turns), u = turns - cycle;
        V from = (body * Place{tip, {}}).at + V{0, 0.0215f * realMetre * u, 0};
        s.add(m, {from, around({0, 1, 0}, 137.5f * cycle)}, V{1, 1, 1} * ((0.75f + 0.55f * u) * force));
    }
}

static void bongSmoke(Place body, float t, Scene& s) {
    float full = ramp(t, 1.9f, 3.5f), gone = ramp(t, 3.6f, 4.35f), chamber = full * (1 - ramp(t, 3.55f, 4.0f));
    if (chamber > 0.03f) s.add(Fog, body * Place{{0, 0.058f * realMetre, 0}, {}}, V{2.1f, 2.4f, 2.1f} * chamber);
    float low = mix(0.080f, 0.264f, gone), high = mix(0.080f, 0.264f, ramp(t, 2.2f, 3.5f));
    if (high - low > 0.004f) s.add(Column, body * Place{{0, low * realMetre, 0}, {}}, V{1, high - low, 1});
}

static void bong(V mouth, float t, Scene& s) {
    Lean at = bongAt(mouth, t);
    Place body{at.base, yz(at.up, at.bowl)};
    s.shown[Right] = true;
    s.grip[Right] = around(Right, at.base + at.up * (0.196f * realMetre), at.up, mix(V{-1, 0, -0.12f}, V{-0.95f, 0.9f, -0.35f}, at.held), 0.0116f, 70, 30);
    s.elbow[Left] = {-0.125f, -0.1f, -0.05f};
    s.elbow[Right] = mix(V{0.12f, -0.15f, 0}, V{0.055f, -0.19f, -0.01f}, at.held);
    s.add(Bong, body), s.add(Stem, body);
    s.end = at.base + at.up * (0.2690f * realMetre);
    V out = unit(V{0, 1, 1}), bowl = V{0, 0.055f, 0.031f} + out * 0.066f;
    Place rim = body * Place{bowl * realMetre, yz(across({0, 1, 0}, out), out)};
    float draw = during(t, 1.75f, 2.1f, 4.1f, 4.4f), lit = during(t, 1.5f, 1.9f, 4.3f, 6.5f);
    s.glow = lit * (0.3f + 0.7f * draw);
    if (s.glow > 0.02f) s.add(Ember, rim * Place{{0, 0, 0.0008f * realMetre}, {}}, V{1.6f, 1.6f, 0.65f} * (0.8f + 0.2f * s.glow));
    bubbling(body, {0, 0.013f, -0.011f}, t, draw, s);
    bongSmoke(body, t, s);
    float shake = 0.05f * draw;
    s.liquid = {true, Bong, body, 0.36f, unit(V{shake * std::sin(t * 37), 1, shake * std::sin(t * 29 + 1)})};
    s.tip = rim.at;
    s.wisp = lit * (1 - 0.7f * draw);
    s.exhale = during(t, 5.2f, 5.45f, 6.4f, 6.9f);
    lighter(t, rim.at + V{-0.0026f, 0.0006f, 0}, s, 0.75f, {-0.022f, 0.012f, 0.012f});
    float hack = cough(t, 6.7f) + 0.8f * cough(t, 7.35f), sink = pulse(t, 5.6f, 6.6f, 8.6f);
    s.view = {3 * during(t, 0.6f, 1.3f, 4.2f, 4.7f) - 2 * draw - 7 * pulse(t, 4.5f, 5.3f, 6.3f) + 4 * hack, 0.9f * hack + 1.2f * sink * std::sin(t * 1.9f), 1.6f * hack + 2.4f * sink * std::sin(t * 1.5f)};
}

struct Tray { Place place; V normal; };
static Q rolled(float degrees) { return around(V{0, 0, 1}, degrees); }

static void tipBag(const Tray& tray, float t, Scene& s) {
    float in = ramp(t, 0.25f, 0.9f) * (1 - ramp(t, 1.8f, 2.25f)), tip = ramp(t, 0.8f, 1.2f);
    float shake = std::sin(t * 34) * during(t, 1.15f, 1.25f, 1.6f, 1.75f);
    Q roll = around(V{0, 1, 0}, -38) * around(V{1, 0, 0}, -12) * rolled(mix(-52.f, -8.f, tip) + 4 * shake);
    V up = turn(roll, V{0, 1, 0}), palm = turn(roll, V{-1, 0, 0});
    V mouthOfBag = tray.place.at + tray.normal * 0.0105f + V{0.0005f, 0.0006f * shake, 0};
    V at = mix(V{0.05f, -0.13f, 0.05f}, mouthOfBag + up * 0.0125f, in);
    s.shown[Right] = true;
    s.grip[Right] = rod(Right, at, up, palm, 58, 46, 8);
    s.add(Bag, {at - up * 0.0064f, yz(-up, palm)});
    if (tip > 0.9f && t < 1.75f) s.add(Grains, {at - up * 0.0122f, around(V{0, 1, 0}, 77.f * (float)(int)(t * 30))}, V{1, 1 + 0.12f * std::sin(t * 41), 1});
}

struct Blade { V at; float yaw, tilt; };
static Blade bladeAt(float t) {
    float chop = during(t, 2.55f, 2.6f, 3.6f, 3.65f), beat = std::fabs(std::sin((t - 2.6f) * 3.1416f / 0.17f));
    Blade b{{mix(0.0055f, -0.0055f, ramp(t, 2.6f, 3.1f)) + 0.009f * ramp(t, 3.15f, 3.6f), 0.0008f + 0.0032f * beat * chop, 0.0004f}, 38, 0};
    auto go = [&](V to, float yaw, float tilt, float from, float until) {
        float k = ramp(t, from, until), hop = 4 * k * (1 - k);
        b.at = mix(b.at, to, k) + V{0, 0.0045f * hop, 0};
        b.yaw = mix(b.yaw, yaw, k), b.tilt = mix(b.tilt, tilt, k);
    };
    auto drag = [&](float along, float from, float until) { b.at.x += along * ramp(t, from, until); };
    go({-0.0065f, 0.0008f, 0.0042f}, 66, 14, 3.68f, 3.9f), drag(0.0125f, 3.92f, 4.35f);
    go({-0.0065f, 0.0008f, -0.0023f}, 66, 14, 4.36f, 4.55f), drag(0.0125f, 4.56f, 4.95f);
    go({0, 0.0008f, 0.0050f}, 84, 4, 4.96f, 5.12f), go({0, 0.0008f, 0.0043f}, 84, 4, 5.12f, 5.24f);
    go({0, 0.0008f, -0.0016f}, 84, 4, 5.26f, 5.42f), go({0, 0.0008f, -0.0023f}, 84, 4, 5.42f, 5.54f);
    return b;
}

static void useCard(const Tray& tray, float t, Scene& s) {
    Blade b = bladeAt(t);
    float in = ramp(t, 2.15f, 2.6f) * (1 - ramp(t, 5.52f, 6.0f));
    Q facing = tray.place.facing * around(V{0, 1, 0}, -b.yaw) * rolled(-b.tilt);
    V up = turn(facing, V{0, 1, 0}), palm = turn(facing, V{-1, 0, 0});
    V edge = mix(V{0.055f, -0.13f, 0.05f}, (tray.place * Place{b.at, {}}).at, in);
    s.shown[Right] = true;
    s.grip[Right] = rod(Right, edge + up * 0.0125f, up, palm, 58, 46, 8);
    s.add(Card, {edge, yz(up, palm)});
}

static void showPowder(const Tray& tray, float t, const float pulls[2], Scene& s) {
    static constexpr float depth[2] = {0.0035f, -0.0030f};
    static constexpr Model stages[] = {Heap, Heap1, Heap2, Heap3, Heap4};
    static constexpr float begin = 2.6f, beat = 0.17f, flat = 0.0008f;
    float poured = ramp(t, 1.2f, 1.8f), cut = ramp(t, begin, 3.6f), first = ramp(t, 3.92f, 4.35f), second = ramp(t, 4.56f, 4.95f), rest = 1 - 0.45f * first - 0.55f * second;
    int chops = t < begin ? 0 : std::min((int)((t - begin) / beat), 6), stage = std::min(4, (chops * 2 + 1) / 3);
    if (poured > 0.02f) s.add(Dust, tray.place * Place{{0, flat, 0}, {}}, V{mix(0.45f, 1.f, cut) * mix(0.5f, 1.f, poured), 1, mix(0.45f, 1.f, cut) * mix(0.5f, 1.f, poured)});
    if (poured > 0.02f && rest > 0.03f) {
        float wide = (0.35f + 0.65f * poured) * std::sqrt(rest), press = chops > 0 && chops < 6 ? 0.05f * std::exp(-9 * std::fmod(t - begin, beat) / beat) : 0;
        s.add(stages[stage], tray.place * Place{{0, flat, 0.0002f}, {}}, V{wide * (1 + press), poured * mix(0.55f, 1.f, rest) * (1 - 2 * press), wide * (1 + press)});
    }
    if (chops > 0 && chops < 6) {
        float hop = std::fmod(t - begin, beat) / beat;
        V edge = bladeAt(t).at;
        if (hop < 0.9f) s.add(Crumbs, tray.place * Place{{edge.x, flat + 0.0006f, edge.z}, around(V{0, 1, 0}, 77.f * (float)chops)}, V{0.5f + 0.7f * hop, 0.15f + 3.4f * hop * (1 - hop), 0.5f + 0.7f * hop});
    }
    for (int i = 0; i < 2; i++) {
        float made = i ? second : first, left = 1 - pulls[i], neat = i ? ramp(t, 5.42f, 5.54f) : ramp(t, 5.12f, 5.24f);
        if (made < 0.03f || left < 0.02f) continue;
        Place start{{-0.0078f + 0.0155f * pulls[i], flat, depth[i] + 0.0008f * (1 - neat)}, around(V{0, 1, 0}, 5 * (1 - neat))};
        s.add(i ? SecondLine : Powder, tray.place * start, V{made * left, mix(0.72f, 1.08f, neat), mix(1.55f, 1.05f, neat)});
    }
}

static void snort(V mouth, float time, Scene& s) {
    float t = time - prepared;
    float dip = ramp(t, 1.35f, 2.0f) * (1 - ramp(t, 3.4f, 3.95f)), in = ramp(time, 0, 0.7f), out = ramp(t, 4.6f, 5.6f), away = ramp(t, 3.9f, 4.8f), over = ramp(t, 2.55f, 2.85f);
    float pulls[2] = {ramp(t, 2.08f, 2.55f), ramp(t, 2.85f, 3.32f)}, work = during(time, 0.3f, 0.9f, prepared + 0.2f, prepared + 1.2f);
    Q flat = around(V{1, 0, 0}, mix(-34.f, -44.f, dip)) * around(V{0, 1, 0}, 6) * around(V{0, 0, 1}, -5 * (1 - in));
    V nose = mouth + V{0.002f, 0.0015f, 0.003f}, lineAt = nose + unit(V{0.02f, -0.36f, 0.93f}) * strawLength, below{-0.045f, -0.12f, 0.06f};
    float side = mix(0.0035f, -0.0030f, over);
    V at = mix(mix(below, mix(V{-0.004f, -0.034f, 0.078f}, V{-0.002f, -0.030f, 0.072f}, work), in), below, away);
    at = mix(at, lineAt - turn(flat, V{0.0004f, 0.0014f, side}), dip);
    Tray tray{{at, flat}, turn(flat, V{0, 1, 0})};
    s.shown[Left] = t < 4.8f;
    s.grip[Left] = {at + turn(flat, V{-0.0055f, -0.0050f, -0.004f}), yz(turn(flat, V{0.45f, 0, 0.9f}), tray.normal), 14, 20, 0, 0.0004f};
    if (s.shown[Left]) s.add(Mirror, tray.place), showPowder(tray, time, pulls, s);
    float jerk = pulse(t, 3.3f, 3.5f, 4.2f), sniff = pulse(t, 4.3f, 4.4f, 4.55f) + pulse(t, 4.62f, 4.7f, 4.86f);
    s.view = {5 * work + 21 * dip - 9 * jerk - 1.6f * sniff, 3 * dip * (pulls[0] + pulls[1] - 1), -3.5f * jerk + 1.5f * std::sin(t * 38) * pulse(t, 3.4f, 3.55f, 3.9f)};
    s.end = V{0, -1, 0};
    if (time < 2.2f) return tipBag(tray, time, s);
    if (t < 0.3f) return useCard(tray, time, s);
    float gone = 0.0155f * mix(pulls[0], pulls[1], over);
    V foot = (tray.place * Place{{-0.0074f + gone, 0.0014f + 0.0035f * 4 * over * (1 - over), side}, {}}).at, up = unit(nose - foot);
    float down = ramp(t, 0.9f, 1.6f) * (1 - ramp(t, 3.3f, 3.7f)), wipe = pulse(t, 3.8f, 4.3f, 4.95f);
    V low{0.045f, -0.12f, 0.06f};
    V base = mix(mix(low, V{0.018f, -0.034f, 0.078f}, ramp(t, 0.3f, 0.95f)), foot, down);
    base = mix(mix(base, V{0.012f, -0.052f, 0.060f}, wipe * (1 - out)), low, out);
    V lean = unit(mix(V{-0.1f, 0.9f, -0.35f}, up, down));
    s.shown[Right] = true;
    s.grip[Right] = rod(Right, base + lean * mix(0.0162f, 0.0125f, down), lean, V{-0.85f, -0.1f, -0.25f}, 60, 50, 10);
    s.add(Straw, {base, yz(lean, V{1, 0, 0.2f})}, V{1.15f, strawLength / 0.0175f, 1.15f});
    s.end = base + lean * strawLength;
}

static const V clearOfFace{0.012f, -0.004f, 0.02f};

static void placeOnTongue(const Look& l, float t, Scene& s) {
    bool pill = l.model == Pill;
    float shift = pill ? 0.75f : 0;
    float given = pill ? 1.4f : 2.25f, in = ramp(t, 0, 0.75f), show = pill ? 0 : during(t, 0.6f, 1.1f, 1.45f, 1.9f), clear = pulse(t, given + 0.02f, given + 0.5f, given + 1.3f), leave = ramp(t, given + 0.45f, given + 1.2f);
    float up = ramp(t, 1.6f - shift, given - 0.12f);
    V at = mix(mix(V{0.045f, -0.115f, 0.05f}, pill ? V{0.007f, -0.022f, 0.066f} : mix(V{0.007f, -0.016f, 0.054f}, V{0.004f, -0.0055f, 0.041f}, show), in), l.mouth + V{0, 0.0005f, 0.002f}, up);
    s.end = at;
    at = mix(at, V{0.045f, -0.115f, 0.045f}, leave) + clearOfFace * clear;
    V ahead = unit(V{-0.1f + 0.25f * show, 0.22f, 1});
    s.shown[Right] = true;
    s.grip[Right] = between(at, ahead, mix(V{-0.45f, 0.85f, 0}, V{-0.75f, 0.45f, 0}, up * (1 - ramp(t, given, given + 0.4f))));
    s.grip[Right].thumbIn = pill ? 27 : 30;
    if (t < given) s.add(l.model, {at + turn(s.grip[Right].facing, V{0.0006f, pill ? 0.0012f : 0.0030f, 0}), s.grip[Right].facing * around(V{0, 1, 0}, pill ? 20 : 8 + 10 * std::sin(t * 2)) * around(V{1, 0, 0}, pill ? 90 : 0)}, V{1, 1, 1} * (pill ? 1.2f : 1.35f));
    s.elbow[Right] = {0.075f, -0.2f, 0.07f};
    float back = pulse(t, given + 0.1f, given + 0.5f, given + 1.2f), gulp = pulse(t, given + 0.5f, given + 0.62f, given + 0.8f);
    s.view = {2.5f * up * (1 - ramp(t, given, given + 0.3f)) - (pill ? 13.f : 8.f) * back + 2 * gulp, 0, (pill ? 0 : 3.f) * pulse(t, given + 0.4f, given + 0.8f, given + 1.4f)};
}

static void eat(const Look& l, float t, Scene& s) {
    float first = 1.35f, second = 2.55f;
    float bite = pulse(t, 0.85f, first, 1.8f), again = pulse(t, 2.1f, second, 3.1f), in = ramp(t, 0, 0.75f), clear = pulse(t, second, 2.95f, 3.7f), leave = ramp(t, 2.9f, 3.6f);
    float at = t < first ? bite : std::max(t < 1.95f ? bite : 0, t < second ? again : 1.f);
    V hold{0.008f, -0.011f, 0.049f};
    s.elbow[Right] = {0.075f, -0.2f, 0.07f};
    V where = mix(mix(V{0.045f, -0.115f, 0.05f}, hold, in), l.mouth + V{0, 0.0005f, 0.002f}, at);
    s.end = where;
    where = mix(where, V{0.045f, -0.115f, 0.045f}, leave) + clearOfFace * clear;
    float left = t < first ? 1.f : 0.62f;
    s.shown[Right] = true;
    Grip& g = s.grip[Right];
    g = between(where, V{-0.15f, 0.3f, 1}, mix(V{-0.45f, 0.85f, 0}, V{-0.75f, 0.45f, 0}, at * (1 - ramp(t, second, 2.95f))));
    g.thumbIn = l.model == Mushroom ? 26 : l.model == Gummy ? mix(11.f, 19.f, ramp(t, first - 0.1f, first + 0.1f)) : 15;
    Place food{g.at, g.facing};
    if (l.model == Mushroom) food = food * Place{V{-0.0004f, 0.0066f, -0.0004f} * left, around(V{0, 0, 1}, 9)};
    else if (l.model == Gummy) food = food * Place{{-0.0010f, 0.0010f, 0}, around(V{0, 0, 1}, 12)};
    else food = food * Place{{-0.0008f, 0.0052f * left, 0}, around(V{0, 0, 1}, -84)};
    V size = l.model == Brownie ? V{left, 1, 1} : V{1, 1, 1} * (l.model == Mushroom ? 1.f : left + 0.2f);
    if (l.model == Mushroom) size.y = left;
    if (t < second) s.add(l.model, food, size);
    float chew = ramp(t, first + 0.1f, first + 0.3f) * (1 - ramp(t, 3.0f, 3.2f)), swallow = pulse(t, 3.0f, 3.2f, 3.5f);
    float sour = l.model == Mushroom ? pulse(t, 3.2f, 3.45f, 4.1f) : 0;
    s.view = {1.5f * at + chew * 0.8f * std::sin(t * 15) - 3 * swallow, sour * 2.2f * std::sin(t * 17), chew * 0.35f * std::sin(t * 7.5f) + sour * 2};
}

struct Vessel { float lip, hold, radius, rim, tilt; bool sealed; float curl, thumb, thumbIn; };
static Vessel vesselOf(Model m) {
    switch (m) {
    case Bottle: return {0.2285f, 0.074f, 0.0107f, 0.010f, 104, true, 50, 20, 10};
    case Can: return {0.1215f, 0.058f, 0.0113f, 0.0268f, 66, true, 50, 20, 10};
    case WineGlass: return {0.2020f, 0.050f, 0.0010f, 0.030f, 66, false, 108, 58, 0};
    case ShotGlass: return {0.0610f, 0.026f, 0.0102f, 0.024f, 88, false, 70, 30, 20};
    case Liquor: return {0.2570f, 0.085f, 0.0144f, 0.012f, 98, false, 50, 20, 0};
    default: return {0.0890f, 0.043f, 0.0124f, 0.0385f, 74, false, 50, 20, 10};
    }
}

static void opening(Model m, Place body, float t, Scene& s) {
    float near = during(t, 0.25f, 0.78f, 1.12f, 1.68f), off = ramp(t, 0.95f, 1.1f);
    V up = turn(body.facing, V{0, 1, 0});
    if (m == Can) s.add(CanTab, body * Place{{0, 0.0289f, 0.0006f}, around(V{1, 0, 0}, -50 * pulse(t, 0.88f, 1.02f, 1.35f))});
    if (t > 1.7f) return;
    V top = body.at + up * (m == Can ? 0.0300f : 0.0562f);
    V hand = mix(V{-0.045f, -0.115f, 0.05f}, top + V{-0.012f, 0.006f, 0.002f} * ramp(t, 1.05f, 1.3f), near) + V{-0.012f, 0.016f, 0} * (4 * near * (1 - near));
    s.shown[Left] = true;
    float twist = -46 * pulse(t, 0.8f, 1.0f, 1.3f);
    s.grip[Left] = m == Can ? rod(Left, hand, V{0.78f, -0.13f, -0.61f}, V{0.25f, -0.83f, 0.5f}, 48, 27, -4) : rod(Left, hand, V{0.13f, 0.39f, -0.91f}, V{0.88f, -0.47f, -0.07f}, 52 + 14 * off, 30 + 14 * off, -9);
    if (m == Bottle) s.grip[Left].facing = around(up, twist) * s.grip[Left].facing;
    if (m != Bottle) return;
    Place cap = off < 0.5f ? body * Place{{0, 0.0004f, 0}, {}} : Place{hand - up * 0.0565f, body.facing};
    s.add(BottleCap, cap);
}

struct Held { float in = 1, reach = 0, lift = 0, level = 1, leave = 0; };

static Place holdVessel(const Look& l, const Vessel& v, const Held& h, Scene& s) {
    float dry = l.full > l.left ? clamp01(h.level / std::max(l.full, 0.01f)) : 1;
    float angle = mix(4.f, mix(v.tilt, v.tilt * 0.72f, dry), h.lift) + h.reach * 12;
    V up{0.02f, std::cos(angle * turnsToRadians), -std::sin(angle * turnsToRadians)}, far{0, std::sin(angle * turnsToRadians), std::cos(angle * turnsToRadians)};
    up = unit(up);
    float tall = v.lip * viewSize;
    V carry = V{0.012f, -0.034f - v.hold * viewSize * 0.8f, l.model == Bottle || l.model == Liquor ? 0.088f : 0.08f};
    V below{0.045f, -0.112f - v.hold * viewSize, 0.055f};
    V atMouth = l.mouth - up * tall + far * (v.rim * viewSize);
    V base = mix(mix(mix(below, carry, h.in), atMouth, h.reach), below, h.leave);
    s.end = base + up * tall - far * (v.rim * viewSize);
    Place body{base, yz(up, mix(V{0.15f, 0, -1}, V{0, 0, -1}, h.reach))};
    s.shown[Right] = true;
    s.grip[Right] = around(Right, base + up * (v.hold * viewSize), up, unit(V{-1, 0, -0.12f}), v.radius, v.curl, v.thumb);
    s.grip[Right].thumbIn = v.thumbIn;
    float tucked = l.model == Can || l.model == Tumbler || l.model == ShotGlass ? clamp01(h.reach * 1.6f) * (1 - h.lift) : 0;
    s.elbow[Right] = mix(mix(V{0.13f, -0.1f, -0.09f}, V{0.12f, -0.15f, 0}, h.lift), l.model == ShotGlass ? V{0.06f, -0.12f, -0.13f} : V{0.07f, -0.12f, -0.12f}, tucked);
    s.add(l.model, body);
    if (l.model != Can && h.level > 0.01f) s.liquid = {true, l.model, body, h.level * (l.model == Tumbler ? 0.86f : 0.95f), {0, 1, 0}};
    return body;
}

static void drink(const Look& l, float t, Scene& s) {
    Vessel v = vesselOf(l.model);
    bool shot = l.model == ShotGlass;
    float d = v.sealed ? 0.75f : 0, length = clipFor(l).length;
    float reach = shot ? ramp(t, 0.8f, 1.2f) : ramp(t, 0.8f + d, 1.35f + d), away = shot ? ramp(t, 1.75f, 2.15f) : ramp(t, 2.95f + d, 3.55f + d);
    float lift = shot ? ramp(t, 1.15f, 1.42f) * (1 - ramp(t, 1.65f, 1.95f)) : track({{1.2f + d, 0}, {1.75f + d, 0.8f}, {2.2f + d, 0.88f}, {2.75f + d, 1}, {3.3f + d, 0}}, t);
    float level = shot ? mix(l.full, l.left, ramp(t, 1.3f, 1.62f)) : mix(l.full, l.left, clamp01(0.36f * ramp(t, 1.55f + d, 1.85f + d) + 0.34f * ramp(t, 1.95f + d, 2.25f + d) + 0.3f * ramp(t, 2.35f + d, 2.75f + d)));
    Place body = holdVessel(l, v, {ramp(t, 0, 0.75f), reach * (1 - away), lift, level, ramp(t, length - 0.9f, length)}, s);
    if (v.sealed) opening(l.model, body, t, s);
    float burn = l.model == ShotGlass || l.model == Liquor ? 1.f : 0.25f, end = shot ? 1.9f : 3.2f + d;
    float wince = burn * pulse(t, end - 0.05f, end + 0.2f, end + 1.1f);
    s.view = {-(shot ? 24.f : 11.f) * lift + 4 * wince, wince * 1.6f * std::sin(t * 23), wince * (3 + 1.2f * std::sin(t * 29))};
    if (!shot) s.view.x += -0.8f * lift * std::sin(t * 9);
}

static void wipeMouth(V mouth, float t, float from, Scene& s, float pace = 1) {
    float close = during(t, from, from + 0.3f * pace, from + 0.55f * pace, from + 0.85f * pace), across = ramp(t, from + 0.25f * pace, from + 0.6f * pace);
    if (close <= 0.001f) return;
    V at = mix(V{-0.055f, -0.13f, 0.045f}, mouth + V{mix(0.006f, -0.010f, across), -0.004f, 0.012f}, close);
    s.shown[Left] = true;
    s.elbow[Left] = mix(V{-0.133f, -0.127f, 0.034f}, V{-0.13f, -0.135f, 0}, close);
    V along = unit(mix(V{0.3f, 0.45f, 0.95f}, V{0.88f, 0.42f, 0.1f}, close)), palm = mix(V{0.6f, 0.3f, 0.1f}, V{0, -0.15f, 1}, close);
    s.grip[Left] = {at, yz(along, palm), 34, 16, 0, 0};
}

static void coughInHand(V mouth, float t, int coughs, Scene& s) {
    float last = coughAt(coughs - 1), close = during(t, 0.2f, 0.5f, last + 0.25f, last + 0.6f);
    float jolt = 0;
    for (int i = 0; i < coughs; i++) jolt += pulse(t, coughAt(i) - 0.02f, coughAt(i) + 0.06f, coughAt(i) + 0.32f);
    V at = mix(V{-0.05f, -0.13f, 0.045f}, mouth + V{-0.003f, -0.004f - 0.002f * jolt, 0.015f}, close);
    s.shown[Left] = close > 0.001f;
    s.elbow[Left] = {-0.10f, -0.15f, 0.04f};
    s.grip[Left] = {at, yz(unit(V{0.62f, 0.78f, 0}), V{0, 0.05f, -1}), 98, 52, 0, 0};
    s.view = s.view + V{5.5f * jolt, 0.9f * jolt * std::sin(t * 31), 1.5f * jolt * std::sin(t * 27)};
}

int coughsOf(float burn) { return burn < 0.36f ? 0 : burn < 0.62f ? 1 : burn < 0.9f ? 2 : 3; }

static void headBack(Scene& s, float amount, float aside);
static void shiver(Scene& s, float t, float amount);

static void reaction(V mouth, const Swig& w, int style, Scene& s) {
    float t = w.after;
    if (w.taste == Taste::Beer) {
        if (style == 1) return headBack(s, 0.6f * pulse(t, 0, 0.35f, 1.1f), 14);
        if (style == 2) shiver(s, t, 0.5f * pulse(t, 0, 0.3f, 0.9f));
        wipeMouth(mouth, t, 0.15f, s);
        s.view = s.view + V{-2 * pulse(t, 0, 0.3f, 1.0f), 0, 0};
        return;
    }
    if (w.taste == Taste::Wine) {
        s.view = s.view + V{-3.5f * pulse(t, 0, 0.6f, 1.5f), 1.2f * std::sin(t * 2.4f) * pulse(t, 0, 0.7f, 1.5f), 1.5f * pulse(t, 0.1f, 0.7f, 1.5f)};
        return;
    }
    float wince = std::min(w.burn, 1.2f) * pulse(t, 0, 0.16f, 0.75f);
    s.view = s.view + V{4.5f * wince, 3.2f * wince * std::sin(t * 27), wince * (3 + 2 * std::sin(t * 23))};
    int coughs = coughsOf(w.burn);
    if (coughs) coughInHand(mouth, t, coughs, s);
    float after = coughs ? coughAt(coughs - 1) + 0.6f : 0.45f;
    if (t > after) wipeMouth(mouth, t, after, s);
    if (w.burn <= 0.75f) return;
    float loose = during(t, after - 0.4f, after + 0.1f, after + 0.7f, after + 1.4f) * (w.burn - 0.35f);
    s.view = s.view + V{2.2f * loose * std::sin(t * 3.1f), 4 * loose * std::sin(t * 2.3f + 1), 6.5f * loose * std::sin(t * 2.7f)};
}

Scene swigAt(const Look& look, const Swig& w) {
    Scene s;
    s.elbow[Left] = restElbow[Left], s.elbow[Right] = restElbow[Right];
    s.mouth = look.mouth + V{0, 0.002f, 0.014f};
    float lift = ramp(w.raise, 0.45f, 1) * (0.88f + 0.12f * w.gulp);
    Look l = look;
    l.full = 1, l.left = 0;
    Place body = holdVessel(l, vesselOf(l.model), {ramp(w.taken, 0, 0.35f), ramp(w.raise, 0, 0.8f), lift, w.level, w.leave}, s);
    if (w.sealed) opening(l.model, body, w.taken, s);
    else if (l.model == Can) s.add(CanTab, body * Place{{0, 0.0289f, 0.0006f}, {}});
    float tip = l.model == ShotGlass ? 17.f : 9 + 7 * (1 - w.level);
    s.view = {-tip * lift - 1.2f * w.gulp, 0, 0};
    if (w.after >= 0) reaction(look.mouth, w, look.style, s);
    return s;
}

static void carry(Scene& s, V off, Q spin) {
    V pivot = s.grip[Right].at;
    auto move = [&](V at) { return pivot + off + turn(spin, at - pivot); };
    s.grip[Right].at = pivot + off, s.grip[Right].facing = spin * s.grip[Right].facing;
    for (int i = 0; i < s.count; i++) s.props[i].place = {move(s.props[i].place.at), spin * s.props[i].place.facing};
    if (s.liquid.shown) s.liquid.place = {move(s.liquid.place.at), spin * s.liquid.place.facing};
    s.tip = move(s.tip), s.end = move(s.end);
}

static void turnOver(Scene& s, float amount, float yaw, float roll) { carry(s, V{-0.006f, 0.008f, -0.004f} * amount, around(V{0, 1, 0}, yaw * amount) * around(V{0, 0, 1}, roll * amount)); }

static void headBack(Scene& s, float amount, float aside) { s.view = s.view + V{-9 * amount, aside * amount, 0}; }

static void shiver(Scene& s, float t, float amount) { s.view = s.view + V{1.1f * std::sin(t * 23), 3.6f * std::sin(t * 17), 1.6f * std::sin(t * 29)} * amount; }

static void smoked(const Look& l, const Clip& clip, float t, Scene& s) {
    float out = l.way == Way::Joint ? 4.5f : l.way == Way::Pipe ? 4.6f : l.way == Way::Bong ? 5.1f : l.model == Vaporiser ? 4.7f : 3.0f;
    float idle = during(t, out + 0.2f, out + 0.6f, clip.length - 1.3f, clip.length - 0.85f);
    if (l.style == 1) {
        headBack(s, pulse(t, out - 0.2f, out + 0.6f, out + 1.7f), 0);
        if (l.way != Way::Bong) turnOver(s, idle, 24, 16 * std::sin(t * 2.6f));
        return;
    }
    headBack(s, 0.35f * pulse(t, out - 0.2f, out + 0.5f, out + 1.5f), 34);
    float hack = cough(t, out + 0.9f);
    s.exhale = std::max(s.exhale, 0.65f * hack);
    s.view = s.view + V{3.5f, 1.2f, -1.5f} * hack;
    if (l.way != Way::Bong) carry(s, V{0.012f, -0.016f, 0.004f} * idle + V{0, -0.003f, 0} * hack, around(V{1, 0, 0}, 12 * idle));
}

static void sniffed(const Look& l, float time, Scene& s) {
    float t = time - prepared;
    if (l.style == 1) {
        if (t > 4.8f) {
            wipeMouth(l.mouth + V{0, 0.006f, 0.001f}, t, 4.82f, s, 1.5f);
        }
        headBack(s, pulse(t, 3.5f, 4.1f, 4.9f), 0);
    } else shiver(s, t, pulse(t, 3.45f, 3.8f, 4.9f));
}

static void tasted(const Look& l, const Clip& clip, float t, Scene& s) {
    float done = clip.hit;
    if (l.style == 1) return headBack(s, 0.7f * pulse(t, done - 0.3f, done + 0.2f, done + 0.9f), -10);
    shiver(s, t, 0.7f * pulse(t, done, done + 0.3f, std::min(done + 1.2f, clip.length)));
}

static void drunk(const Look& l, const Clip& clip, float t, Scene& s) {
    bool shot = l.model == ShotGlass, sealed = vesselOf(l.model).sealed;
    float before = sealed ? 1.45f : 0.72f, end = clip.length - 0.9f;
    if (l.style == 1) {
        if (!shot) wipeMouth(l.mouth, t, clip.length - 1.32f, s, 1.5f);
        else headBack(s, 0.8f * pulse(t, 1.1f, 1.5f, 2.1f), 0);
        return;
    }
    if (!sealed) {
        float swirl = pulse(t, 0.3f, before - 0.12f, before + 0.15f), turnOf = t * 15;
        carry(s, V{0.0035f * std::cos(turnOf), 0, 0.0035f * std::sin(turnOf)} * swirl, around(V{0, 0, 1}, 5 * swirl * std::cos(turnOf)));
    }
    shiver(s, t, (shot ? 1.f : 0.3f) * pulse(t, end - 0.6f, end - 0.2f, clip.length));
}

static void flavour(const Look& l, const Clip& clip, float t, Scene& s) {
    switch (l.way) {
    case Way::Joint: case Way::Vape: case Way::Pipe: case Way::Bong: return smoked(l, clip, t, s);
    case Way::Snort: return sniffed(l, t, s);
    case Way::Blotter: case Way::Swallow: case Way::Eat: return tasted(l, clip, t, s);
    default: return drunk(l, clip, t, s);
    }
}

Scene sceneAt(const Look& look, float t) {
    if (treat::shows(look.model)) return treat::sceneAt(look, t);
    Scene s;
    s.elbow[Left] = restElbow[Left], s.elbow[Right] = restElbow[Right];
    s.mouth = look.mouth + V{0, 0.002f, 0.014f};
    Clip clip = clipFor(look);
    t = std::clamp(t, 0.f, clip.length);
    switch (look.way) {
    case Way::Joint: joint(look.mouth, t, s); break;
    case Way::Snort: snort(look.mouth, t, s); break;
    case Way::Vape: vape(look, t, s); break;
    case Way::Pipe: pipe(look.mouth, t, s); break;
    case Way::Bong: bong(look.mouth, t, s); break;
    case Way::Blotter:
    case Way::Swallow: placeOnTongue(look, t, s); break;
    case Way::Eat: eat(look, t, s); break;
    default: drink(look, t, s);
    }
    if (look.style > 0) flavour(look, clip, t, s);
    return s;
}

void lower(Scene& s, float amount) {
    V drop = V{0, -0.13f, -0.01f} * smooth(amount);
    for (int i = 0; i < 2; i++) s.grip[i].at = s.grip[i].at + drop;
    for (int i = 0; i < s.count; i++) s.props[i].place.at = s.props[i].place.at + drop;
    s.liquid.place.at = s.liquid.place.at + drop;
    s.tip = s.tip + drop;
    s.view = s.view * (1 - smooth(amount));
    s.exhale = s.wisp = s.flame = 0;
}
}
