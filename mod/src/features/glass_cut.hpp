#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace cut {
struct P {
    float x = 0, y = 0;
    P operator+(P o) const { return {x + o.x, y + o.y}; }
    P operator-(P o) const { return {x - o.x, y - o.y}; }
    P operator*(float s) const { return {x * s, y * s}; }
};
using Shape = std::vector<P>;
struct Line { P a, b; float wa = 0, wb = 0; };

inline float dot(P a, P b) { return a.x * b.x + a.y * b.y; }
inline float cross(P a, P b) { return a.x * b.y - a.y * b.x; }
inline float length(P a) { return std::sqrt(dot(a, a)); }
inline P mix(P a, P b, float t) { return a + (b - a) * t; }

struct Dice {
    uint32_t state;
    explicit Dice(uint32_t seed) : state(seed * 2654435761u + 0x9e3779b9u) { if (!state) state = 1; }
    uint32_t next() {
        state ^= state << 13, state ^= state >> 17, state ^= state << 5;
        return state;
    }
    float unit() { return float(next() >> 8) / 16777216.f; }
    float range(float lo, float hi) { return lo + (hi - lo) * unit(); }
};

inline float area(const Shape& s) {
    float sum = 0;
    for (size_t i = 0; i < s.size(); i++) sum += cross(s[i], s[(i + 1) % s.size()]);
    return sum / 2;
}

inline P middle(const Shape& s) {
    P sum;
    float whole = 0;
    for (size_t i = 1; i + 1 < s.size(); i++) {
        float a = cross(s[i] - s[0], s[i + 1] - s[0]);
        sum = sum + (s[0] + s[i] + s[i + 1]) * (a / 3);
        whole += a;
    }
    if (std::fabs(whole) > 1e-9f) return sum * (1 / whole);
    for (P p : s) sum = sum + p;
    return s.empty() ? P{} : sum * (1.f / s.size());
}

inline bool inside(const Shape& s, P p) {
    bool in = false;
    for (size_t i = 0, j = s.size() - 1; i < s.size(); j = i++)
        if ((s[i].y > p.y) != (s[j].y > p.y) && p.x < (s[j].x - s[i].x) * (p.y - s[i].y) / (s[j].y - s[i].y) + s[i].x) in = !in;
    return in;
}

inline P onEdge(P a, P b, P p) {
    P d = b - a;
    float l = dot(d, d);
    return l < 1e-12f ? a : a + d * std::clamp(dot(p - a, d) / l, 0.f, 1.f);
}

inline P nearestEdge(const Shape& s, P p) {
    P best = p;
    float least = 1e30f;
    for (size_t i = 0; i < s.size(); i++) {
        P q = onEdge(s[i], s[(i + 1) % s.size()], p);
        if (float d = length(q - p); d < least) least = d, best = q;
    }
    return best;
}

inline Shape clip(const Shape& subject, const Shape& convex) {
    Shape out = subject;
    for (size_t i = 0; i < convex.size() && !out.empty(); i++) {
        P a = convex[i], d = convex[(i + 1) % convex.size()] - a;
        Shape in;
        in.swap(out);
        for (size_t k = 0; k < in.size(); k++) {
            P p = in[(k + in.size() - 1) % in.size()], q = in[k];
            float sp = cross(d, p - a), sq = cross(d, q - a);
            if ((sp < 0) != (sq < 0)) out.push_back(mix(p, q, sp / (sp - sq)));
            if (sq >= 0) out.push_back(q);
        }
    }
    Shape clean;
    for (P p : out)
        if (clean.empty() || length(p - clean.back()) > 1e-5f) clean.push_back(p);
    while (clean.size() > 1 && length(clean.front() - clean.back()) <= 1e-5f) clean.pop_back();
    return clean.size() < 3 || area(clean) < 1e-6f ? Shape{} : clean;
}

