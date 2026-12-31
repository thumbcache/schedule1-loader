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

inline std::vector<Shape> shatter(const Shape& rim, P hit, uint32_t seed, int wanted) {
    Dice dice(seed);
    wanted = std::clamp(wanted, 6, 200);
    hit = settle(rim, hit);
    int rays = std::clamp((int)std::lround(std::sqrt(wanted * 2.2f)), 7, 18);
    int rings = std::clamp((int)std::lround(float(wanted) / rays), 2, 9);
    float farness = 0;
    for (P p : rim) farness = std::max(farness, length(p - hit));
    farness = farness * 1.45f + 0.01f;
    float close = std::min(0.045f, farness * 0.12f), turn = dice.unit() * 6.2831853f;
    std::vector<P> way(rays);
    std::vector<std::vector<float>> reach(rays, std::vector<float>(rings + 1));
    for (int i = 0; i < rays; i++) {
        float angle = turn + 6.2831853f * (i + dice.range(-0.32f, 0.32f)) / rays;
        way[i] = {std::cos(angle), std::sin(angle)};
        for (int j = 0; j <= rings; j++) {
            float at = float(j) + (j == 0 || j == rings ? 0.f : dice.range(-0.33f, 0.33f));
            reach[i][j] = close * std::pow(farness / close, at / rings);
        }
    }
    std::vector<Shape> out, parts = convex(rim);
    auto keep = [&](const Shape& cell) {
        for (auto& part : parts)
            if (Shape piece = clip(part, cell); !piece.empty()) out.push_back(std::move(piece));
    };
    for (int i = 0; i < rays; i++) {
        int k = (i + 1) % rays;
        keep({hit, hit + way[i] * reach[i][0], hit + way[k] * reach[k][0]});
        for (int j = 0; j < rings; j++) {
            P a = hit + way[i] * reach[i][j], b = hit + way[i] * reach[i][j + 1];
            P c = hit + way[k] * reach[k][j + 1], d = hit + way[k] * reach[k][j];
            float luck = dice.unit();
            if (j > 0 && luck < 0.22f) keep({a, b, c}), keep({a, c, d});
            else if (j > 0 && luck < 0.44f) keep({a, b, d}), keep({b, c, d});
            else keep({a, b, c, d});
        }
    }
    return out;
}

inline std::vector<Shape> teeth(const Shape& rim, P hit, uint32_t seed) {
    Dice dice(seed ^ 0x5bd1e995u);
    std::vector<Shape> out, parts = convex(rim);
    auto keep = [&](const Shape& tooth) {
        for (auto& part : parts)
            if (Shape piece = clip(part, tooth); !piece.empty()) out.push_back(std::move(piece));
    };
    float left = 1e30f, right = -1e30f, low = 1e30f, high = -1e30f;
    for (P p : rim) left = std::min(left, p.x), right = std::max(right, p.x), low = std::min(low, p.y), high = std::max(high, p.y);
    float room = std::min(right - left, high - low), most = std::min(0.17f, room * 0.24f);
    for (size_t i = 0; i < rim.size(); i++) {
        P a = rim[i], d = rim[(i + 1) % rim.size()] - a;
        float whole = length(d);
        if (whole < 1e-4f) continue;
        P along = d * (1 / whole), in{-along.y, along.x};
        for (float at = 0; at < whole - 1e-4f;) {
            float wide = std::min(dice.range(0.35f, 1.1f) * std::max(most, 0.03f), whole - at);
            if (whole - at - wide < 0.02f) wide = whole - at;
            float nearness = std::clamp(length(a + along * (at + wide / 2) - hit) / std::max(room, 0.05f), 0.15f, 1.f);
            float high = dice.unit() < 0.16f ? 0.004f : most * nearness * (0.12f + 0.88f * dice.unit() * dice.unit());
            P from = a + along * at, to = a + along * (at + wide);
            P tip = from + along * (wide * dice.range(-0.1f, 1.1f)) + in * high;
            P side = mix(from, to, dice.range(0.3f, 0.7f)) + in * (high * dice.range(0.2f, 0.55f));
            keep({from, to, tip});
            if (dice.unit() < 0.5f) keep({from, to, side});
            at += wide;
        }
    }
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

inline std::vector<Line> cracks(const Shape& rim, P hit, uint32_t seed, float reach) {
    Dice dice(seed ^ 0x1b873593u);
    std::vector<Line> out;
    hit = settle(rim, hit);
    int rays = 8 + int(dice.unit() * 5);
    std::vector<P> inner(rays), outer(rays);
    float turn = dice.unit() * 6.2831853f;
    for (int i = 0; i < rays; i++) {
        float angle = turn + 6.2831853f * (i + dice.range(-0.3f, 0.3f)) / rays;
        float whole = reach * (0.3f + 0.9f * dice.unit() * dice.unit() + (i % 3 ? 0.f : 0.35f));
        int steps = 3 + int(dice.unit() * 3);
        P at = hit;
        inner[i] = outer[i] = hit;
        for (int j = 0; j < steps; j++) {
            angle += dice.range(-0.22f, 0.22f);
            P to = at + P{std::cos(angle), std::sin(angle)} * (whole / steps);
            bool stop = stopAt(rim, at, to);
            out.push_back({at, to, 0.0042f * (1 - 0.8f * j / steps), 0.0042f * (1 - 0.8f * (j + 1) / steps)});
            at = to;
            if (j == 0) inner[i] = to;
            if (j <= 1) outer[i] = to;
            if (stop) break;
            if (j > 0 && dice.unit() < 0.3f) {
                float off = angle + (dice.unit() < 0.5f ? -1 : 1) * dice.range(0.4f, 0.9f);
                P twig = at + P{std::cos(off), std::sin(off)} * (whole / steps * dice.range(0.4f, 1.f));
                stopAt(rim, at, twig);
                out.push_back({at, twig, 0.0018f, 0.0006f});
            }
        }
    }
    for (int i = 0; i < rays; i++) {
        int k = (i + 1) % rays;
        if (dice.unit() < 0.75f) out.push_back({inner[i], inner[k], 0.0022f, 0.0022f});
        if (dice.unit() < 0.4f) out.push_back({outer[i], outer[k], 0.0014f, 0.0014f});
    }
    return out;
}

inline Shape bruise(P hit, uint32_t seed, float size) {
    Dice dice(seed ^ 0x85ebca6bu);
    Shape out;
    for (int i = 0; i < 9; i++) {
        float angle = 6.2831853f * (i + dice.range(-0.25f, 0.25f)) / 9;
        out.push_back(hit + P{std::cos(angle), std::sin(angle)} * (size * dice.range(0.55f, 1.f)));
    }
    return out;
}
}
