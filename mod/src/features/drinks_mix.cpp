#include "drinks.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace drinks {
const Bottle* bottleOf(const std::string& id) {
    for (auto& b : bottles())
        if (id == b.id) return &b;
    return nullptr;
}

const Recipe* cocktailOf(const std::string& id) {
    for (auto* list : {&recipes(), &houseMixes()})
        for (auto& r : *list)
            if (id == r.id) return &r;
    return nullptr;
}

float Mix::volume() const {
    float sum = 0;
    for (float a : amount) sum += a;
    return sum;
}
float Mix::room() const { return std::max(0.f, glassInfo[glass].room - volume() - (ice ? 0.4f : 0)); }

static bool matches(const Recipe& r, const Mix& m, float& off) {
    float need[PartCount] = {}, total = 0, wrong = 0;
    for (auto [part, amount] : r.parts) need[part] = amount, total += amount;
    for (int i = 0; i < PartCount; i++) {
        if (need[i] > 0 ? m.amount[i] < 0.2f : m.amount[i] > 0.2f) return false;
        wrong += std::fabs(m.amount[i] - need[i]);
    }
    off = wrong / total;
    return off <= 0.65f;
}

static bool has(const Mix& m, std::initializer_list<int> parts) {
    for (int p : parts)
        if (m.amount[p] > 0.2f) return true;
    return false;
}

static bool clashes(const Mix& m) {
    int kinds = 0;
    for (float a : m.amount) kinds += a > 0.2f;
    if (m.amount[CoffeeLiqueur] > 0.2f && has(m, {Lime, Juice, Cranberry, Tonic, Beer, Wine})) return true;
    if (m.amount[Beer] > 0.2f && has(m, {Juice, Cranberry, Syrup, Wine, Tonic})) return true;
    if (m.amount[Wine] > 0.2f && has(m, {Tonic, Lime})) return true;
    return kinds > 6;
}

static const Recipe* house(const char* id) { return cocktailOf(std::string("leet_mix_") + id); }

static const Recipe* styleOf(const Mix& m, float spirit) {
    float total = m.volume(), fizzy = m.amount[Cola] + m.amount[Tonic] + m.amount[Soda];
    if (clashes(m)) return house("bad");
    if (spirit < 0.05f) return house("soft");
    if (m.glass == Shot) return house("shot");
    if (m.amount[Beer] > total * 0.4f) return house("beer");
    if (m.amount[Wine] > total * 0.4f) return house("wine");
    if (m.amount[CoffeeLiqueur] > 0.4f) return house("coffee");
    if (m.amount[Lime] > 0.7f && fizzy < total * 0.4f) return house("sour");
    if (m.amount[Juice] + m.amount[Cranberry] > total * 0.3f) return house("fruit");
    return house(fizzy > total * 0.3f ? "fizz" : "strong");
}

static float finish(const Recipe& r, const Mix& m, std::string& note) {
    float lost = (1 - m.hand()) * 45;
    if (lost > 12) note = "Unsteady pouring cost you the most.";
    if (r.ice != m.ice) lost += r.ice ? 12 : 6, note = r.ice ? "It wanted ice." : "Better without ice.";
    if (r.glass != m.glass) lost += 10, note = std::string("It belongs in a ") + (r.glass == Highball ? "tall glass." : r.glass == Rocks ? "tumbler." : r.glass == Coupe ? "coupe." : r.glass == Pint ? "pint glass." : r.glass == Goblet ? "wine glass." : "shot glass.");
    if (r.method == None) return lost;
    if (m.method == None) lost += 18, note = r.method == Shake ? "It wanted a good shake." : "It wanted a stir.";
    else if (m.method != r.method) lost += 12, note = r.method == Shake ? "Shaken would have been better." : "Stirred would have been better.";
    if (m.method != None) lost += (1 - m.blend) * 22;
    return lost;
}

Result judge(const Mix& m) {
    Result out;
    float spirit = 0, off = 1;
    for (int i = 0; i < PartCount; i++) spirit += m.amount[i] * partInfo[i].proof;
    out.proof = std::clamp((int)std::lround(spirit * 40 / std::max(m.volume() + (m.ice ? 0.5f : 0), 0.5f)), 0, 60);
    for (auto& r : recipes()) {
        float now;
        if (matches(r, m, now) && now < off) off = now, out.recipe = &r, out.known = true;
    }
    float score = 100;
    if (out.known) {
        score -= off * 70;
        if (off > 0.2f) out.note = "Close. The amounts are a little off.";
        std::string note;
        score -= finish(*out.recipe, m, note);
        if (!note.empty()) out.note = note;
        if (score > 88) out.note = "Exactly right.";
    } else {
        out.recipe = styleOf(m, spirit);
        bool bad = out.recipe == house("bad");
        score = (bad ? 15 : 45) + m.hand() * (bad ? 5 : 18) + (m.method != None ? m.blend * 6 : 0);
        out.note = bad ? "Some things should never meet." : "Not on any card, but drinkable.";
    }
    out.quality = std::clamp((int)std::lround(score), 3, 100);
    out.sips = glassInfo[out.recipe->glass].sips;
    return out;
}