inline std::vector<int> triangulate(const Shape& s) {
    std::vector<int> left(s.size()), out;
    for (size_t i = 0; i < s.size(); i++) left[i] = (int)i;
    size_t stuck = 0;
    for (size_t i = 0; left.size() > 3 && stuck < left.size();) {
        size_t n = left.size();
        int a = left[(i + n - 1) % n], b = left[i % n], c = left[(i + 1) % n];
        float turn = cross(s[b] - s[a], s[c] - s[b]);
        bool ear = turn > -1e-9f;
        for (size_t k = 0; ear && turn > 1e-9f && k < n; k++) {
            int o = left[k];
            if (o == a || o == b || o == c) continue;
            P p = s[o];
            if (length(p - s[a]) < 1e-5f || length(p - s[b]) < 1e-5f || length(p - s[c]) < 1e-5f) continue;
            ear = !(cross(s[b] - s[a], p - s[a]) >= 0 && cross(s[c] - s[b], p - s[b]) >= 0 && cross(s[a] - s[c], p - s[c]) >= 0);
        }
        if (!ear) {
            i = (i + 1) % n, stuck++;
            continue;
        }
        if (turn > 1e-9f) out.insert(out.end(), {a, b, c});
        left.erase(left.begin() + (i % n));
        i = i % left.size(), stuck = 0;
    }
    for (size_t i = 1; i + 1 < left.size(); i++) out.insert(out.end(), {left[0], left[i], left[i + 1]});
    return out;
}

inline bool bulging(const Shape& s) {
    for (size_t i = 0, n = s.size(); i < n; i++) {
        P d = s[(i + 1) % n] - s[i], e = s[(i + 2) % n] - s[(i + 1) % n];
        if (cross(d, e) < -1e-6f) return false;
    }
    return s.size() > 2;
}

inline std::vector<Shape> convex(const Shape& s) {
    if (bulging(s)) return {s};
    std::vector<std::vector<int>> parts;
    auto t = triangulate(s);
    for (size_t i = 0; i < t.size(); i += 3) parts.push_back({t[i], t[i + 1], t[i + 2]});
    auto shape = [&](const std::vector<int>& part) {
        Shape out;
        for (int i : part) out.push_back(s[i]);
        return out;
    };
    auto join = [&](const std::vector<int>& a, const std::vector<int>& b) -> std::vector<int> {
        for (size_t i = 0; i < a.size(); i++)
            for (size_t k = 0; k < b.size(); k++) {
                if (a[i] != b[(k + 1) % b.size()] || a[(i + 1) % a.size()] != b[k]) continue;
                std::vector<int> out;
                for (size_t n = 1; n <= a.size(); n++) out.push_back(a[(i + n) % a.size()]);
                for (size_t n = 2; n < b.size(); n++) out.push_back(b[(k + n) % b.size()]);
                return out;
            }
        return {};
    };
    for (size_t i = 0; i < parts.size(); i++)
        for (size_t k = i + 1; k < parts.size();) {
            auto both = join(parts[i], parts[k]);
            if (both.empty() || !bulging(shape(both))) {
                k++;
                continue;
            }
            parts[i] = both;
            parts.erase(parts.begin() + k);
            k = i + 1;
        }
    std::vector<Shape> out;
    for (auto& part : parts) out.push_back(shape(part));
    return out;
}

inline P settle(const Shape& s, P hit) {
    if (inside(s, hit)) return hit;
    P edge = nearestEdge(s, hit), centre = middle(s);
    for (float t : {0.04f, 0.12f, 0.3f, 1.f})
        if (P p = mix(edge, centre, t); inside(s, p)) return p;
    Shape most;
    for (auto& part : convex(s))
        if (most.empty() || area(part) > area(most)) most = part;
    return middle(most);
}

inline Shape side(const Shape& s, P a, P d) {
    Shape out;
    auto add = [&](P p) {
        if (out.empty() || length(p - out.back()) > 1e-5f) out.push_back(p);
    };
    for (size_t k = 0; k < s.size(); k++) {
        P p = s[(k + s.size() - 1) % s.size()], q = s[k];
        float sp = cross(d, p - a), sq = cross(d, q - a);
        if ((sp < 0) != (sq < 0)) add(mix(p, q, sp / (sp - sq)));
        if (sq >= 0) add(q);
    }
    while (out.size() > 1 && length(out.front() - out.back()) <= 1e-5f) out.pop_back();
    return out.size() < 3 || area(out) < 1e-6f ? Shape{} : out;
}

