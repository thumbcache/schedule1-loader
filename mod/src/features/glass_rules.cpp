#include "glass_break.hpp"

namespace panes {
bool meets(const Flat& flat, const Pose& pose, bool both, Vec3 start, Vec3 way, float range, float& farness, cut::P& at) {
    Vec3 from = pose.in(start), dir = unturned(pose.turn, way);
    float slope = dot(dir, flat.n);
    if (std::fabs(slope) < 0.02f || (slope > 0 && !both)) return false;
    float t = dot(flat.origin - from, flat.n) / slope;
    at = flat.flatten(from + dir * t);
    if (!flat.tris.empty())
        for (int i = 0; i < 3; i++) {
            float height = flat.lift(at);
            t = (dot(flat.origin - from, flat.n) + height) / slope;
            at = flat.flatten(from + dir * t);
        }
    if (t < 0 || t > range || !cut::inside(flat.rim, at)) return false;
    farness = t;
    return true;
}

float toughness(const Site& site) {
    if (site.state == Boarded) return site.cover == 0 ? 0.9f : std::clamp(2.6f + 0.35f * std::fabs(cut::area(site.flat.rim)), 2.6f, 4.2f);
    float plain = std::clamp(0.55f + 0.6f * std::sqrt(std::max(cut::area(site.flat.rim), 0.f)), 0.6f, 2.2f);
    if (site.make == cut::Make::Tempered) return std::min(plain * 0.6f, 0.75f);
    return site.make == cut::Make::Laminated ? plain * 2.4f : plain;
}

bool strain(Site& site, cut::P at, float strength, bool shot) {
    if (site.state == Broken || strength <= 0 || !(site.pane->flags & Breakable)) return false;
    Hole hole{cut::settle(site.flat.rim, at), 0, 0, shot};
    squeeze(site.flat.rim, hole.at, hole.x, hole.y);
    if (site.state == Boarded) {
        site.strain += strength;
        if (site.strain < toughness(site)) return false;
        site.state = Broken, site.holes = {hole}, site.hit = hole.at;
        return true;
    }
    if (shot && site.make == cut::Make::Tempered) strength *= 2;
    for (auto& old : site.holes)
        if (cut::length(old.at - hole.at) < 0.22f) {
            strength *= 1.35f;
            break;
        }
    site.strain += strength;
    bool broken = site.strain >= toughness(site);
    if (!broken && site.holes.size() >= mostHoles) return false;
    if (site.holes.size() >= mostHoles) site.holes.pop_back();
    site.holes.push_back(hole);
    site.state = broken ? Broken : Cracked;
    site.hit = hole.at;
    return true;
}

bool sameHoles(const std::vector<Hole>& a, const std::vector<Hole>& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](auto& x, auto& y) { return x.x == y.x && x.y == y.y && x.shot == y.shot; });
}

float bulletStrength(float damage) { return std::clamp(damage / 75, 0.3f, 1.6f); }
float swingStrength(float damage, bool blunt) { return std::min(0.38f + damage / 58 + (blunt ? 0.25f : 0.f), 1.8f); }
float fistStrength(float power) { return 0.25f + 0.45f * std::clamp(power, 0.f, 1.f); }

float bumpStrength(float mass, float speed) {
    if (speed < 3.5f) return 0;
    float push = mass * speed;
    return push > 60 ? 6.f : push > 8 ? 1.6f : push > 1 ? 0.55f : 0;
}

Quat facing(Vec3 u, Vec3 v, Vec3 n) {
    float trace = u.x + v.y + n.z;
    if (trace > 0) {
        float s = std::sqrt(trace + 1) * 2;
        return {(v.z - n.y) / s, (n.x - u.z) / s, (u.y - v.x) / s, s / 4};
    }
    if (u.x > v.y && u.x > n.z) {
        float s = std::sqrt(1 + u.x - v.y - n.z) * 2;
        return {s / 4, (v.x + u.y) / s, (n.x + u.z) / s, (v.z - n.y) / s};
    }
    if (v.y > n.z) {
        float s = std::sqrt(1 + v.y - u.x - n.z) * 2;
        return {(v.x + u.y) / s, s / 4, (n.y + v.z) / s, (n.x - u.z) / s};
    }
    float s = std::sqrt(1 + n.z - u.x - v.y) * 2;
    return {(n.x + u.z) / s, (n.y + v.z) / s, s / 4, (u.y - v.x) / s};
}

static constexpr char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

std::string packNumber(int value, int count) {
    std::string out(count, 'A');
    for (int i = count - 1; i >= 0; i--) out[i] = digits[value & 63], value >>= 6;
    return out;
}

int readNumber(const std::string& text, size_t at, int count) {
    if (at + count > text.size()) return -1;
    int value = 0;
    for (int i = 0; i < count; i++) {
        size_t digit = std::string_view(digits, 64).find(text[at + i]);
        if (digit == std::string_view::npos) return -1;
        value = value << 6 | (int)digit;
    }
    return value;
}

std::string packMark(const Mark& m) {
    std::string out = m.thing ? "t" + packNumber(m.id, 4) + packNumber(m.pane, 1) : "s" + packNumber(m.id, 3);
    return out + packNumber(m.x, 1) + packNumber(m.y, 1) + m.state;
}

bool readMark(const std::string& text, size_t& at, Mark& m) {
    if (at >= text.size() || (text[at] != 's' && text[at] != 't')) return false;
    m.thing = text[at++] == 't';
    int wide = m.thing ? 4 : 3;
    m.id = readNumber(text, at, wide);
    at += wide;
    m.pane = m.thing ? readNumber(text, at++, 1) : 0;
    int x = readNumber(text, at, 1), y = readNumber(text, at + 1, 1);
    at += 2;
    if (m.id < 0 || m.pane < 0 || x < 0 || y < 0 || at >= text.size()) return false;
    m.x = (uint8_t)x, m.y = (uint8_t)y, m.state = text[at++];
    return true;
}

static void limits(const cut::Shape& rim, cut::P& low, cut::P& high) {
    low = high = rim[0];
    for (cut::P p : rim) low = {std::min(low.x, p.x), std::min(low.y, p.y)}, high = {std::max(high.x, p.x), std::max(high.y, p.y)};
}

void squeeze(const cut::Shape& rim, cut::P at, uint8_t& x, uint8_t& y) {
    cut::P low, high;
    limits(rim, low, high);
    auto part = [](float v, float a, float b) { return (uint8_t)std::clamp(std::lround((v - a) / std::max(b - a, 1e-4f) * 63), 0l, 63l); };
    x = part(at.x, low.x, high.x), y = part(at.y, low.y, high.y);
}

cut::P unsqueeze(const cut::Shape& rim, uint8_t x, uint8_t y) {
    cut::P low, high;
    limits(rim, low, high);
    return cut::settle(rim, {low.x + (high.x - low.x) * x / 63, low.y + (high.y - low.y) * y / 63});
}
}
