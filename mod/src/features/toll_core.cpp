#include "toll_core.hpp"
#include <sstream>

namespace toll {
using use::clamp01;
using use::ramp;

static float usable(float v, float most) { return std::isfinite(v) ? std::clamp(v, 0.f, most) : 0; }

Group groupOf(Kind kind) {
    switch (kind) {
    case Kind::Beer: case Kind::Wine: case Kind::Spirit: case Kind::Cocktail: return Group::Alcohol;
    case Kind::Ketamine: case Kind::Heroin: return Group::Downers;
    case Kind::Cocaine: case Kind::Meth: case Kind::Mdma: return Group::Uppers;
    case Kind::Lsd: case Kind::Mushroom: case Kind::Dmt: return Group::Psychedelics;
    default: return Group::Cannabis;
    }
}

float unitsOf(const Dose& d) {
    if ((int)d.kind < 0 || d.kind >= Kind::Count) return 0;
    float power = usable(d.strength, 2.2f) * usable(d.amount, 4);
    switch (d.kind) {
    case Kind::Beer: return power * 0.8f;
    case Kind::Wine: return power * 0.99f;
    case Kind::Spirit: return power / 0.85f;
    case Kind::Cocktail: return power * (d.way == Way::Shot ? 1.125f : 0.7f);
    case Kind::Vape: return power * 0.85f;
    case Kind::Heroin: return power * 1.7f;
    case Kind::Edible: return power * 1.7f;
    case Kind::Weed:
    case Kind::Mdma: return power * 1.6f;
    default: return power / 0.72f;
    }
}

static Speed speedOf(const Dose& d) {
    if (d.way == Way::Swallow || d.way == Way::Eat || d.way == Way::Blotter) return Late;
    if (groupOf(d.kind) != Group::Alcohol) return Quick;
    return d.way == Way::Shot ? Quick : Drunk;
}

struct Wear { float steady, share; };
static constexpr Wear wears[groups] = {{0.012f, 0.0025f}, {0.004f, 0.006f}, {0.004f, 0.005f}, {0.003f, 0.004f}, {0.004f, 0.005f}};
static constexpr float arrives[SpeedCount] = {9, 15, 65};

float Loads::coming(Group g) const {
    float sum = 0;
    for (float w : waiting[(int)g]) sum += w;
    return sum;
}

void Loads::add(const Dose& d) {
    float units = unitsOf(d);
    if (units <= 0) {
        if (d.kind == Kind::Cocktail) water();
        return;
    }
    Group g = groupOf(d.kind);
    float room = std::max(0.f, mostUnits - of(g) - coming(g));
    waiting[(int)g][speedOf(d)] += std::min(units, room);
}

void Loads::step(float minutes) {
    float dt = usable(minutes, 1);
    for (int g = 0; g < groups; g++) {
        float moved = 0;
        for (int s = 0; s < SpeedCount; s++) {
            float& w = waiting[g][s];
            if (w <= 0) continue;
            float part = w < 0.001f ? w : w * (1 - std::exp(-dt / arrives[s]));
            w -= part, moved += part;
        }
        bool held = g == (int)Group::Alcohol && coming(Group::Alcohol) > 0.05f;
        float worn = dt * (wears[g].steady + wears[g].share * in[g]) * (held ? 0.2f : 1);
        in[g] = std::clamp(in[g] + moved - worn, 0.f, mostUnits);
    }
    float blood = of(Group::Alcohol), rest = coming(Group::Alcohol);
    worst = std::max(worst, blood);
    if (blood < 0.8f && rest < 0.05f && worst > 3.4f) ache = std::max(ache, clamp01(worst / 9.5f)), worst = 0;
    if (blood <= 0 && rest <= 0) worst = 0;
    ache = blood > 1.6f ? std::max(0.f, ache - dt * 0.05f) : std::max(0.f, ache - dt / 420);
    shield = std::max(0.f, shield - dt);
}

void Loads::pass(float minutes) {
    minutes = usable(minutes, 3000);
    for (; minutes > 0; minutes -= 1) step(std::min(minutes, 1.f));
}

void Loads::sleepOff(float hours) {
    float most = std::max(worst, of(Group::Alcohol) + coming(Group::Alcohol));
    pass(hours * 60);
    const float left[groups] = {1.9f, 1, 1, 1, 1};
    for (int g = 0; g < groups; g++) {
        in[g] = std::min(in[g] + coming((Group)g), left[g]);
        for (float& w : waiting[g]) w = 0;
    }
    if (most > 3.4f) ache = std::max(ache, clamp01(most / 9.5f)), worst = 0;
}

void Loads::water() {
    float& blood = in[(int)Group::Alcohol];
    blood = std::max(0.f, blood - 0.06f), ache = std::max(0.f, ache - 0.06f);
}

void Loads::vomit(float keep) {
    for (float& w : waiting[(int)Group::Alcohol]) w = 0;
    for (int g = 0; g < groups; g++) waiting[g][Late] *= 0.3f;
    in[(int)Group::Alcohol] *= keep;
}

void Loads::treat() {
    for (int g = 0; g < groups; g++) {
        in[g] *= 0.66f;
        for (float& w : waiting[g]) w *= 0.66f;
    }
}

bool Loads::any() const {
    for (int g = 0; g < groups; g++)
        if (in[g] > 0 || coming((Group)g) > 0) return true;
    return ache > 0;
}

float Loads::drunk() const { return clamp01(std::pow(of(Group::Alcohol) / 9, 0.55f)); }
float Loads::hangover() const { return ache * ramp(of(Group::Alcohol), 2.2f, 1.2f); }

Stage stageOf(float units) {
    return units >= 10.6f ? Stage::Poisoning : units >= blackoutAt ? Stage::Blackout : units >= 6.9f ? Stage::Wasted : units >= 4.2f ? Stage::Drunk : units >= 2.2f ? Stage::Tipsy : Stage::Sober;
}

Risk riskOf(const Loads& l, const Rules& rules) {
    Risk r;
    if (rules.mode == Rules::Off) return r;
    float s = std::clamp(rules.strength, 0.5f, 2.f);
    r.alcohol = l.of(Group::Alcohol) / blackoutAt * s, r.uppers = l.of(Group::Uppers) / 4.4f * s;
    r.downers = l.of(Group::Downers) / 4.2f * s * (l.shield > 0 ? 0.1f : 1);
    r.deadly = std::sqrt(r.alcohol * r.alcohol + r.downers * r.downers + r.uppers * r.uppers) + 0.9f * r.alcohol * r.downers + 0.65f * r.alcohol * r.uppers + 0.4f * r.downers * r.uppers;
    float p = l.of(Group::Psychedelics) / 4.2f * s, c = l.of(Group::Cannabis) / 5.2f * s;
    r.mind = std::hypot(p, c);
    return r;
}

Risk riskAfter(Loads l, const Dose& dose, const Rules& rules) {
    l.add(dose);
    for (int g = 0; g < groups; g++) {
        l.in[g] += l.coming((Group)g);
        for (float& w : l.waiting[g]) w = 0;
    }
    return riskOf(l, rules);
}

bool couldKill(const Loads& l, const Dose& dose, const Rules& rules) {
    Group g = groupOf(dose.kind);
    if (rules.mode != Rules::Full || unitsOf(dose) <= 0 || g == Group::Psychedelics || g == Group::Cannabis) return false;
    return riskAfter(l, dose, rules).deadly >= 1;
}

float lethal(float deadly) {
    float t = clamp01((deadly - 1) / 0.5f);
    return 0.97f * (1 - (1 - t) * (1 - t));
}

Event Crisis::last(const Risk& risk, const Rules& rules, const Around& around, float dt) {
    if (risk.deadly < 0.95f) return to(Phase::Signs), Event::Eased;
    if (around.busy && paused < mostPause) paused += dt;
    else left -= dt;
    if (left > 0) return Event::None;
    to(Phase::Down), left = around.friends && rules.mode == Rules::Full ? reachable : alone;
    return Event::Fell;
}

Event Crisis::step(const Loads& loads, const Rules& rules, const Around& around, float dt) {
    dt = usable(dt, 0.25f);
    Risk risk = riskOf(loads, rules);
    time += dt, rest = std::max(0.f, rest - dt);
    if (rules.mode == Rules::Off) {
        bool was = phase == Phase::Down;
        clear();
        return was ? Event::Woke : Event::None;
    }
    switch (phase) {
    case Phase::Calm:
        stretched = false;
        if (risk.deadly >= 0.8f || (risk.mind >= 0.85f && rest <= 0)) return to(Phase::Signs), Event::Warned;
        return Event::None;
    case Phase::Signs:
        if (risk.deadly < 0.72f && (risk.mind < 0.77f || rest > 0)) return to(Phase::Calm), Event::None;
        if (time < signsLeast) return Event::None;
        if (risk.deadly >= 1) {
            to(Phase::Last), number++, fate = around.roll;
            left = use::mix(longest, shortest, lethal(risk.deadly)) + (stretched ? extra : 0);
            return Event::LastCall;
        }
        if (risk.mind >= 1 && rest <= 0) return to(Phase::Panic), left = panicTime, Event::Panicked;
        return Event::None;
    case Phase::Panic:
        if (risk.deadly >= 1) return to(Phase::Signs), Event::Warned;
        if ((left -= dt) > 0) return Event::None;
        to(Phase::Calm), rest = restTime;
        return loads.of(Group::Cannabis) > loads.of(Group::Psychedelics) ? Event::PassedOut : Event::PanicOver;
    case Phase::Last: return last(risk, rules, around, dt);
    case Phase::Down: break;
    }
    if (risk.deadly < 0.95f) return to(Phase::Calm), Event::Woke;
    if (!around.busy) left -= dt;
    if (left > 0) return Event::None;
    float chance = lethal(risk.deadly) * (around.people ? 0.4f : 1);
    bool dies = rules.mode == Rules::Full && fate < chance;
    to(Phase::Calm);
    return dies ? Event::Died : Event::PassedOut;
}

Answer Crisis::inject(Loads& loads, const Rules& rules, bool self) {
    if (phase == Phase::Down && self) return Answer::TooLate;
    if (phase == Phase::Calm || phase == Phase::Panic) return Answer::NoNeed;
    Risk risk = riskOf(loads, rules);
    if (risk.deadly < 0.72f) return Answer::NoNeed;
    bool downers = risk.downers >= 0.3f, others = risk.alcohol + risk.uppers >= 0.3f;
    if (!downers && stretched) return Answer::Already;
    if (downers) {
        int d = (int)Group::Downers;
        loads.shield = shieldTime, loads.in[d] *= 0.7f;
        for (float& w : loads.waiting[d]) w *= 0.7f;
    }
    if (others && !stretched) {
        stretched = true;
        if (phase != Phase::Signs) left += extra;
    }
    return riskOf(loads, rules).deadly < 0.95f && downers ? Answer::Works : Answer::Stretches;
}

void Crisis::resume() {
    if (phase == Phase::Down) phase = Phase::Last;
    if (phase == Phase::Last) left = longest;
    if (phase == Phase::Panic) phase = Phase::Signs;
    time = 0;
}

Signs signsOf(const Crisis& c, const Risk& r) {
    Signs s;
    if (c.phase == Phase::Calm) return s;
    if (c.phase == Phase::Panic) {
        float k = ramp(c.time, 0, 6) * ramp(c.left, 0, 8);
        s.tunnel = 0.35f * k, s.trails = 0.6f * k, s.pulse = 0.35f * k, s.roll = 0.05f * k * std::sin(c.time * 0.7f), s.heart = 0.7f * k, s.beat = 1.25f;
        return s;
    }
    bool deep = c.phase != Phase::Signs;
    float sum = std::max(r.alcohol + r.downers + r.uppers, 0.001f), a = r.alcohol / sum, d = r.downers / sum, u = r.uppers / sum;
    float k = ramp(c.time, 0, 3) * (deep ? 1.f : 0.45f + 0.2f * clamp01((r.deadly - 0.8f) * 4));
    float close = c.phase == Phase::Last ? 1 - clamp01(c.left / Crisis::longest) : deep ? 1.f : 0.f;
    s.tunnel = k * (0.25f + 0.65f * u) * (0.6f + 0.4f * close), s.pulse = k * 0.8f * u;
    s.dim = k * (0.35f + 0.5f * d) * (0.45f + 0.55f * close), s.blur = k * (0.35f * a + 0.3f * d + 0.25f * close), s.twin = k * 0.6f * a;
    s.trails = k * 0.35f * u, s.roll = k * (0.05f + 0.06f * close) * std::sin(c.time * (0.6f + 2.4f * u));
    s.heart = k * (0.65f + 0.3f * close), s.beat = 1 + 0.55f * u - 0.3f * d - 0.12f * a, s.breath = k * (d + 0.45f * a);
    if (deep) s.black = 0.45f * close * close * (0.6f + 0.4f * std::sin(c.time * 1.1f));
    if (c.phase == Phase::Down) s.black = 0.45f + 0.5f * ramp(c.time, 0.4f, 3), s.roll = 0.16f * ramp(c.time, 0, 1);
    return s;
}

std::string pack(const Loads& l, const Crisis& c) {
    std::ostringstream out;
    out << "toll1";
    for (int g = 0; g < groups; g++) {
        out << ' ' << l.in[g];
        for (float w : l.waiting[g]) out << ' ' << w;
    }
    out << ' ' << l.worst << ' ' << l.ache << ' ' << l.shield << ' ' << (int)c.phase << ' ' << c.fate << ' ' << c.rest << ' ' << c.stretched;
    return out.str();
}

bool unpack(const std::string& text, Loads& loads, Crisis& crisis) {
    std::istringstream in(text);
    std::string name;
    if (!(in >> name) || name != "toll1") return false;
    Loads l;
    Crisis c;
    int phase = 0;
    for (int g = 0; g < groups; g++) {
        in >> l.in[g];
        for (float& w : l.waiting[g]) in >> w;
    }
    in >> l.worst >> l.ache >> l.shield >> phase >> c.fate >> c.rest >> c.stretched;
    if (!in || phase < 0 || phase > (int)Phase::Panic) return false;
    for (int g = 0; g < groups; g++) {
        l.in[g] = usable(l.in[g], mostUnits);
        for (float& w : l.waiting[g]) w = usable(w, mostUnits);
    }
    l.worst = usable(l.worst, mostUnits), l.ache = usable(l.ache, 1), l.shield = usable(l.shield, shieldTime);
    c.phase = (Phase)phase, c.fate = usable(c.fate, 1), c.rest = usable(c.rest, Crisis::restTime);
    c.resume();
    loads = l, crisis = c;
    return true;
}

static float along(float v, std::initializer_list<std::pair<float, float>> line) {
    float x = line.begin()->first, y = line.begin()->second;
    for (auto [nx, ny] : line) {
        if (v < nx) return x == nx ? y : use::mix(y, ny, clamp01((v - x) / (nx - x)));
        x = nx, y = ny;
    }
    return y;
}

float weaveOf(const Loads& l, float t) {
    float a = along(l.of(Group::Alcohol), {{1.25f, 0}, {2.2f, 0.07f}, {4.2f, 0.26f}, {6.9f, 0.5f}, {8.8f, 0.64f}});
    float d = ramp(l.of(Group::Downers), 0.8f, 4), u = ramp(l.of(Group::Uppers), 0.8f, 4), p = ramp(l.of(Group::Psychedelics), 0.8f, 4), c = ramp(l.of(Group::Cannabis), 0.8f, 4);
    float swing = std::sin(t * 0.83f + 1.1f * std::sin(t * 0.219f)) * 0.6f + std::sin(t * 1.37f + 0.8f * std::sin(t * 0.313f) + 2) * 0.4f;
    float lurch = std::sin(t * 0.531f + 1.7f * std::sin(t * 0.137f) + 4), step = clamp01((std::fabs(lurch) - 0.82f) / 0.18f);
    float sum = a * swing + ramp(a, 0.2f, 0.32f) * 0.2f * step * step * (3 - 2 * step) * (lurch < 0 ? -1 : 1);
    sum += 0.3f * d * std::sin(t * 0.41f + 0.9f * std::sin(t * 0.171f) + 1);
    sum += 0.1f * u * (std::sin(t * 5.7f + 1.3f * std::sin(t * 1.93f)) * 0.6f + std::sin(t * 9.1f + 1.1f * std::sin(t * 2.71f)) * 0.4f);
    sum += 0.28f * p * std::sin(t * 0.29f + 0.7f * std::sin(t * 0.113f) + 3);
    sum += 0.12f * c * std::sin(t * 0.37f + 0.6f * std::sin(t * 0.149f) + 5);
    return sum;
}

V Walk::step(const Loads& l, const Gait& g, float amount) {
    float dt = usable(g.dt, 0.25f), size = std::hypot(g.wish.x, g.wish.z);
    if (!g.allowed || size < 0.1f || g.speed <= 0 || amount <= 0) {
        gate *= std::exp(-dt * 6), walking = false;
        return {};
    }
    V way = V{g.wish.x, 0, g.wish.z} * (1 / size);
    if (!walking) lag = way, walking = true;
    clock += dt;
    gate = 1 - (1 - gate) * std::exp(-dt * 1.8f);
    float heavy = ramp(l.of(Group::Downers), 0.8f, 4) * 0.55f + ramp(l.of(Group::Alcohol), 4, 9) * 0.3f;
    lag = heavy > 0.01f ? way + (lag - way) * std::exp(-dt / heavy) : way;
    float gait = (g.sprint ? 1.3f : 1) * (g.crouch ? 0.5f : 1) * (0.6f + 0.4f * clamp01(size));
    float side = gate * weaveOf(l, clock) * gait * amount;
    V out = V{way.z, 0, -way.x} * side + (lag - way) * std::min(0.45f * amount, 0.6f);
    float far = std::hypot(out.x, out.z);
    if (far > 0.0001f) out = out * (mostWeave * std::tanh(far / mostWeave) / far);
    return out * g.speed;
}

Fit Fits::step(Stage stage, bool moving, bool sprint, float dt, float roll) {
    if (stage < Stage::Drunk) return hiccup = std::max(hiccup, 12.f), stumble = std::max(stumble, 5.f), sick = std::max(sick, 40.f), Fit::None;
    float deep = stage >= Stage::Blackout ? 1.6f : stage == Stage::Wasted ? 1.f : 0.45f;
    hiccup -= dt * deep;
    if (moving) stumble -= dt * deep * (sprint ? 1.7f : 1);
    if (stage >= Stage::Wasted) sick -= dt * deep;
    if (sick <= 0) return sick = 80 + 90 * roll, Fit::Sick;
    if (stumble <= 0) return stumble = 9 + 9 * roll, stage >= Stage::Wasted && roll < (sprint ? 0.45f : 0.16f) ? Fit::Fall : Fit::Stumble;
    if (hiccup <= 0) return hiccup = roll < 0.55f ? 2.5f + 3 * roll : 14 + 26 * roll, Fit::Hiccup;
    return Fit::None;
}

int wakeTime(int now, float hours) {
    int minute = now / 100 * 60 + now % 100, end = minute < 240 ? 239 : 1439;
    if (now < 0 || now % 100 > 59 || minute >= 1440 || minute == 240) return -1;
    int then = std::min(minute + (int)(hours * 60), end);
    return then - minute < 45 ? -1 : then / 60 * 100 + then % 60;
}

float cashLost(float cash, float roll) {
    if (!(cash >= 20) || roll < 0.4f) return 0;
    return std::floor(std::min(cash * (0.04f + 0.14f * (roll - 0.4f) / 0.6f), 250.f));
}

float steerTo(float angle, float aim, float rate, float dt) {
    float most = 2 * rate * dt;
    return angle + std::clamp(aim - angle, -most, most);
}
}
