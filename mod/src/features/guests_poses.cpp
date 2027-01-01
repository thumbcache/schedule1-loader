#include "guests_poses.hpp"

namespace guests {
using moves::Figure;
using use::V;

static moves::Q flatFoot(float yaw) {
    moves::Q turn = use::euler({0, yaw, 0});
    return moves::footOn(use::turn(turn, {0, -0.49f, 0.87f}), use::turn(turn, {0, 0.87f, 0.49f}));
}

static Figure standing(float sole) {
    Figure f;
    f.hips = {0, 0.925f + sole, 0}, f.curl = 26;
    for (int i = 0; i < 2; i++) {
        float side = i ? 1.f : -1.f;
        f.hand[i] = {{side * 0.27f, 1.0f, 0.05f}, {side * 0.5f, 1.2f, -0.4f}, moves::handOn({side * 0.08f, -1, 0.12f}, {-side, 0, 0.1f})};
        f.foot[i] = {{side * 0.12f, sole, i ? 0.02f : -0.02f}, {side * 0.2f, 0.6f, 0.6f}, flatFoot(side * 12)};
    }
    f.arms[0] = f.arms[1] = f.trunk = f.legs = 0;
    return f;
}

static void hand(Figure& f, int i, V end, V fingers, V palm, float share, V elbow = {0.5f, 1.05f, -0.2f}) {
    if (!i) elbow.x = -elbow.x;
    f.hand[i].end = use::mix(f.hand[i].end, end, share);
    f.hand[i].bend = use::mix(f.hand[i].bend, elbow, share);
    f.hand[i].facing = use::mix(f.hand[i].facing, moves::handOn(fingers, palm), share);
    f.arms[i] = std::max(f.arms[i], use::smooth(share * 2.5f));
}

static float wave(float t, float speed, float shift) { return std::sin(t * speed + shift) * 0.65f + std::sin(t * speed * 1.83f + shift * 2.1f) * 0.35f; }

static void lean(Figure& f, const Bearing& b, float shift) {
    float back = -(b.wall - 0.15f), slow = std::sin(b.time * (b.doze ? 1.3f : 0.9f) + shift);
    f.hips = {0, b.sole + (b.doze ? 0.81f : 0.84f), back}, f.pelvis = use::euler({b.doze ? 2.f : -3.f, 0, 0});
    f.back = {(b.doze ? 9 : 2) + slow * 0.8f, 0, b.doze ? 3.f : 0.f}, f.look = {b.doze ? 34 + slow * 2 : 5, b.doze ? 9.f : 0.f, b.doze ? 8.f : 0.f};
    f.foot[0].end.z = b.doze ? 0.17f : 0.12f, f.foot[1].end.z = b.doze ? 0.1f : 0.2f;
    hand(f, 0, {-0.25f, f.hips.y + 0.02f, back + 0.06f}, {0.1f, -1, 0.1f}, {1, 0, 0}, 1, {0.55f, 1.2f, -0.35f});
    if (!b.glass || b.doze) hand(f, 1, {0.25f, f.hips.y + 0.02f, back + 0.06f}, {-0.1f, -1, 0.1f}, {-1, 0, 0}, 1, {0.55f, 1.2f, -0.35f});
    f.trunk = f.legs = 1;
}

static void sway(Figure& f, const Bearing& b, float shift) {
    float amount = use::ramp(b.drunk, 0.25f, 0.85f);
    if (amount <= 0) return;
    float aside = wave(b.time, 0.8f, shift), ahead = wave(b.time, 0.62f, shift + 1.7f), still = b.lean ? 0.25f : 1;
    f.hips = f.hips + V{aside * 0.045f, -0.018f, ahead * 0.03f} * (amount * still);
    f.pelvis = use::euler({ahead * 2 * amount, aside * 3 * amount, -aside * 2.5f * amount * still}) * f.pelvis;
    f.back = f.back + V{4 + ahead * 5, aside * 4, aside * 6} * (amount * still);
    f.look = f.look + V{6 + ahead * 6, aside * 9, -aside * 9} * amount;
    f.trunk = std::max(f.trunk, amount), f.legs = std::max(f.legs, amount);
}

static void dazed(Figure& f, const Bearing& b, float shift) {
    float amount = use::ramp(b.high, 0.15f, 0.6f);
    if (amount <= 0 || b.stuff == Stuff::None) return;
    if (b.stuff == Stuff::Mellow) {
        f.back = f.back + V{6 + std::sin(b.time * 0.45f + shift) * 2, 0, std::sin(b.time * 0.33f + shift) * 3} * amount;
        f.look = f.look + V{-5, 0, std::sin(b.time * 0.4f + shift) * 7} * amount;
    } else if (b.stuff == Stuff::Wired) {
        float beat = std::floor(b.time * 0.9f + shift), part = use::smooth((b.time * 0.9f + shift - beat) * 5);
        auto dart = [&](float n) { return std::sin(n * 12.9898f) * 16; };
        f.look = f.look + V{std::sin(b.time * 9) * 0.8f, use::mix(dart(beat - 1), dart(beat), part), 0} * amount;
        f.back = f.back + V{3 + std::sin(b.time * 11) * 0.6f, 0, 0} * amount;
    } else {
        f.look = f.look + V{-3, std::sin(b.time * 0.25f + shift) * 4, 5} * amount;
        f.back = f.back + V{std::sin(b.time * 0.35f + shift) * 2, 0, 0} * amount;
    }
    f.trunk = std::max(f.trunk, amount * 0.8f);
}

static void gesture(Figure& f, const Bearing& b, float& neck) {
    float t = b.actTime, all = lengthOf(b.act), whole = use::during(t, 0, all * 0.25f, all * 0.7f, all);
    int free = b.glass ? 0 : 1;
    float side = free ? 1.f : -1.f, z = f.hips.z;
    switch (b.act) {
    case Act::Bet: {
        float out = use::pulse(t, 0, 0.5f, all);
        hand(f, free, {side * 0.13f, 1.1f, 0.5f}, {0, -0.35f, 0.94f}, {0, -0.94f, -0.35f}, out);
        f.back.x += 17 * out, f.look.x += 8 * out, f.trunk = std::max(f.trunk, out);
        break;
    }
    case Act::Pull: {
        float hold = use::during(t, 0, 0.45f, 1.05f, all), down = use::pulse(t, 0.45f, 0.65f, 0.9f);
        hand(f, free, {side * 0.14f, 1.12f - 0.055f * down, 0.37f}, {0, -0.35f, 0.94f}, {0, -0.94f, -0.35f}, hold);
        f.back = f.back + V{11 + 3 * down, 0, 0} * hold, f.look.x += 4 * hold, f.trunk = std::max(f.trunk, hold);
        break;
    }
    case Act::Tap: {
        float beat = 0.035f * std::fabs(std::sin(use::clamp01((t - 0.25f) / 0.45f) * 6.2832f));
        hand(f, free, {side * 0.14f, 1.1f + beat, 0.4f}, {0, -0.3f, 0.95f}, {0, -0.95f, -0.3f}, whole);
        f.back.x += 6 * whole, f.trunk = std::max(f.trunk, whole);
        break;
    }
    case Act::Cheer: {
        float pump = 0.07f * std::sin(t * 13);
        for (int i = 0; i < 2; i++)
            if (i == free || !b.glass) hand(f, i, {(i ? 0.3f : -0.3f), 1.9f + pump, 0.14f + z}, {0, 0.97f, 0.1f}, {0, -0.1f, 0.97f}, whole, {0.6f, 1.6f, 0.1f});
        f.back.x -= 7 * whole, f.look.x -= 12 * whole, f.trunk = std::max(f.trunk, whole);
        break;
    }
    case Act::ThrowHands: {
        float up = use::pulse(t, 0, 0.35f, all);
        for (int i = 0; i < 2; i++)
            if (i == free || !b.glass) hand(f, i, {(i ? 0.5f : -0.5f), 1.5f, 0.3f + z}, {i ? 0.55f : -0.55f, 0.3f, 0.75f}, {0, 0.93f, -0.35f}, up, {0.42f, 1.0f, -0.05f});
        f.back.x -= 6 * up, f.look = f.look + V{-14, std::sin(t * 7) * 10, 0} * up, f.trunk = std::max(f.trunk, up);
        break;
    }
    case Act::Slam: {
        float hold = use::during(t, 0, 0.3f, 1.15f, all), hits = t < 0.45f ? use::ramp(t, 0.3f, 0.45f) : t < 0.95f ? 1 - use::pulse(t, 0.5f, 0.72f, 0.9f) * 0.8f : 1;
        hand(f, free, {side * 0.17f, 1.42f - 0.38f * hits, 0.36f + 0.06f * hits}, {0, -0.1f, 0.99f}, {-side, 0, 0}, hold, {0.55f, 1.25f, -0.1f});
        f.back.x += (6 + 14 * hits) * hold, f.look.x -= 4 * hold, f.trunk = std::max(f.trunk, hold), f.curl = 85;
        break;
    }
    case Act::ShakeHead:
        f.look = f.look + V{10, std::sin(t * 9) * 20, 0} * whole, neck = std::max(neck, whole);
        break;
    case Act::Sip: {
        float lift = use::during(t, 0, 0.6f, 1.25f, all);
        hand(f, 1, {0.12f, 1.51f, 0.2f + z}, {-0.45f, 0.45f, 0.77f}, {-0.85f, 0, -0.5f}, lift, {0.55f, 1.2f, 0.1f});
        f.look.x += use::mix(0, -13, lift), f.trunk = std::max(f.trunk, lift), f.curl = 70;
        break;
    }
    case Act::Smoke: {
        float lift = use::during(t, 0, 0.6f, 1.5f, 2.1f), out = use::during(t, 1.6f, 2.0f, 2.4f, all);
        hand(f, 1, {0.1f, 1.53f, 0.19f + z}, {-0.6f, 0.62f, 0.5f}, {-0.35f, -0.2f, -0.9f}, lift, {0.5f, 1.2f, 0.1f});
        f.look.x -= 16 * out, f.trunk = std::max(f.trunk, std::max(lift, out)), f.curl = 45;
        break;
    }
    case Act::Giggle: {
        float shake = std::sin(t * 21) * 1.8f;
        hand(f, 0, {-0.07f, 1.5f, 0.2f + z}, {0.6f, 0.65f, 0.4f}, {0.2f, 0.1f, -0.97f}, whole, {0.5f, 1.15f, 0.1f});
        f.back.x += (9 + shake) * whole, f.look.x += (10 + shake) * whole, f.trunk = std::max(f.trunk, whole);
        break;
    }
    case Act::Point: {
        float jab = 0.05f * std::sin(t * 12);
        hand(f, free, {side * 0.14f, 1.44f, 0.5f + jab + z}, {0, 0.05f, 1}, {-side, -0.3f, 0}, whole, {0.5f, 1.15f, 0});
        f.back.x += 7 * whole, f.trunk = std::max(f.trunk, whole);
        break;
    }
    case Act::Shove: {
        float push = use::pulse(t, 0.05f, 0.32f, all);
        for (int i = 0; i < 2; i++) hand(f, i, {(i ? 0.15f : -0.15f), 1.4f, 0.52f}, {0, 0.8f, 0.6f}, {0, -0.6f, 0.8f}, push, {0.5f, 1.2f, 0});
        f.hips.z += 0.07f * push, f.back.x += 13 * push, f.foot[1].end.z += 0.2f * push;
        f.trunk = f.legs = std::max(f.trunk, push);
        break;
    }
    case Act::Stagger: {
        float hit = use::pulse(t, 0.1f, 0.4f, all);
        for (int i = 0; i < 2; i++) hand(f, i, {(i ? 0.42f : -0.42f), 1.3f, 0.3f}, {i ? 0.3f : -0.3f, 0.2f, 0.9f}, {0, -1, 0.2f}, hit);
        f.hips = f.hips + V{0, -0.05f, -0.13f} * hit, f.back.x -= 12 * hit, f.look.x += 12 * hit, f.foot[0].end.z -= 0.28f * hit;
        f.trunk = f.legs = std::max(f.trunk, hit);
        break;
    }
    default: break;
    }
}

Stance stanceOf(const Bearing& b) {
    Stance s;
    float shift = (float)(b.seed % 97) * 0.13f;
    s.figure = standing(b.sole);
    if (b.lean || b.doze) lean(s.figure, b, shift);
    if (b.glass && !b.doze) hand(s.figure, 1, {0.2f, 1.17f, 0.27f + s.figure.hips.z}, {-0.25f, 0.2f, 0.95f}, {-0.95f, 0.1f, -0.2f}, 1, {0.4f, 1.1f, -0.25f}), s.figure.curl = 62;
    if (b.atTable) s.figure.look.x += 15, s.neck = 0.75f;
    if (b.looking) s.figure.look = {b.nod, std::clamp(b.turn, -70.f, 70.f), 0}, s.neck = 1, s.figure.back.y += std::clamp(b.turn, -70.f, 70.f) * 0.25f;
    if (!b.doze) dazed(s.figure, b, shift);
    if (!b.doze) sway(s.figure, b, shift);
    gesture(s.figure, b, s.neck);
    s.neck = std::max(s.neck, s.figure.trunk);
    return s;
}

Stagger walkOf(const Bearing& b) {
    float amount = use::ramp(b.drunk, 0.25f, 0.85f), shift = (float)(b.seed % 97) * 0.13f, side = wave(b.time, 1.9f, shift);
    float slouch = b.stuff == Stuff::Mellow ? use::ramp(b.high, 0.15f, 0.6f) * 4 : 0;
    return {side * 9 * amount, 5 * amount + slouch, -side * 11 * amount, side * 0.12f * amount};
}

void toward(Stance& shown, const Stance& next, float share) {
    Figure f = moves::Figure(next.figure), &a = shown.figure;
    auto limb = [&](const moves::Limb& x, const moves::Limb& y) { return moves::Limb{use::mix(x.end, y.end, share), use::mix(x.bend, y.bend, share), use::mix(x.facing, y.facing, share)}; };
    f.hips = use::mix(a.hips, f.hips, share), f.pelvis = use::mix(a.pelvis, f.pelvis, share), f.back = use::mix(a.back, f.back, share), f.look = use::mix(a.look, f.look, share), f.curl = use::mix(a.curl, f.curl, share);
    for (int i = 0; i < 2; i++) f.hand[i] = limb(a.hand[i], f.hand[i]), f.foot[i] = limb(a.foot[i], f.foot[i]), f.arms[i] = use::mix(a.arms[i], f.arms[i], share);
    f.trunk = use::mix(a.trunk, f.trunk, share), f.legs = use::mix(a.legs, f.legs, share);
    shown.neck = use::mix(shown.neck, next.neck, share), a = f;
}
}