struct Box {
    P low{1e30f, 1e30f}, high{-1e30f, -1e30f};
    explicit Box(const Shape& s) {
        for (P p : s) low = {std::min(low.x, p.x), std::min(low.y, p.y)}, high = {std::max(high.x, p.x), std::max(high.y, p.y)};
    }
    bool apart(const Box& o) const { return low.x > o.high.x || o.low.x > high.x || low.y > o.high.y || o.low.y > high.y; }
};

inline std::vector<Shape> without(const Shape& s, const Shape& hole) {
    if (Box(s).apart(Box(hole))) return {s};
    std::vector<Shape> out;
    Shape left = s;
    for (size_t i = 0; i < hole.size() && !left.empty(); i++) {
        P a = hole[i], d = hole[(i + 1) % hole.size()] - a;
        if (Shape beyond = side(left, a, d * -1); !beyond.empty()) out.push_back(std::move(beyond));
        left = side(left, a, d);
    }
    return left.empty() ? std::vector<Shape>{s} : out;
}

inline std::vector<Shape> without(const Shape& s, const std::vector<Shape>& holes) {
    std::vector<Shape> left = {s};
    Box whole(s);
    for (auto& hole : holes) {
        if (whole.apart(Box(hole))) continue;
        std::vector<Shape> next;
        for (auto& one : left)
            for (auto& rest : without(one, hole)) next.push_back(std::move(rest));
        left = std::move(next);
    }
    return left;
}

enum class Make { Plain, Tempered, Laminated };
struct Piece { Shape shape; int clump = 0; };
struct Break {
    std::vector<Shape> stay;
    std::vector<Piece> fall;
};

inline float roomOf(const Shape& rim) {
    Box box(rim);
    return std::min(box.high.x - box.low.x, box.high.y - box.low.y);
}

struct Walk {
    const Shape& rim;
    std::vector<float> sums;
    explicit Walk(const Shape& s) : rim(s), sums{0} {
        for (size_t i = 0; i < s.size(); i++) sums.push_back(sums.back() + length(s[(i + 1) % s.size()] - s[i]));
    }
    float whole() const { return sums.back(); }
    P at(float t) const {
        size_t i = 0;
        while (i + 1 < rim.size() && sums[i + 1] < t) i++;
        float l = sums[i + 1] - sums[i];
        return mix(rim[i], rim[(i + 1) % rim.size()], l < 1e-6f ? 0.f : std::clamp((t - sums[i]) / l, 0.f, 1.f));
    }
};

inline Shape tooth(const Walk& walk, float from, float to, float high, P hit, Dice& dice) {
    P a = walk.at(from), b = walk.at(to), chord = b - a;
    float wide = length(chord);
    if (wide < 1e-4f) return {};
    P in = P{-chord.y, chord.x} * (1 / wide), base = mix(a, b, dice.range(0.3f, 0.7f)), towards = hit - base;
    float away = length(towards);
    P lean = away > 1e-4f ? towards * (1 / away) : in;
    P way = in * 0.5f + lean * 0.5f;
    if (dot(way, in) < 0.3f) way = in;
    P tip = base + way * (high / std::max(length(way), 0.3f));
    float over = 1;
    P x = a - tip, y = b - tip;
    float under = cross(x, y);
    if (under < 1e-8f) return {};
    for (size_t i = 0; i < walk.rim.size(); i++) {
        if (walk.sums[i] <= from || walk.sums[i] >= to) continue;
        P v = walk.rim[i] - tip;
        over = std::max(over, cross(v, y) / under + cross(x, v) / under);
    }
    over = over * 1.02f + 0.01f;
    P left = tip + x * over, right = tip + y * over, edge = b - tip;
    float bulge = dice.range(0.03f, 0.12f), along = dice.range(0.35f, 0.7f);
    P shoulder = dice.unit() < 0.5f ? tip + edge * along + P{-edge.y, edge.x} * bulge : tip + x * along + P{x.y, -x.x} * bulge;
    bool after = cross(edge, shoulder - tip) > 0;
    Shape out = after ? Shape{left, right, shoulder, tip} : Shape{left, right, tip, shoulder};
    return bulging(out) ? out : Shape{left, right, tip};
}

