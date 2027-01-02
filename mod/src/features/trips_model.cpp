#include "trips_model.hpp"
#include <algorithm>
#include <cmath>

namespace trips {
struct Course { float wait, rise, hold, fall; };
static constexpr size_t mostHits = 24;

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
        case Kind::Heroin: return {2, 9, 190, 140};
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

static float unit(float v) { return std::clamp(v, 0.f, 1.f); }
static float risen(float v, float much) { return 1 - std::pow(1 - unit(v), much); }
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
    if ((int)dose.kind < 0 || dose.kind >= Kind::Count) return;
    loads.add(dose);
    if (isDrink(dose.kind)) rush = std::min(1.f, rush * 0.5f + (dose.kind == Kind::Spirit ? 0.8f : 0.35f) * std::min(usable(dose.amount, 4), 1.f));
    float power = usable(dose.strength, isDrink(dose.kind) ? 2.2f : 1.5f) * usable(dose.amount, 4);
    if (power <= 0 || isDrink(dose.kind)) return;
    Course c = courseOf(dose.kind);
    float quick = haste(dose.way), lasts = 0.75f + 0.5f * std::min(power, 1.f);
    if (hits.size() >= mostHits) hits.erase(std::max_element(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.age < b.age; }));
    hits.push_back({dose.kind, std::min(power, 2.f), 0, c.wait * quick, c.rise * quick, c.hold * lasts, c.fall * lasts});
}

void Trip::step(float dt) {
    dt = usable(dt, 1);
    clock += dt, rush = std::max(0.f, rush - dt * 0.38f);
    for (Hit& h : hits) h.age += dt;
    std::erase_if(hits, [](const Hit& h) { return h.age > h.wait + h.rise + h.hold + h.fall; });
    loads.step(dt);
    blackRest = std::max(0.f, blackRest - dt);
    blackout = std::max(0.f, blackout - dt);
    if (loads.of(toll::Group::Alcohol) >= toll::blackoutAt && blackRest <= 0) blackout = 6, blackRest = 45;
}

void Trip::slept(float minutes) {
    minutes = usable(minutes, 3000);
    for (Hit& h : hits) h.age += minutes;
    std::erase_if(hits, [](const Hit& h) { return h.age > h.wait + h.rise + h.hold + h.fall; });
    loads.pass(minutes);
}

void Trip::clear() {
    hits.clear();
    loads = {};
    blackout = blackRest = rush = 0;
}

float Trip::level(Kind kind) const {
    if (isDrink(kind)) return drunk();
    float sum = 0;
    for (const Hit& h : hits)
        if (h.kind == kind) sum += h.power * envelope(h);
    return capped(sum);
}

float Trip::drunk() const { return loads.drunk(); }
float Trip::hangover() const { return loads.hangover(); }
bool Trip::sober() const { return rush <= 0 && hits.empty() && !loads.any(); }

static void smoke(Screen& s, float v, float heavy) {
    mix(s.warm, v * (0.75f + heavy * 0.2f)), mix(s.blur, v * (0.65f + heavy * 0.25f)), mix(s.sway, v * (0.5f + heavy * 0.2f)), mix(s.trails, v * 0.18f);
}

