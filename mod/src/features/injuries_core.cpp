#include "injuries_core.hpp"
#include <cstdio>
#include <sstream>

namespace injuries {
const Course courses[KindCount] = {
    {"bruise", "Bruised", 360, 2, 0, 1},
    {"bleeding", "Bleeding", 180, 1, 0.1f, 0.9f},
    {"arm", "Broken arm", 4320, 3, 0.3f, 0.55f},
    {"leg", "Broken leg", 4320, 3, 0.25f, 0.7f},
    {"ribs", "Cracked ribs", 2880, 2, 0.25f, 0.6f},
};
static constexpr float pillTime = 360, mostPills = 480;

bool Body::any() const {
    for (auto& w : wounds)
        if (w.on()) return true;
    return false;
}

bool Body::hurts() const { return wounds[Bruise].on() || wounds[Arm].on() || wounds[Leg].on() || wounds[Ribs].on(); }

float severityOf(float speed) { return use::clamp01((speed - 3) / 17); }

float damageOf(float speed, float strength) {
    if (speed < leastSpeed || strength <= 0) return 0;
    return std::max(2.f, 0.9f * std::pow(speed - 3, 1.55f)) * strength;
}

float chanceOf(Kind kind, float severity, float strength) {
    const Course& c = courses[kind];
    if (severity <= 0 || strength <= 0) return 0;
    if (kind == Bruise) return 1;
    return std::clamp(c.most * (severity - c.from) / (1 - c.from) * strength, 0.f, 0.95f);
}

unsigned hurt(Body& body, float severity, float strength, const float (&rolls)[KindCount]) {
    unsigned fresh = 0;
    for (int k = 0; k < KindCount; k++) {
        if (rolls[k] >= chanceOf((Kind)k, severity, strength)) continue;
        body.wounds[k] = {courses[k].minutes * (k == Bruise ? 0.3f + 0.7f * severity : 1), false};
        fresh |= 1u << k;
    }
    return fresh;
}

void heal(Body& body, float minutes) {
    if (!(minutes > 0)) return;
    for (int k = 0; k < KindCount; k++) {
        Wound& w = body.wounds[k];
        if (!w.on()) continue;
        w.left -= minutes * (w.treated ? courses[k].faster : 1);
        if (w.left <= 0) w = {};
    }
    body.pills = std::max(0.f, body.pills - minutes);
}

static bool open(const Wound& w) { return w.on() && !w.treated; }

Plan planOf(const Body& b, Treatment t) {
    const Wound* w = b.wounds;
    if (!b.any()) return {false, false, "You are not hurt."};
    switch (t) {
    case Bandage:
        if (w[Bleeding].on() || open(w[Ribs])) return {true, w[Bleeding].on(), ""};
        if (open(w[Bruise])) return {true, true, ""};
        return {false, false, w[Arm].on() || w[Leg].on() ? "A bandage does not help a broken bone. Use a splint." : "Everything is bandaged already."};
    case Splint:
        if (open(w[Leg])) return {true, false, ""};
        if (open(w[Arm])) return {true, true, ""};
        return {false, false, w[Leg].on() || w[Arm].on() ? "The bone is splinted already. It needs time now." : "You have no broken arm or leg."};
    case Painkillers:
        if (!b.hurts()) return {false, false, "Painkillers do not stop bleeding. Use a bandage."};
        if (b.pills > 60) return {false, false, "The last painkillers still work."};
        return {true, false, ""};
    default:
        for (int k = 0; k < KindCount; k++)
            if (open(w[k])) return {true, k == Bleeding || k == Bruise || k == Arm, ""};
        return {false, false, "Everything is treated already. It needs time now."};
    }
}

float treat(Body& b, Treatment t) {
    if (!planOf(b, t).useful) return 0;
    Wound* w = b.wounds;
    if (t == Painkillers) return b.pills = std::min(b.pills + pillTime, mostPills), 0.f;
    if (t == Splint) return (open(w[Leg]) ? w[Leg] : w[Arm]).treated = true, 0.f;
    bool bled = w[Bleeding].on();
    if (t == Kit) {
        w[Bleeding] = {};
        for (Kind k : {Bruise, Arm, Leg, Ribs}) w[k].treated = w[k].on();
        return 30;
    }
    if (bled) w[Bleeding] = {};
    else if (open(w[Ribs])) w[Ribs].treated = true;
    else w[Bruise].treated = true;
    return bled ? 5.f : 0.f;
}

Effects effectsOf(const Body& b) {
    Effects e;
    float calm = b.pills > 0 ? 0.3f : 1;
    auto weight = [&](Kind k, float treated) { return b.wounds[k].on() ? (b.wounds[k].treated ? treated : 1) * calm : 0.f; };
    float leg = weight(Leg, 0.55f), arm = weight(Arm, 0.5f), ribs = weight(Ribs, 0.6f), sore = weight(Bruise, 0.5f);
    e.speed = (1 - 0.42f * leg) * (1 - 0.04f * sore);
    e.limp = leg, e.noSprint = leg > 0.35f;
    e.shake = arm, e.reload = 1 + 0.7f * arm;
    e.stamina = 1 - 0.5f * ribs, e.winded = ribs > 0.35f;
    e.drain = b.wounds[Bleeding].on() ? 0.25f : 0;
    return e;
}

float bleed(float health, float drain, float minutes) {
    if (health <= leastHealth || drain <= 0 || minutes <= 0) return health;
    return std::max(leastHealth, health - drain * minutes);
}

bool Breath::step(bool sprinting, bool weak, float dt) {
    if (!weak) return air = 1, out = false;
    air = use::clamp01(air + dt * (sprinting ? -1 / 6.f : 1 / 7.f));
    if (air <= 0) out = true;
    if (air >= 0.6f) out = false;
    return out;
}

Swing shakeAt(float t, float amount, bool aiming) {
    float size = amount * (aiming ? 1.1f : 0.35f);
    return {size * (0.62f * std::sin(t * 5.3f) + 0.3f * std::sin(t * 13.7f + 1.3f) + 0.08f * std::sin(t * 41)), size * (0.62f * std::sin(t * 4.1f + 0.7f) + 0.3f * std::sin(t * 11.9f) + 0.08f * std::sin(t * 37 + 2))};
}

Swing limpAt(float stride, float amount) {
    float step = std::sin(stride), heavy = step > 0 ? step * step : 0;
    return {0.35f * amount * step, 1.5f * amount * heavy};
}

float limpPace(float stride, float amount) { return std::sin(stride) > 0 ? 1 - 0.28f * amount : 1; }

std::string write(const Body& b, int minute) {
    std::ostringstream out;
    out << "injuries 1\nminute " << minute << "\npills " << (int)std::ceil(b.pills) << '\n';
    for (int k = 0; k < KindCount; k++)
        if (b.wounds[k].on()) out << courses[k].key << ' ' << (int)std::ceil(b.wounds[k].left) << ' ' << b.wounds[k].treated << '\n';
    return out.str();
}

bool read(const std::string& text, Body& body, int& minute) {
    std::istringstream in(text);
    std::string word;
    int version = 0, at = 0;
    if (!(in >> word >> version) || word != "injuries" || version != 1) return false;
    if (!(in >> word >> at) || word != "minute") return false;
    Body b;
    while (in >> word) {
        float left = 0;
        if (!(in >> left) || !std::isfinite(left)) return false;
        if (word == "pills") {
            b.pills = std::clamp(left, 0.f, mostPills);
            continue;
        }
        int treated = 0;
        if (!(in >> treated)) return false;
        for (int k = 0; k < KindCount; k++)
            if (word == courses[k].key && left > 0) b.wounds[k] = {std::min(left, courses[k].minutes), treated != 0};
    }
    body = b, minute = at;
    return true;
}

std::string remaining(const Wound& w, Kind kind) {
    int minutes = (int)std::ceil(w.left / (w.treated ? courses[kind].faster : 1));
    char text[32];
    if (minutes >= 1440) snprintf(text, sizeof text, "%dd %dh", minutes / 1440, minutes % 1440 / 60);
    else if (minutes >= 60) snprintf(text, sizeof text, "%dh", (minutes + 30) / 60);
    else snprintf(text, sizeof text, "%dm", std::max(minutes, 1));
    return text;
}

static V level(V v) { return {v.x, 0, v.z}; }
static constexpr float skin = 0.08f, window = 0.08f, memory = 0.3f, farthest = 6, fastest = 70;

void Contact::follow(const Box& box, float dt) {
    for (auto& s : trail) s.age += dt;
    peakAge += dt;
    const Sample* old = nullptr;
    for (auto& s : trail)
        if (s.age >= window && (!old || s.age < old->age)) old = &s;
    if (old) {
        V now = level(box.centre - old->at) * (1 / old->age);
        if (use::length(now) >= use::length(peak) || peakAge > 0.2f) peak = now, peakAge = 0;
    }
    std::erase_if(trail, [](const Sample& s) { return s.age > memory; });
    trail.push_back({0, box.centre});
}

V Contact::speed() const { return peak; }

static bool enters(V from, V to, float wide, float deep, V& side, float& when) {
    float enter = 0, leave = 1;
    side = {};
    for (int axis = 0; axis < 2; axis++) {
        float a = axis ? from.z : from.x, b = axis ? to.z : to.x, half = axis ? deep : wide, d = b - a;
        if (std::fabs(d) < 1e-6f) {
            if (std::fabs(a) > half) return false;
            continue;
        }
        float first = ((d > 0 ? -half : half) - a) / d, last = ((d > 0 ? half : -half) - a) / d;
        if (first > enter) enter = first, side = axis ? V{0, 0, d > 0 ? -1.f : 1.f} : V{d > 0 ? -1.f : 1.f, 0, 0};
        leave = std::min(leave, last);
    }
    when = enter;
    return enter <= leave && (side.x != 0 || side.z != 0);
}

Strike Contact::see(const Box& box, const Person& p, float dt) {
    if (!(dt > 0)) return {};
    V moved = box.centre - last.centre;
    if (known && (use::length(moved) > farthest || use::length(moved) > fastest * std::max(dt, 0.02f))) forget();
    follow(box, dt);
    V local = use::turn(use::inverse(box.facing), p.feet - box.centre), from = before;
    float wide = box.half.x + p.radius + skin, deep = box.half.z + p.radius + skin, floor = box.centre.y - box.half.y;
    bool now = std::fabs(local.x) <= wide && std::fabs(local.z) <= deep, was = inside, had = known;
    last = box, before = local, inside = now, known = true;
    if (!had || was) return {};
    V side;
    float when = 0;
    if (!enters(from, local, wide, deep, side, when)) return {};
    if (p.feet.y > floor + box.half.y * 1.3f || p.feet.y + p.height < floor) return {};
    V out = use::unit(level(use::turn(box.facing, side)));
    float car = use::dot(peak, out), own = -use::dot(level(p.speed), out);
    if (car < leastSpeed) return {};
    Strike s;
    s.hit = true;
    s.speed = car + 0.3f * std::clamp(own, 0.f, 8.f);
    s.way = use::unit(use::unit(peak) * 0.75f + out * 0.25f, out);
    s.at = p.feet - out * p.radius + V{0, std::min(p.height * 0.5f, 0.8f), 0};
    return s;
}
}
