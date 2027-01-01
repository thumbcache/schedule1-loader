#include "places_core.hpp"
#include <algorithm>
#include <istream>
#include <sstream>

namespace places {
static Spot plus(Spot a, Spot b, float s = 1) { return {a.x + b.x * s, a.y + b.y * s, a.z + b.z * s}; }

static bool read(std::istream& s, Spot& v) { return bool(s >> v.x >> v.y >> v.z); }

static bool sane(Spot v) { return std::isfinite(v.x + v.y + v.z) && std::fabs(v.x) < 1000 && std::fabs(v.y) < 1000 && std::fabs(v.z) < 1000; }

static std::vector<std::string> split(const std::string& line, char by) {
    std::vector<std::string> out;
    std::istringstream s(line);
    for (std::string part; std::getline(s, part, by);) out.push_back(part);
    return out;
}

static bool head(const std::string& rest, Place& p) {
    auto parts = split(rest, '|');
    if (parts.size() != 3) return false;
    p.id = parts[0], p.name = parts[1];
    std::istringstream s(parts[2]);
    return read(s, p.at) && s >> p.yaw && sane(p.at);
}

static bool level(const std::string& rest, Place& p) {
    auto parts = split(rest, '|');
    if (parts.size() != 3 || p.levels.size() >= 4) return false;
    Level l{parts[0], std::strtof(parts[1].c_str(), nullptr), split(parts[2], ' ')};
    if (l.share <= 0 || l.share >= 1 || l.materials.empty()) return false;
    if (!p.levels.empty() && l.share >= p.levels.back().share) return false;
    p.levels.push_back(l);
    return true;
}

static bool solid(std::istream& s, Place& p) {
    Solid v;
    if (!read(s, v.at) || !read(s, v.size) || !(s >> v.turn.x >> v.turn.y >> v.turn.z >> v.turn.w)) return false;
    p.solids.push_back(v);
    return sane(v.at) && v.size.x > 0 && v.size.y > 0 && v.size.z > 0 && p.solids.size() < 400;
}

static bool lamp(std::istream& s, Place& p) {
    Lamp v;
    if (!read(s, v.at) || !read(s, v.way) || !(s >> v.range >> v.angle >> v.strength >> v.r >> v.g >> v.b)) return false;
    p.lamps.push_back(v);
    return p.lamps.size() <= 8;
}

static bool target(std::istream& s, Place& p) {
    Target v;
    if (!read(s, v.at) || !(s >> v.metres) || v.metres < 1) return false;
    p.targets.push_back(v);
    return p.targets.size() <= 32;
}

static bool bay(std::istream& s, Place& p) {
    Stand v;
    if (!read(s, v.at) || !(s >> v.yaw) || !sane(v.at)) return false;
    p.bays.push_back(v);
    return p.bays.size() <= 8;
}

static bool outline(std::istream& s, Place& p) {
    for (Spot v; s >> v.x >> v.z;) p.clear.push_back(v);
    return p.clear.size() >= 3;
}

static bool row(const std::string& word, const std::string& rest, Place& p) {
    std::istringstream s(rest);
    if (word == "place") return head(rest, p);
    if (word == "level") return level(rest, p);
    if (word == "solid") return solid(s, p);
    if (word == "light") return lamp(s, p);
    if (word == "target") return target(s, p);
    if (word == "bay") return bay(s, p);
    if (word == "clear") return outline(s, p);
    if (word == "fell") {
        Spot v;
        return s >> v.x >> v.z && sane(v) ? (p.fell.push_back(v), p.fell.size() <= 24) : false;
    }
    if (word == "button") return read(s, p.button.at) && read(s, p.button.size);
    if (word == "block") return read(s, p.block.at) && read(s, p.block.size);
    if (word == "sign") return read(s, p.sign);
    if (word == "safe") return read(s, p.safe);
    if (word == "stall") return bool(s >> p.stall[0] >> p.stall[1] >> p.stall[2] >> p.stall[3] >> p.stall[4]);
    if (word == "lane") return bool(s >> p.lane[0] >> p.lane[1] >> p.lane[2] >> p.lane[3]);
    return false;
}

bool parse(std::istream& in, Place& out) {
    Place p;
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        size_t gap = line.find(' ');
        if (gap == std::string::npos || !row(line.substr(0, gap), line.substr(gap + 1), p)) return false;
    }
    if (p.id.empty() || p.levels.empty() || p.solids.empty()) return false;
    out = p;
    return true;
}

static void axes(const Place& p, Spot& right, Spot& ahead) {
    float a = p.yaw * 0.01745329f;
    ahead = {std::sin(a), 0, std::cos(a)}, right = {std::cos(a), 0, -std::sin(a)};
}

Spot toWorld(const Place& p, Spot l) {
    Spot right, ahead;
    axes(p, right, ahead);
    return plus(plus(plus(p.at, right, l.x), ahead, l.z), {0, l.y, 0});
}

Spot wayToLocal(const Place& p, Spot d) {
    Spot right, ahead;
    axes(p, right, ahead);
    return {d.x * right.x + d.z * right.z, d.y, d.x * ahead.x + d.z * ahead.z};
}

