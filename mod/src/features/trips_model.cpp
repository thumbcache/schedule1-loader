#include "trips_model.hpp"
#include <algorithm>
#include <cmath>

namespace trips {
struct Course { float wait, rise, hold, fall; };
static constexpr size_t mostHits = 24;
static constexpr float absorb = 1 / 22.f, sobering = 0.0016f, mostBlood = 1.1f, mostGut = 1.2f;

static Course courseOf(Kind kind) {
    switch (kind) {
        case Kind::Weed: return {2, 12, 140, 110};
        case Kind::Hash: return {2, 16, 180, 140};
        case Kind::Edible: return {40, 45, 230, 180};
        case Kind::Vape: return {1, 6, 70, 60};
        case Kind::Cocaine: return {1, 5, 75, 50};
        case Kind::Meth: return {1, 8, 180, 120};
        case Kind::Mdma: return {15, 30, 190, 130};
        case Kind::Mushroom: return {20, 40, 200, 140};
        case Kind::Lsd: return {20, 45, 240, 170};
        case Kind::Ketamine: return {2, 10, 80, 60};
        case Kind::Dmt: return {0.5f, 4, 32, 22};
        default: return {0, 10, 60, 60};
    }
}

static float haste(Way way) {
    switch (way) {
        case Way::Snort: case Way::Pipe: case Way::Bong: case Way::Vape: case Way::Shot: return 0.8f;
        case Way::Swallow: case Way::Eat: return 1.3f;
        default: return 1;
    }
}

static float proof(Kind kind) {
    switch (kind) {
        case Kind::Beer: return 0.34f;
        case Kind::Wine: return 0.42f;
        case Kind::Spirit: return 0.5f;
        default: return 0.55f;
    }
}

static float unit(float v) { return std::clamp(v, 0.f, 1.f); }
static float ramp(float a, float b, float v) {
    float t = unit((v - a) / (b - a));
    return t * t * (3 - 2 * t);
}
static float capped(float sum) { return sum / std::cbrt(1 + sum * sum * sum); }
static void mix(float& to, float add) { to = 1 - (1 - to) * (1 - unit(add)); }
static float together(std::initializer_list<float> parts) {
    float sum = 0;
    for (float v : parts) mix(sum, v);
    return sum;
}
static float eased(float sum, float most) { return sum <= most ? 1 : (most + (sum - most) * 0.25f) / sum; }
static void limit(std::initializer_list<float*> parts, float most) {
    float sum = 0;
    for (float* v : parts) sum += std::fabs(*v);
    float k = eased(sum, most);
    for (float* v : parts) *v *= k;
}
static float usable(float v, float most) { return std::isfinite(v) ? std::clamp(v, 0.f, most) : 0; }

static float rushOf(float strength) { return std::clamp((strength - 0.15f) * 1.1f, 0.f, 2.f); }

bool isDrink(Kind kind) { return kind == Kind::Beer || kind == Kind::Wine || kind == Kind::Spirit || kind == Kind::Cocktail; }

float envelope(const Hit& h) {
    float t = h.age - h.wait;
    if (t <= 0) return 0;
    if (t < h.rise) return ramp(0, h.rise, t);
    t -= h.rise + h.hold;
    return t <= 0 ? 1 : 1 - ramp(0, h.fall, t);
}

bool Screen::any() const {
    for (float v : {roll * 40, sway, blur, warm, sharp, tunnel, pulse, harsh, glow, lift, breathe, pattern, hue, trails, melt, fold, dim, away, twin, black, ache, flood})
        if (std::fabs(v) > 0.003f) return true;
    return false;
}

void Trip::take(const Dose& dose) {
    float power = usable(dose.strength, isDrink(dose.kind) ? 2.2f : 1.5f) * usable(dose.amount, 4);
    if (power <= 0 || (int)dose.kind < 0 || dose.kind >= Kind::Count) return;
    if (isDrink(dose.kind)) {
        float more = power * proof(dose.kind), quick = rushOf(dose.strength);
        rush = (rush * gut + quick * more) / std::max(gut + more, 0.001f);
        gut = std::min(gut + more, mostGut);
        return;
    }
    Course c = courseOf(dose.kind);
    float quick = haste(dose.way), lasts = 0.75f + 0.5f * std::min(power, 1.f);
    if (hits.size() >= mostHits) hits.erase(std::max_element(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.age < b.age; }));
    hits.push_back({dose.kind, std::min(power, 2.f), 0, c.wait * quick, c.rise * quick, c.hold * lasts, c.fall * lasts});
}