inline std::vector<Shape> teeth(const Shape& rim, P hit, uint32_t seed, Make make = Make::Plain) {
    Dice dice(seed ^ 0x5bd1e995u);
    hit = settle(rim, hit);
    std::vector<Shape> out, parts = convex(rim);
    float room = roomOf(rim), most = std::clamp(room * 0.36f, 0.02f, 0.42f);
    if (make == Make::Tempered) most = std::min(room * 0.1f, 0.05f);
    Walk walk(rim);
    float step = std::max(most, walk.whole() / 60), start = 0;
    while (start < walk.whole() - 1e-4f) {
        float wide = std::min(step * dice.range(0.3f, 1.5f), walk.whole() - start);
        if (walk.whole() - start - wide < step * 0.15f) wide = walk.whole() - start;
        P middle = walk.at(start + wide / 2);
        float nearness = std::clamp(length(middle - hit) / std::max(room, 0.05f), 0.25f, 1.f), luck = dice.unit();
        float high = luck < 0.3f ? dice.range(0.004f, 0.012f) : most * nearness * (0.12f + 0.88f * std::pow(dice.unit(), 1.7f));
        high = std::min(high, wide * 2.4f);
        Shape one = tooth(walk, start, start + wide, high, hit, dice);
        if (!one.empty())
            for (auto& part : parts)
                if (Shape piece = clip(part, one); !piece.empty())
                    {
                    auto rests = without(piece, out);
                    for (auto& rest : rests) out.push_back(std::move(rest));
                }
        start += wide;
    }
    return out;
}

inline void divide(const Shape& s, float most, float along, int deep, Dice& dice, std::vector<Shape>& out) {
    if (deep == 0 || area(s) < most) {
        out.push_back(s);
        return;
    }
    float angle = dice.unit() < 0.65f ? along + dice.range(-0.5f, 0.5f) : dice.range(0, 6.2831853f);
    P d{std::cos(angle), std::sin(angle)}, a = mix(middle(s), s[dice.next() % s.size()], dice.range(0, 0.3f));
    for (float way : {1.f, -1.f})
        if (Shape half = side(s, a, d * way); !half.empty()) divide(half, most, along, deep - 1, dice, out);
}

inline std::vector<Shape> star(const Shape& rim, P hit, Dice& dice, int wanted) {
    int rays = std::clamp((int)std::lround(std::sqrt(wanted * 1.7f)), 7, 17);
    int rings = std::clamp((int)std::lround(wanted * 0.75f / rays), 2, 6);
    float farness = 0;
    for (P p : rim) farness = std::max(farness, length(p - hit));
    farness = farness * 1.5f + 0.01f;
    float close = std::min(0.04f, farness * 0.12f), turn = dice.unit() * 6.2831853f;
    std::vector<P> way(rays);
    for (int i = 0; i < rays; i++) {
        float angle = turn + 6.2831853f * (i + dice.range(-0.36f, 0.36f)) / rays;
        way[i] = {std::cos(angle), std::sin(angle)};
    }
    std::vector<Shape> out;
    for (int i = 0; i < rays; i++) {
        P u = way[i], v = way[(i + 1) % rays];
        int many = std::max(2, rings + int(dice.next() % 3) - 1);
        float lastU = 0, lastV = 0;
        for (int j = 0; j <= many; j++) {
            auto reach = [&](float luck) { return close * std::pow(farness / close, j == many ? 1.f : (j + luck) / many); };
            float nextU = reach(dice.range(-0.42f, 0.42f)), nextV = reach(dice.range(-0.42f, 0.42f));
            if (j == 0) out.push_back({hit, hit + u * nextU, hit + v * nextV});
            else out.push_back({hit + u * lastU, hit + u * nextU, hit + v * nextV, hit + v * lastV});
            lastU = nextU, lastV = nextV;
        }
    }
    return out;
}