int packValue(const Result& r) { return r.sips + r.quality * 10 + r.proof * 10000; }
Served unpackValue(int value) {
    value = std::max(value, 0);
    return {value % 10, std::min(value / 10 % 1000, 100), std::min(value / 10000, 100)};
}

const char* qualityName(int q) { return q < 20 ? "Trash" : q < 42 ? "Poor" : q < 66 ? "Standard" : q < 87 ? "Premium" : "Heavenly"; }
const char* proofName(int p) { return p < 1 ? "No alcohol" : p < 8 ? "Light" : p < 16 ? "Medium" : p < 26 ? "Strong" : "Very strong"; }
float priceOf(const Recipe& r, int quality) { return std::max(1.f, std::round(r.price * (0.35f + quality / 100.f * 0.95f))); }

float tremor(float time, int seed) {
    float grow = std::min(0.45f + time * 0.4f, 1.4f);
    return grow * (0.7f * std::sin(time * 1.8f + seed) - 0.7f * std::sin((float)seed) + 0.35f * std::sin(time * 3.3f + seed * 2.f) - 0.35f * std::sin(seed * 2.f));
}

void stepPour(Pour& p, float dt, bool held, float offset, float room) {
    if (p.finished) return;
    if (held) p.begun = true, p.time += dt;
    if (!p.begun) return;
    float want = held ? 0.8f : 0;
    p.speed += (want - p.speed) * std::min(1.f, dt * (held ? 5 : 11));
    float flow = p.speed * dt, inside = std::fabs(offset) < 1 ? flow : 0;
    inside = std::min(inside, std::max(0.f, room - p.level));
    p.away = std::fabs(offset);
    p.level += inside, p.lost += flow - inside;
    if (!held && p.speed < 0.03f) p.finished = true;
}

float settled(const Pour& p) {
    float near = std::round(p.level * 2) / 2;
    return near > 0 && std::fabs(p.level - near) < 0.14f ? near : p.level;
}

float steadiness(const Pour& p) {
    float near = std::max(0.5f, std::round(p.level * 2) / 2), error = std::fabs(p.level - near);
    float exact = 1 - std::clamp((error - 0.04f) / 0.21f, 0.f, 1.f) * 0.75f;
    return exact * (1 - std::clamp(p.lost / std::max(p.level + p.lost, 0.1f) * 1.5f, 0.f, 1.f));
}

int costOf(const Pour& p) { return std::max(1, (int)std::ceil(p.level + p.lost - 0.2f)); }

void paceBand(Method method, float& low, float& high) {
    low = method == Shake ? 2.2f : 0.9f;
    high = method == Shake ? 4.2f : 1.8f;
}

void stepBlend(Blend& b, Method method, float pace, float dt) {
    float low, high;
    paceBand(method, low, high);
    b.even = pace >= low && pace <= high;
    if (pace < low * 0.35f || b.progress >= 1) return;
    float step = std::min(dt / 3.f, 1 - b.progress);
    b.progress += step;
    if (b.even) b.good += step;
}

float evenness(const Blend& b) { return b.progress > 0 ? std::clamp(b.good / b.progress, 0.f, 1.f) * std::min(1.f, b.progress / 0.95f) : 0; }

float strengthOf(const Bottle& b) { return b.abv * (b.part == Beer ? 0.15f / 4.8f : b.part == Wine ? 0.3f / 12.5f : 0.85f / 40); }

float abvOf(const std::string& id, int value) {
    if (const Bottle* b = bottleOf(id)) return b->abv;
    return cocktailOf(id) ? (float)unpackValue(value).proof : 0;
}

static std::string percent(float abv) {
    char text[24];
    snprintf(text, sizeof text, abv == std::floor(abv) ? "%.0f%% ABV" : "%.1f%% ABV", abv);
    return text;
}

substances::Dose doseOf(const std::string& id, int value) {
    using namespace substances;
    Dose d;
    d.item = id;
    if (const Bottle* b = bottleOf(id)) {
        d.kind = b->part == Beer ? Kind::Beer : b->part == Wine ? Kind::Wine : Kind::Spirit;
        d.way = d.kind == Kind::Spirit ? Way::Shot : Way::Drink;
        d.strength = strengthOf(*b);
    } else if (const Recipe* r = cocktailOf(id)) {
        d.kind = Kind::Cocktail;
        d.way = r->glass == Shot ? Way::Shot : Way::Drink;
        d.strength = std::clamp(unpackValue(value).proof / 45.f, 0.f, 1.f);
    }
    return d;
}

std::string detail(const std::string& id, int value) {
    if (const Bottle* b = bottleOf(id)) {
        const char* unit = b->part == Lime ? "squeezes" : b->part == Ice ? "scoops" : b->part == Beer ? "swallows" : "measures";
        return (b->abv > 0 ? percent(b->abv) + ", " : "") + std::to_string(value) + " of " + std::to_string(b->servings) + " " + unit + " left";
    }
    const Recipe* r = cocktailOf(id);
    if (!r) return "";
    Served s = unpackValue(value);
    return std::string(qualityName(s.quality)) + ", " + percent((float)s.proof);
}
}