void Trip::step(float dt) {
    dt = usable(dt, 1);
    clock += dt;
    for (Hit& h : hits) h.age += dt;
    std::erase_if(hits, [](const Hit& h) { return h.age > h.wait + h.rise + h.hold + h.fall; });
    float moved = gut * (1 - std::exp(-dt * absorb * (0.75f + rush)));
    gut = gut < 0.0005f ? 0 : gut - moved;
    blood = std::clamp(blood + moved - dt * sobering * (gut > 0.02f ? 0.25f : 1), 0.f, mostBlood);
    worst = std::max(worst, blood);
    if (blood < 0.12f && gut < 0.02f && worst > 0.5f) ache = std::max(ache, unit(worst - 0.1f)), worst = 0;
    if (blood <= 0 && gut <= 0) worst = 0;
    ache = blood > 0.2f ? std::max(0.f, ache - dt * 0.05f) : std::max(0.f, ache - dt / 200);
    blackRest = std::max(0.f, blackRest - dt);
    blackout = std::max(0.f, blackout - dt);
    if (blood > 0.93f && blackRest <= 0) blackout = 6, blackRest = 45;
}

void Trip::clear() {
    hits.clear();
    gut = rush = blood = worst = ache = blackout = blackRest = 0;
}

float Trip::level(Kind kind) const {
    if (isDrink(kind)) return drunk();
    float sum = 0;
    for (const Hit& h : hits)
        if (h.kind == kind) sum += h.power * envelope(h);
    return capped(sum);
}

float Trip::drunk() const { return unit(blood); }
float Trip::hangover() const { return ache * ramp(0.2f, 0.05f, blood); }
bool Trip::sober() const { return hits.empty() && gut <= 0 && blood <= 0 && ache <= 0; }

static void smoke(Screen& s, float v, float heavy) {
    mix(s.warm, v * (0.75f + heavy * 0.2f)), mix(s.blur, v * (0.65f + heavy * 0.25f)), mix(s.sway, v * (0.5f + heavy * 0.2f)), mix(s.trails, v * 0.18f);
}