template <class Drop> void crumble(const Shape& rim, P hit, Dice& dice, int wanted, int& clump, Drop&& drop) {
    Box box(rim);
    P span = box.high - box.low, centre = mix(box.low, box.high, 0.5f);
    float size = std::max(std::sqrt(area(rim) / wanted), 0.01f), angle = dice.range(0.2f, 1.3f), reach = length(span) / 2 + size;
    P u{std::cos(angle), std::sin(angle)}, v{-u.y, u.x};
    int half = std::min((int)std::ceil(reach / size) + 2, 40), many = half * 2 + 1;
    std::vector<P> seeds(many * many), cores;
    for (int y = 0; y < many; y++)
        for (int x = 0; x < many; x++) seeds[y * many + x] = centre + u * ((x - half + dice.range(-0.45f, 0.45f)) * size) + v * ((y - half + dice.range(-0.45f, 0.45f)) * size);
    for (int i = 0; i < std::max(4, wanted / 9); i++) cores.push_back({dice.range(box.low.x, box.high.x), dice.range(box.low.y, box.high.y)});
    std::vector<std::vector<Shape>> chunks(cores.size());
    float loose = std::max(length(span) * 0.12f, size * 1.5f);
    for (int y = 2; y + 2 < many; y++)
        for (int x = 2; x + 2 < many; x++) {
            P at = seeds[y * many + x];
            float wide = size * 2.5f, most = wide * 1.5f;
            if (at.x < box.low.x - wide || at.x > box.high.x + wide || at.y < box.low.y - wide || at.y > box.high.y + wide) continue;
            Shape cell = {at + P{-wide, -wide}, at + P{wide, -wide}, at + P{wide, wide}, at + P{-wide, wide}};
            static constexpr int order[] = {7, 11, 13, 17, 6, 8, 16, 18, 2, 10, 14, 22, 1, 3, 5, 9, 15, 19, 21, 23, 0, 4, 20, 24};
            for (int k : order) {
                P other = seeds[(y + k / 5 - 2) * many + x + k % 5 - 2], d = at - other;
                if (dot(d, d) > 4 * most * most) continue;
                cell = side(cell, mix(at, other, 0.5f), {d.y, -d.x});
                if (cell.empty()) break;
                most = 0;
                for (P p : cell) most = std::max(most, length(p - at));
            }
            if (cell.empty() || Box(cell).apart(box)) continue;
            size_t best = 0;
            for (size_t k = 1; k < cores.size(); k++)
                if (length(cores[k] - at) < length(cores[best] - at)) best = k;
            if (length(at - hit) < loose) drop(cell, true), clump++;
            else chunks[best].push_back(std::move(cell));
        }
    for (auto& chunk : chunks) {
        for (auto& cell : chunk) drop(cell, true);
        clump++;
    }
}

inline Break shatter(const Shape& rim, P hit, uint32_t seed, int wanted, Make make = Make::Plain) {
    Dice dice(seed);
    wanted = std::clamp(wanted, 6, 200);
    hit = settle(rim, hit);
    Break out;
    out.stay = teeth(rim, hit, seed, make);
    auto parts = convex(rim);
    float whole = area(rim), most = std::max(0.005f, whole / (wanted * 0.9f));
    int clump = 0;
    auto drop = [&](const Shape& cell, bool alone) {
        for (auto& part : parts) {
            Shape piece = clip(part, cell);
            if (piece.empty()) continue;
            for (auto& rest : without(piece, out.stay)) {
                P away = middle(rest) - hit;
                std::vector<Shape> bits;
                divide(rest, most, std::atan2(away.y, away.x), alone ? 0 : 3, dice, bits);
                for (auto& bit : bits) out.fall.push_back({std::move(bit), clump});
                if (!alone) clump++;
            }
        }
    };
    if (make == Make::Plain) {
        for (auto& cell : star(rim, hit, dice, wanted)) drop(cell, false);
        return out;
    }
    crumble(rim, hit, dice, std::clamp(wanted * 4, 24, 220), clump, drop);
    return out;
}

inline bool stopAt(const Shape& rim, P a, P& b) {
    float least = 1;
    for (size_t i = 0; i < rim.size(); i++) {
        P p = rim[i], e = rim[(i + 1) % rim.size()] - p, d = b - a;
        float under = cross(d, e);
        if (std::fabs(under) < 1e-12f) continue;
        float t = cross(p - a, e) / under, s = cross(p - a, d) / under;
        if (t > 1e-5f && t < least && s >= -1e-4f && s <= 1.0001f) least = t;
    }
    b = mix(a, b, least);
    return least < 1;
}