Screen Trip::screen(float strength, bool gentle) const {
    Screen s;
    if (strength <= 0) return s;
    auto at = [&](Kind k) { return risen(level(k), 1.9f); };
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
    float heroin = at(Kind::Heroin);
    mix(s.warm, heroin * 0.95f), mix(s.glow, heroin * 0.35f), mix(s.blur, heroin * 0.5f), mix(s.sway, heroin * 0.55f), mix(s.tunnel, heroin * 0.6f), mix(s.dim, heroin * 0.45f);
    float dmt = at(Kind::Dmt);
    mix(s.flood, dmt), mix(s.fold, dmt * 0.9f), mix(s.hue, dmt), mix(s.trails, dmt * 0.6f), mix(s.melt, dmt * 0.8f), mix(s.glow, dmt * 0.4f);
    float beer = risen(drunk(), 1.65f);
    mix(s.twin, ramp(0.25f, 1.02f, beer)), mix(s.sway, ramp(0.05f, 0.95f, beer)), mix(s.blur, ramp(0.05f, 0.95f, beer) * 0.9f), mix(s.warm, ramp(0, 0.3f, beer) * 0.6f);
    mix(s.tunnel, ramp(0.45f, 1, beer) * 0.5f), mix(s.dim, ramp(0.55f, 1, beer) * 0.22f * (0.6f + 0.4f * std::sin(clock * 0.9f)));
    mix(s.trails, ramp(0.28f, 0.85f, beer) * 0.7f), mix(s.black, blackout > 0 ? ramp(0, 1.4f, blackout) * ramp(6, 4.4f, blackout) : 0);
    float swallowed = rush * rush;
    mix(s.warm, swallowed * 0.55f), mix(s.blur, swallowed * 0.5f), mix(s.tunnel, swallowed * 0.35f), mix(s.twin, swallowed * (0.12f + 0.5f * beer));
    s.ache = hangover();
    float turn = 0.07f * s.sway + 0.13f * ramp(0.15f, 0.7f, beer) + 0.09f * ramp(0.65f, 1, beer);
    s.roll = turn * (std::sin(clock * 0.62f) * 0.7f + std::sin(clock * 0.37f + 1.3f) * 0.3f);

    limit({&s.sway, &s.blur, &s.breathe, &s.trails, &s.melt, &s.fold, &s.away, &s.twin}, 4.4f);
    limit({&s.warm, &s.sharp, &s.harsh, &s.glow, &s.lift, &s.pattern, &s.hue, &s.flood, &s.pulse, &s.tunnel, &s.dim}, 4.8f);

    if (float dark = s.dim + s.tunnel; dark > 0.94f) s.dim *= 0.94f / dark, s.tunnel *= 0.94f / dark;
    float all = unit(strength), warps = gentle ? 0.3f : 1;
    for (float* v : {&s.blur, &s.warm, &s.sharp, &s.tunnel, &s.harsh, &s.glow, &s.lift, &s.pattern, &s.hue, &s.dim, &s.black, &s.ache, &s.depth, &s.flood}) *v *= all;
    for (float* v : {&s.roll, &s.sway, &s.breathe, &s.melt, &s.away, &s.twin, &s.trails}) *v *= all * warps;
    s.pulse *= gentle ? 0 : all;
    s.fold *= gentle ? 0 : all;
    s.flood *= gentle ? 0.5f : 1;
    if (!gentle) s.twin *= 1.55f, s.sway *= 1.7f, s.breathe *= 1.35f, s.melt *= 1.3f, s.trails = std::min(0.94f, s.trails * 1.15f);
    s.calm = gentle ? 1 : 0;
    return s;
}

Body Trip::body(float strength, bool gentle) const {
    Body b;
    float all = unit(strength);
    if (all <= 0) return b;
    float beer = risen(drunk(), 1.65f), ket = together({level(Kind::Ketamine), level(Kind::Heroin) * 0.9f}), fast = together({level(Kind::Cocaine), level(Kind::Meth)}), high = together({level(Kind::Weed), level(Kind::Hash), level(Kind::Edible), level(Kind::Vape) * 0.7f});
    float mind = together({level(Kind::Lsd), level(Kind::Mushroom)}), mdma = level(Kind::Mdma), dmt = level(Kind::Dmt), loose = ramp(0.06f, 0.75f, beer) + ket * 0.35f + high * 0.12f;
    float size = all * (gentle ? 0.4f : 1) * (1 + 0.5f * ramp(0.72f, 1, beer)) * (loose <= 1 ? loose : std::min(1 + (loose - 1) * 0.4f, 1.3f));
    b.yaw = size * (4.2f + 4.2f * ramp(0.1f, 0.7f, beer)) * (std::sin(clock * 0.83f) * 0.65f + std::sin(clock * 0.47f + 2) * 0.35f);
    b.pitch = size * (2 + 1.8f * ramp(0.1f, 0.7f, beer)) * std::sin(clock * 0.59f + 0.7f);
    b.speed = 1 + all * (0.1f * fast - 0.32f * ket - 0.08f * high - 0.26f * ramp(0.4f, 1, beer) - 0.1f * hangover());
    b.speed = std::clamp(b.speed, 0.6f, 1.12f);
    b.heart = all * std::min(together({fast * 0.55f, dmt * 0.6f, ket * 0.3f, mind * 0.2f, mdma * 0.3f}), 0.85f);
    b.beat = std::clamp(1 + 0.45f * fast + 0.35f * dmt + 0.15f * mdma - 0.25f * ket, 0.7f, 1.5f);
    b.muffled = all > 0.05f && together({ket, dmt, mind * 0.9f, ramp(0.5f, 0.9f, beer)}) > 0.45f;
    return b;
}

void warn(Screen& s, Body& b, const toll::Signs& w, float strength, bool gentle) {
    float all = 0.45f + 0.55f * unit(strength), motion = all * (gentle ? 0.3f : 1);
    mix(s.tunnel, w.tunnel * all), mix(s.dim, w.dim * all), mix(s.blur, w.blur * all), mix(s.twin, w.twin * motion), mix(s.trails, w.trails * motion);
    mix(s.pulse, gentle ? 0 : w.pulse * all);
    s.black = std::max(s.black, w.black), s.roll += w.roll * motion;
    mix(b.heart, w.heart * 0.95f);
    if (w.heart > 0) b.beat = std::clamp(w.beat, 0.6f, 1.6f);
}
}