Screen Trip::screen(float strength, bool gentle) const {
    Screen s;
    if (strength <= 0) return s;
    auto at = [&](Kind k) { return level(k); };
    smoke(s, at(Kind::Weed), 0), smoke(s, at(Kind::Hash), 1), smoke(s, at(Kind::Edible), 1.2f), smoke(s, at(Kind::Vape) * 0.7f, 0);
    float coke = at(Kind::Cocaine), meth = at(Kind::Meth);
    mix(s.sharp, coke * 0.85f), mix(s.sharp, meth), mix(s.tunnel, coke * 0.55f), mix(s.tunnel, meth * 0.85f);
    mix(s.pulse, coke * 0.7f), mix(s.pulse, meth * 0.9f), mix(s.harsh, meth);
    float mdma = at(Kind::Mdma);
    mix(s.glow, mdma), mix(s.lift, mdma), mix(s.trails, mdma * 0.2f);
    float shroom = at(Kind::Mushroom);
    mix(s.breathe, shroom), mix(s.pattern, shroom * 0.9f), mix(s.depth, shroom), mix(s.trails, shroom * 0.2f), mix(s.glow, shroom * 0.15f);
    float lsd = at(Kind::Lsd);
    mix(s.hue, lsd), mix(s.trails, lsd * 0.75f), mix(s.melt, lsd * 0.9f), mix(s.fold, ramp(0.72f, 1, lsd) * 0.85f);
    float ket = at(Kind::Ketamine);
    mix(s.dim, ket), mix(s.away, ket), mix(s.trails, ket * 0.7f), mix(s.blur, ket * 0.45f), mix(s.sway, ket * 0.5f);
    float dmt = at(Kind::Dmt);
    mix(s.flood, dmt), mix(s.fold, dmt * 0.9f), mix(s.hue, dmt), mix(s.trails, dmt * 0.6f), mix(s.melt, dmt * 0.8f), mix(s.glow, dmt * 0.4f);
    float beer = drunk();
    mix(s.twin, ramp(0.14f, 0.85f, beer)), mix(s.sway, ramp(0.05f, 0.8f, beer)), mix(s.blur, ramp(0.02f, 0.9f, beer) * 0.7f), mix(s.warm, ramp(0, 0.3f, beer) * 0.45f);
    mix(s.trails, ramp(0.5f, 1, beer) * 0.45f), mix(s.black, blackout > 0 ? ramp(0, 1.4f, blackout) * ramp(6, 4.4f, blackout) : 0);
    s.ache = hangover();
    float turn = 0.03f * s.sway + 0.055f * ramp(0.35f, 1, beer);
    s.roll = turn * (std::sin(clock * 0.62f) * 0.7f + std::sin(clock * 0.37f + 1.3f) * 0.3f);

    limit({&s.sway, &s.blur, &s.breathe, &s.trails, &s.melt, &s.fold, &s.away, &s.twin}, 3.2f);
    limit({&s.warm, &s.sharp, &s.harsh, &s.glow, &s.lift, &s.pattern, &s.hue, &s.flood, &s.pulse, &s.tunnel, &s.dim}, 3.8f);

    float all = unit(strength), warps = gentle ? 0.3f : 1;
    for (float* v : {&s.blur, &s.warm, &s.sharp, &s.tunnel, &s.harsh, &s.glow, &s.lift, &s.pattern, &s.hue, &s.dim, &s.black, &s.ache, &s.depth, &s.flood}) *v *= all;
    for (float* v : {&s.roll, &s.sway, &s.breathe, &s.melt, &s.away, &s.twin, &s.trails}) *v *= all * warps;
    s.pulse *= gentle ? 0 : all;
    s.fold *= gentle ? 0 : all;
    s.flood *= gentle ? 0.5f : 1;
    s.calm = gentle ? 1 : 0;
    return s;
}

Body Trip::body(float strength, bool gentle) const {
    Body b;
    float all = unit(strength);
    if (all <= 0) return b;
    float beer = drunk(), ket = level(Kind::Ketamine), fast = together({level(Kind::Cocaine), level(Kind::Meth)}), high = together({level(Kind::Weed), level(Kind::Hash), level(Kind::Edible), level(Kind::Vape) * 0.7f});
    float mind = together({level(Kind::Lsd), level(Kind::Mushroom)}), mdma = level(Kind::Mdma), dmt = level(Kind::Dmt), loose = ramp(0.15f, 1, beer) + ket * 0.35f + high * 0.12f;
    float size = all * (gentle ? 0.4f : 1) * (loose <= 1 ? loose : std::min(1 + (loose - 1) * 0.4f, 1.3f));
    b.yaw = size * 2.4f * (std::sin(clock * 0.83f) * 0.65f + std::sin(clock * 0.47f + 2) * 0.35f);
    b.pitch = size * 1.2f * std::sin(clock * 0.59f + 0.7f);
    b.drift = all * (gentle ? 0.4f : 1) * ramp(0.25f, 1, beer) * (std::sin(clock * 0.9f) * 0.7f + std::sin(clock * 0.53f + 4) * 0.3f);
    b.stumble = gentle ? 0 : all * ramp(0.6f, 1, beer);
    b.speed = 1 + all * (0.1f * fast - 0.32f * ket - 0.08f * high - 0.2f * ramp(0.4f, 1, beer) - 0.06f * hangover());
    b.speed = std::clamp(b.speed, 0.6f, 1.12f);
    b.heart = all * std::min(together({fast * 0.55f, dmt * 0.6f, ket * 0.3f, mind * 0.2f, mdma * 0.3f}), 0.85f);
    b.beat = std::clamp(1 + 0.45f * fast + 0.35f * dmt + 0.15f * mdma - 0.25f * ket, 0.7f, 1.5f);
    b.muffled = all > 0.05f && together({ket, dmt, mind * 0.9f, ramp(0.5f, 0.9f, beer)}) > 0.45f;
    return b;
}
}