inline bool stopAt(const std::vector<Line>& before, P a, P& b) {
    float least = 1;
    P d = b - a;
    for (auto& l : before) {
        P e = l.b - l.a;
        float under = cross(d, e);
        if (std::fabs(under) < 1e-12f) continue;
        float t = cross(l.a - a, e) / under, s = cross(l.a - a, d) / under;
        if (t > 1e-3f && t < least && s >= 0 && s <= 1) least = t;
    }
    b = mix(a, b, least);
    return least < 1;
}

inline std::vector<Line> cracks(const Shape& rim, P hit, uint32_t seed, float reach, bool shot = true, const std::vector<Line>& before = {}) {
    Dice dice(seed ^ 0x1b873593u);
    std::vector<Line> out;
    hit = settle(rim, hit);
    int rays = (shot ? 8 : 11) + int(dice.unit() * 5);
    float wander = shot ? 0.13f : 0.2f, turn = dice.unit() * 6.2831853f, thick = 0.0046f;
    std::vector<std::vector<P>> path(rays);
    auto run = [&](P a, P& b, float wa, float wb) {
        bool stop = stopAt(rim, a, b);
        stop |= stopAt(before, a, b);
        out.push_back({a, b, wa, wb});
        return stop;
    };
    for (int i = 0; i < rays; i++) {
        float angle = turn + 6.2831853f * (i + dice.range(-0.34f, 0.34f)) / rays;
        float luck = dice.unit(), whole = reach * (0.3f + 0.75f * luck * luck + (i % 3 ? 0.f : 0.55f));
        int steps = 5 + int(dice.unit() * 3);
        P at = hit;
        for (int j = 0; j < steps; j++) {
            float part = float(j) / steps, next = float(j + 1) / steps;
            angle += dice.range(-wander, wander);
            P to = at + P{std::cos(angle), std::sin(angle)} * (whole * (std::pow(next, 1.6f) - std::pow(part, 1.6f)));
            bool stop = run(at, to, thick * std::pow(1 - part, 1.3f) + 0.0011f, thick * std::pow(1 - next, 1.3f) + 0.0011f);
            at = to;
            path[i].push_back(to);
            if (stop) break;
            if (j > 1 && dice.unit() < 0.34f) {
                float off = angle + (dice.unit() < 0.5f ? -1 : 1) * dice.range(0.3f, 0.75f);
                P twig = at + P{std::cos(off), std::sin(off)} * (whole * dice.range(0.1f, 0.3f));
                run(at, twig, 0.0022f, 0.0009f);
            }
        }
    }
    for (int i = 0; i < rays; i++) {
        auto &one = path[i], &two = path[(i + 1) % rays];
        size_t rings = std::min({one.size(), two.size(), size_t(shot ? 3 : 5)});
        for (size_t j = 0; j < rings; j++) {
            float chance = (shot ? 0.62f : 0.9f) - 0.14f * j;
            if (dice.unit() > chance) continue;
            P a = one[j], b = two[j], bend = mix(a, b, dice.range(0.35f, 0.65f));
            bend = bend + (bend - hit) * dice.range(0.02f, 0.12f);
            if (!inside(rim, bend)) bend = mix(a, b, 0.5f);
            if (!inside(rim, bend)) continue;
            float wide = 0.003f / (1 + 0.35f * j);
            if (!run(a, bend, wide, wide)) run(bend, b, wide, wide * 0.6f);
        }
    }
    return out;
}

inline Shape bruise(P hit, uint32_t seed, float size) {
    Dice dice(seed ^ 0x85ebca6bu);
    Shape out;
    for (int i = 0; i < 14; i++) {
        float angle = 6.2831853f * (i + dice.range(-0.25f, 0.25f)) / 14;
        out.push_back(hit + P{std::cos(angle), std::sin(angle)} * (size * (i % 2 ? dice.range(0.5f, 0.75f) : dice.range(0.7f, 1.f))));
    }
    return out;
}
}