Spot toLocal(const Place& p, Spot w) { return wayToLocal(p, plus(w, p.at, -1)); }

Turn turnOf(const Place& p) {
    float half = p.yaw * 0.00872665f;
    return {0, std::sin(half), 0, std::cos(half)};
}

bool within(const std::vector<Spot>& o, float u, float v) {
    bool in = false;
    for (size_t i = 0, j = o.size() - 1; i < o.size(); j = i++)
        if ((o[i].z > v) != (o[j].z > v) && u < (o[j].x - o[i].x) * (v - o[i].z) / (o[j].z - o[i].z) + o[i].x) in = !in;
    return in;
}

bool inStall(const Place& p, Spot l) {
    return l.x > p.stall[0] && l.x < p.stall[2] && l.z > p.stall[1] && l.z < p.stall[3] && l.y > p.stall[4] - 0.3f && l.y < p.stall[4] + 2.6f;
}

static Spot backTurned(Turn q, Spot v) {
    float x = -q.x, y = -q.y, z = -q.z, w = q.w;
    Spot t{2 * (y * v.z - z * v.y), 2 * (z * v.x - x * v.z), 2 * (x * v.y - y * v.x)};
    return {v.x + w * t.x + y * t.z - z * t.y, v.y + w * t.y + z * t.x - x * t.z, v.z + w * t.z + x * t.y - y * t.x};
}

static bool touches(const Solid& s, Spot feet) {
    for (float up : {0.4f, 0.9f, 1.4f}) {
        Spot l = backTurned(s.turn, plus({feet.x, feet.y + up, feet.z}, s.at, -1));
        if (std::fabs(l.x) < s.size.x / 2 + 0.25f && std::fabs(l.y) < s.size.y / 2 + 0.05f && std::fabs(l.z) < s.size.z / 2 + 0.25f) return true;
    }
    return false;
}

bool stuck(const Place& p, Spot feet, Spot& better) {
    auto free = [&](Spot at) { return std::none_of(p.solids.begin(), p.solids.end(), [&](const Solid& s) { return touches(s, at); }); };
    bool under = feet.x > p.stall[0] && feet.x < p.stall[2] && feet.z > p.stall[1] && feet.z < p.stall[3] && feet.y < p.stall[4] - 0.05f && feet.y > p.stall[4] - 2;
    if (!under && free(feet)) return false;
    Spot raised{feet.x, p.stall[4] + 0.05f, feet.z};
    better = under && free(raised) ? raised : p.safe;
    return true;
}

float plateMiss(const Target& t, Spot from, Spot way, float& distant) {
    distant = way.z > 1e-3f ? (t.at.z - from.z) / way.z : -1;
    if (distant <= 0) return 1e9f;
    float x = from.x + way.x * distant - t.at.x, y = from.y + way.y * distant - t.at.y;
    float side = std::max(0.f, std::fabs(x) - plateWide), above = std::max({0.f, y - plateHigh, -y});
    return std::sqrt(side * side + above * above);
}

int struck(const Place& p, const std::vector<bool>& up, Spot from, Spot way, float slack, float& distant) {
    int best = -1;
    for (size_t i = 0; i < p.targets.size() && i < up.size(); i++) {
        float d;
        if (up[i] && plateMiss(p.targets[i], from, way, d) <= slack && (best < 0 || d < distant)) best = (int)i, distant = d;
    }
    return best;
}

bool hushed(const Place& p, const std::vector<bool>& up, const Shot& s) {
    if (!s.gunshot || !s.mine || !s.paid || s.steered || !inStall(p, s.from)) return false;
    float distant;
    return struck(p, up, s.from, s.way, 0.35f, distant) >= 0;
}

int roll(uint32_t& seed, int n) {
    seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
    return n > 0 ? int(seed % uint32_t(n)) : 0;
}

void begin(Round& r, int targets, uint32_t seed) {
    int best = r.best;
    r = {};
    r.best = best, r.on = true, r.ready = readyTime, r.left = roundTime, r.seed = seed ? seed : 1;
    r.up.assign(targets, 0);
}

static void raise(Round& r) {
    int n = (int)r.up.size(), up = (int)std::count_if(r.up.begin(), r.up.end(), [](float t) { return t > 0; });
    if (up >= 3 || up >= n) return;
    int i = roll(r.seed, n);
    while (r.up[i] > 0) i = (i + 1) % n;
    r.up[i] = showTime, r.shown++;
}

bool step(Round& r, float dt) {
    if (!r.on) return false;
    if (r.ready > 0) return r.ready -= dt, false;
    for (float& t : r.up) t = std::max(0.f, t - dt);
    r.left -= dt, r.next -= dt;
    if (r.left <= 0) {
        r.on = false, r.last = r.score, r.best = std::max(r.best, r.score);
        return true;
    }
    if (r.next <= 0) raise(r), r.next = 0.5f + roll(r.seed, 60) / 100.f;
    return false;
}

int hit(Round& r, int i, int metres) {
    if (!r.on || i < 0 || i >= (int)r.up.size() || r.up[i] <= 0) return 0;
    int points = metres + (r.up[i] > showTime * 0.6f ? 5 : 0);
    r.up[i] = 0, r.score += points, r.hits++;
    return points;
}
}
