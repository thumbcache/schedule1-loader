#include "boards_cover.hpp"

namespace boards {
using cut::P, cut::Shape, cut::Dice;

struct Region { float x, y, w, h, wide, high; };
static constexpr float atlas = 2048, pad = 7;
static constexpr Region plywood{0, 0, 1024, 2048, 1.22f, 2.44f}, card{1024, 0, 1024, 1024, 1.2f, 1.2f}, tape{1024, 1664, 1024, 64, 0.8f, 0.05f};
static constexpr Region plyEdge{1024, 1792, 1024, 32, 1.2f, 0.018f}, cardEdge{1024, 1824, 1024, 32, 0.6f, 0.005f}, screw{1024, 1856, 128, 128, 0.0165f, 0.0165f};
static Region plank(int row) { return {1024, 1024.f + 128 * float(row % 5), 1024, 128, 2.4f, 0.19f}; }

struct Map {
    float u = 0, v = 0, ux = 0, uy = 0, vx = 0, vy = 0;
    std::array<float, 2> at(P p) const { return {(u + ux * p.x + uy * p.y) / atlas, 1 - (v + vx * p.x + vy * p.y) / atlas}; }
};

static void limits(const Shape& s, P& low, P& high) {
    low = high = s[0];
    for (P p : s) low = {std::min(low.x, p.x), std::min(low.y, p.y)}, high = {std::max(high.x, p.x), std::max(high.y, p.y)};
}

static P turned(P p, float angle) { return {p.x * std::cos(angle) - p.y * std::sin(angle), p.x * std::sin(angle) + p.y * std::cos(angle)}; }

static Map lay(const Region& r, const Shape& s, int quarter, float lean, Dice& dice) {
    float angle = quarter * 1.5707963f + lean;
    Shape seen;
    for (P p : s) seen.push_back(turned(p, angle));
    P low, high;
    limits(seen, low, high);
    float wide = high.x - low.x, tall = high.y - low.y, sx = std::min(r.w / r.wide, (r.w - 2 * pad) / std::max(wide, 1e-4f)), sy = std::min(r.h / r.high, (r.h - 2 * pad) / std::max(tall, 1e-4f));
    float left = r.x + pad + (r.w - 2 * pad - wide * sx) * dice.unit(), top = r.y + pad + (r.h - 2 * pad - tall * sy) * dice.unit();
    bool flipX = dice.unit() < 0.5f, flipY = dice.unit() < 0.5f;
    float mx = flipX ? -sx : sx, my = flipY ? -sy : sy, ox = flipX ? left + high.x * sx : left - low.x * sx, oy = flipY ? top + high.y * sy : top - low.y * sy;
    float c = std::cos(angle), d = std::sin(angle);
    return {ox, oy, mx * c, -mx * d, my * d, my * c};
}

using Bulge = std::function<float(P)>;
struct Maker {
    Piece piece;
    int add(P p, float z, Dot n, std::array<float, 2> uv) {
        piece.points.push_back({p.x, p.y, z}), piece.normals.push_back(n), piece.uv.push_back(uv);
        return (int)piece.points.size() - 1;
    }
    void face(const Shape& s, float z, const Map& map, bool back, const Bulge& bulge = {}) {
        int first = (int)piece.points.size();
        for (P p : s) {
            Dot n{0, 0, back ? -1.f : 1.f};
            float high = z;
            if (bulge) {
                float e = 0.02f, dx = (bulge({p.x + e, p.y}) - bulge({p.x - e, p.y})) / (2 * e), dy = (bulge({p.x, p.y + e}) - bulge({p.x, p.y - e})) / (2 * e), l = std::sqrt(1 + dx * dx + dy * dy);
                n = {-dx / l, -dy / l, 1 / l}, high += bulge(p);
            }
            add(p, high, n, map.at(p));
        }
        auto t = cut::triangulate(s);
        for (size_t i = 0; i + 2 < t.size(); i += 3) {
            int a = first + t[i], b = first + t[i + 1], c = first + t[i + 2];
            piece.tris.insert(piece.tris.end(), {a, back ? c : b, back ? b : c});
        }
    }
    void strip(int a, int b, int c, int d) { piece.tris.insert(piece.tris.end(), {a, b, c, c, b, d}); }
    void walls(const Shape& s, float low, float high, const Region& edge, const Bulge& bulge = {}) {
        float along = 0, scale = edge.w / edge.wide;
        for (size_t i = 0; i < s.size(); i++) {
            P a = s[i], b = s[(i + 1) % s.size()], d = b - a;
            float l = cut::length(d);
            if (l < 1e-5f) continue;
            Dot n{d.y / l, -d.x / l, 0};
            float room = edge.w - 2 * pad, whole = std::min(l * scale, room), from = std::fmod(along, std::max(room - whole, 1.f));
            auto uv = [&](float t, bool top) { return std::array<float, 2>{(edge.x + pad + from + whole * t) / atlas, 1 - (edge.y + (top ? 3 : edge.h - 3)) / atlas}; };
            float ha = high + (bulge ? bulge(a) : 0), hb = high + (bulge ? bulge(b) : 0);
            int p = add(a, low, n, uv(0, false)), q = add(b, low, n, uv(1, false)), r = add(a, ha, n, uv(0, true)), t = add(b, hb, n, uv(1, true));
            strip(p, q, r, t);
            along += l * scale;
        }
    }
    void plate(const Shape& s, float low, float high, float bevel, const Map& map, const Region& edge) {
        Shape inner = bevel > 0 && cut::bulging(s) ? widened(s, -bevel) : s;
        P a, b;
        limits(s, a, b);
        if (std::min(b.x - a.x, b.y - a.y) < 8 * bevel || cut::area(inner) < 0.5f * cut::area(s)) inner = s;
        bool cutEdge = inner.size() == s.size() && cut::length(inner[0] - s[0]) > 1e-5f;
        face(inner, high, map, false);
        face(s, low, map, true);
        walls(s, low, cutEdge ? high - bevel : high, edge);
        for (size_t i = 0; cutEdge && i < s.size(); i++) {
            size_t k = (i + 1) % s.size();
            P d = s[k] - s[i];
            float l = std::max(cut::length(d), 1e-5f);
            Dot n{d.y / l * 0.7071f, -d.x / l * 0.7071f, 0.7071f};
            int p = add(s[i], high - bevel, n, map.at(s[i])), q = add(s[k], high - bevel, n, map.at(s[k])), r = add(inner[i], high, n, map.at(inner[i])), t = add(inner[k], high, n, map.at(inner[k]));
            strip(p, q, r, t);
        }
    }
    void head(P at, float z, Dice& dice) {
        float turn = dice.range(0, 6.28f), size = 0.0068f;
        Shape ring;
        for (int i = 0; i < 8; i++) ring.push_back(at + P{std::cos(i * 0.7853982f), std::sin(i * 0.7853982f)} * size);
        float c = std::cos(turn) * screw.w / screw.wide, d = std::sin(turn) * screw.w / screw.wide, x = screw.x + screw.w / 2, y = screw.y + screw.h / 2;
        face(ring, z + 0.0009f, {x - c * at.x + d * at.y, y - d * at.x - c * at.y, c, -d, d, c}, false);
    }
    Piece done() {
        piece.low = piece.high = piece.points.empty() ? P{} : P{piece.points[0].x, piece.points[0].y};
        for (Dot p : piece.points) piece.low = {std::min(piece.low.x, p.x), std::min(piece.low.y, p.y)}, piece.high = {std::max(piece.high.x, p.x), std::max(piece.high.y, p.y)};
        return std::move(piece);
    }
};

Shape widened(const Shape& s, float by) {
    Shape out;
    size_t n = s.size();
    for (size_t i = 0; i < n; i++) {
        P a = s[i] - s[(i + n - 1) % n], b = s[(i + 1) % n] - s[i];
        float la = cut::length(a), lb = cut::length(b);
        P na = la > 1e-6f ? P{a.y / la, -a.x / la} : P{}, nb = lb > 1e-6f ? P{b.y / lb, -b.x / lb} : na;
        if (la <= 1e-6f) na = nb;
        P m = na + nb;
        float l = cut::length(m);
        if (l < 0.35f) out.push_back(s[i] + na * by), out.push_back(s[i] + nb * by);
        else out.push_back(s[i] + m * (std::min(2 / l, 1.6f) * by / l));
    }
    return out;
}

static Shape box(P middle, float wide, float tall, float lean) {
    Shape out;
    for (P c : {P{-wide / 2, -tall / 2}, P{wide / 2, -tall / 2}, P{wide / 2, tall / 2}, P{-wide / 2, tall / 2}}) out.push_back(middle + turned(c, lean));
    return out;
}
static Shape between(P a, P b, float wide) {
    P d = b - a;
    float l = std::max(cut::length(d), 1e-5f);
    P side{-d.y / l * wide / 2, d.x / l * wide / 2};
    return {a - side, b - side, b + side, a + side};
}

using Shapes = std::vector<Shape>;
static Shapes cutOut(const Shapes& parts, const Shape& cell) {
    Shapes out;
    for (auto& part : parts)
        if (Shape s = cut::clip(part, cell); !s.empty()) out.push_back(std::move(s));
    return out;
}
static Shape together(const Shapes& parts) {
    Shape all;
    for (auto& part : parts) all.insert(all.end(), part.begin(), part.end());
    return all;
}

struct Bench {
    Shape rim, room;
    Shapes parts;
    P low, high;
    Dice dice;
    std::vector<Piece> out;
    Bench(const Shape& r, float grow, uint32_t seed) : rim(r), room(widened(r, grow)), parts(cut::convex(room)), dice(seed) { limits(room, low, high); }
    float wide() const { return high.x - low.x; }
    float tall() const { return high.y - low.y; }
};

struct Tapes {
    Bench& b;
    Shapes edges;
    Bulge bulge;
    std::vector<std::pair<Shape, int>> laid;
    Tapes(Bench& bench, Bulge shape) : b(bench), edges(cut::convex(widened(bench.rim, overhang))), bulge(std::move(shape)) {}
    void put(P from, P to, float base) {
        P d = to - from;
        float l = cut::length(d), wide = b.dice.range(0.046f, 0.051f);
        if (l < 0.05f) return;
        d = d * (1 / l);
        P side{-d.y, d.x};
        Shape whole = between(from, to, wide);
        int layer = 0;
        for (auto& [other, at] : laid)
            if (!cut::clip(whole, other).empty()) layer = std::max(layer, at + 1);
        laid.push_back({whole, layer});
        float z = base + 0.0011f + 0.0004f * (float)std::min(layer, 9);
        Maker m;
        Map map = lay(tape, between({0, 0}, {std::min(l, tape.wide * 1.6f), 0}, wide), 0, 0, b.dice);
        int row = b.dice.unit() < 0.5f ? 0 : 64, steps = std::max(1, (int)std::ceil(l / 0.08f));
        float span = std::min(l, tape.wide * 1.6f);
        auto jag = [&](Shape& s, float at, bool back) {
            static constexpr int teeth = 9;
            for (int i = 0; i <= teeth; i++) {
                float t = float(back ? teeth - i : i) / teeth - 0.5f;
                s.push_back(from + d * (at + (i % 2 ? 0.0022f : 0) * (back ? -1 : 1) + b.dice.range(-0.0006f, 0.0006f)) + side * (t * wide));
            }
        };
        for (int i = 0; i < steps; i++) {
            float x0 = l * float(i) / float(steps), x1 = l * float(i + 1) / float(steps);
            Shape s;
            if (i) s.push_back(from + d * x0 + side * (wide / 2)), s.push_back(from + d * x0 - side * (wide / 2));
            else jag(s, x0, true);
            if (i + 1 < steps) s.push_back(from + d * x1 - side * (wide / 2)), s.push_back(from + d * x1 + side * (wide / 2));
            else jag(s, x1, false);
            for (auto& part : edges) {
                Shape bit = cut::clip(s, part);
                if (bit.empty()) continue;
                int first = (int)m.piece.points.size();
                m.face(bit, z, map, false, bulge);
                for (size_t k = 0; k < bit.size(); k++) {
                    P q = bit[k] - from;
                    auto uv = map.at({cut::dot(q, d) * span / l, cut::dot(q, side)});
                    uv[1] -= (float)row / atlas;
                    m.piece.uv[first + k] = uv;
                }
            }
        }
        if (!m.piece.points.empty()) b.out.push_back(m.done());
    }
    void around(float base) {
        const Shape& rim = b.rim;
        size_t n = rim.size(), start = 0;
        auto bend = [&](size_t i) {
            P a = rim[i % n] - rim[(i + n - 1) % n], c = rim[(i + 1) % n] - rim[i % n];
            return std::fabs(std::atan2(cut::cross(a, c), cut::dot(a, c)));
        };
        for (size_t i = 0; i < n; i++)
            if (bend(i) > bend(start)) start = i;
        for (size_t i = 0; i < n;) {
            P a = rim[(start + i) % n];
            float sum = 0;
            size_t k = i + 1;
            while (k < n && sum + bend(start + k) < 0.3f) sum += bend(start + k), k++;
            P c = rim[(start + k) % n], d = c - a;
            float l = cut::length(d);
            i = k;
            if (l < 0.06f) continue;
            d = d * (1 / l);
            P in{-d.y, d.x};
            auto strip = [&](float from, float to) {
                float lean = b.dice.range(-0.008f, 0.008f) * std::min(1.f, (to - from) * 2), deep = b.dice.range(0.007f, 0.02f);
                put(a + d * from + in * (deep + lean), a + d * to + in * (deep - lean), base);
            };
            bool sloppy = b.dice.unit() < 0.4f;
            float early = b.dice.range(-0.004f, sloppy ? 0.16f * l : 0.02f), late = l - b.dice.range(-0.004f, sloppy ? 0.16f * l : 0.02f);
            if (l > 0.9f) {
                float middle = l * b.dice.range(0.3f, 0.7f);
                strip(early, middle + b.dice.range(0.03f, 0.08f)), strip(middle, late);
            } else strip(early, late);
        }
    }
};

static P edgePoint(const Shape& s, P from, float angle) {
    P way{std::cos(angle), std::sin(angle)}, best = from;
    float most = 0;
    for (size_t i = 0; i < s.size(); i++) {
        P a = s[i], d = s[(i + 1) % s.size()] - a;
        float whole = cut::cross(way, d);
        if (std::fabs(whole) < 1e-7f) continue;
        float t = cut::cross(a - from, d) / whole, k = cut::cross(a - from, way) / whole;
        if (k >= 0 && k <= 1 && t > most) most = t, best = from + way * t;
    }
    return best;
}

static void cardboard(Bench& b) {
    static constexpr float thick = 0.0038f, base = 0.001f;
    int across = std::max(1, (int)std::ceil((b.wide() - 0.05f) / 1.14f)), rows = std::max(1, (int)std::ceil((b.tall() - 0.05f) / 1.14f));
    if (across * rows == 1 && b.wide() * b.tall() > 0.45f && b.dice.unit() < 0.45f) (b.wide() > b.tall() ? across : rows)++;
    std::vector<float> xs{b.low.x}, ys{b.low.y};
    auto cuts = [&](std::vector<float>& at, float low, float high, int count) {
        float each = (high - low) / (float)count, loose = std::min(0.14f * each, count > 1 ? std::max(0.f, 1.14f - each) * 0.5f + 0.02f : 0.f);
        for (int i = 1; i < count; i++) at.push_back(low + each * (float)i + b.dice.range(-loose, loose));
        at.push_back(high);
    };
    cuts(xs, b.low.x, b.high.x, across), cuts(ys, b.low.y, b.high.y, rows);
    float a1 = b.dice.range(0, 6.28f), a2 = b.dice.range(0, 6.28f), k1 = b.dice.range(3, 4.6f), k2 = b.dice.range(3.2f, 5), size = std::min(0.0018f, 0.006f * std::min(b.wide(), b.tall())), calm = std::clamp(0.4f * std::min(b.wide(), b.tall()), 0.03f, 0.2f);
    Bulge bulge = [=, rim = b.rim](P p) {
        float in = std::min(cut::length(cut::nearestEdge(rim, p) - p) / calm, 1.f);
        if (!cut::inside(rim, p)) in = 0;
        return size * in * in * (3 - 2 * in) * (std::sin(p.x * k1 + p.y * 0.8f + a1) * std::sin(p.y * k2 - p.x * 0.6f + a2) + 1);
    };
    float top = 0;
    for (int i = 0; i < across; i++)
        for (int k = 0; k < rows; k++) {
            float layer = base + 0.0041f * float(i % 2 + 2 * (k % 2)), lap = 0.022f;
            Shape cell{{i ? xs[i] - lap : b.low.x - 1, k ? ys[k] - lap : b.low.y - 1}, {i + 1 < across ? xs[i + 1] + lap : b.high.x + 1, k ? ys[k] - lap : b.low.y - 1},
                       {i + 1 < across ? xs[i + 1] + lap : b.high.x + 1, k + 1 < rows ? ys[k + 1] + lap : b.high.y + 1}, {i ? xs[i] - lap : b.low.x - 1, k + 1 < rows ? ys[k + 1] + lap : b.high.y + 1}};
            float lean = across * rows > 1 ? b.dice.range(-0.011f, 0.011f) : 0;
            P middle{(xs[i] + xs[i + 1]) / 2, (ys[k] + ys[k + 1]) / 2};
            for (P& p : cell) p = middle + turned(p - middle, lean);
            Shapes pieces = cutOut(b.parts, cell);
            if (pieces.empty()) continue;
            Maker m;
            Shape all = together(pieces);
            Map map = lay(card, all, (int)(b.dice.unit() * 4), b.dice.range(-0.03f, 0.03f), b.dice);
            P low, high;
            limits(all, low, high);
            int nx = std::max(1, (int)std::ceil((high.x - low.x) / 0.1f)), ny = std::max(1, (int)std::ceil((high.y - low.y) / 0.1f));
            float sx = (high.x - low.x) / (float)nx, sy = (high.y - low.y) / (float)ny;
            for (int x = 0; x < nx; x++)
                for (int y = 0; y < ny; y++) {
                    for (auto& tile : cutOut(pieces, box({low.x + sx * ((float)x + 0.5f), low.y + sy * ((float)y + 0.5f)}, sx * 1.0002f, sy * 1.0002f, 0))) m.face(tile, layer + thick, map, false, bulge);
                }
            for (auto& s : pieces) m.face(s, layer, map, true), m.walls(s, layer, layer + thick, cardEdge, bulge);
            top = std::max(top, layer + thick);
            b.out.push_back(m.done());
        }
    Tapes tapes(b, bulge);
    tapes.around(top);
    Shape inner = widened(b.rim, 0.004f);
    auto line = [&](P at, float angle) { tapes.put(edgePoint(inner, at, angle + 3.1415927f), edgePoint(inner, at, angle), top); };
    P middle{(b.low.x + b.high.x) / 2, (b.low.y + b.high.y) / 2};
    for (int i = 1; i < across; i++) line({xs[i] + b.dice.range(-0.004f, 0.004f), middle.y}, 1.5707963f + b.dice.range(-0.008f, 0.008f));
    for (int k = 1; k < rows; k++) line({middle.x, ys[k] + b.dice.range(-0.004f, 0.004f)}, b.dice.range(-0.008f, 0.008f));
    float mood = b.dice.unit(), slope = std::atan2(b.tall(), b.wide());
    P off = middle + P{b.wide() * b.dice.range(-0.12f, 0.12f), b.tall() * b.dice.range(-0.12f, 0.12f)};
    if (std::min(b.wide(), b.tall()) < 0.26f) return;
    if (mood < 0.3f) line(off, slope + b.dice.range(-0.12f, 0.12f)), line(off, -slope + b.dice.range(-0.12f, 0.12f));
    else if (mood < 0.55f) line(off, b.dice.range(-0.07f, 0.07f));
    else if (mood < 0.75f) line(off, 1.5707963f + b.dice.range(-0.07f, 0.07f));
    if (b.dice.unit() < 0.4f) {
        P at = off + P{b.wide() * b.dice.range(-0.2f, 0.2f), b.tall() * b.dice.range(-0.2f, 0.2f)};
        float angle = b.dice.range(0, 3.14f), reach = std::min(b.wide(), b.tall()) * b.dice.range(0.12f, 0.2f);
        P d = P{std::cos(angle), std::sin(angle)} * reach;
        tapes.put(at - d, at + d, top);
    }
}

static void screwsAlong(Maker& m, const Shape& s, P a, P c, float inset, float z, Dice& dice) {
    P d = c - a;
    float l = cut::length(d);
    if (l < 0.1f) return;
    d = d * (1 / l);
    P in{-d.y, d.x};
    int count = std::max(2, (int)std::lround(l / dice.range(0.3f, 0.42f)) + 1);
    float from = std::min(0.05f, l * 0.2f);
    for (int i = 0; i < count; i++) {
        float t = from + (l - 2 * from) * float(i) / float(count - 1) + dice.range(-0.018f, 0.018f);
        P at = a + d * t + in * (inset + dice.range(-0.007f, 0.007f));
        if (cut::inside(s, at) && cut::length(cut::nearestEdge(s, at) - at) > 0.011f) m.head(at, z, dice);
    }
}

static void lath(Bench& b, P from, P to, float wide, float low, float thick, bool screws) {
    Shapes pieces = cutOut(b.parts, between(from, to, wide));
    if (pieces.empty()) return;
    Shape all = together(pieces);
    Maker m;
    P d = to - from;
    float angle = std::atan2(d.y, d.x), l = cut::length(d);
    Map map = lay(plank((int)(b.dice.unit() * 5)), all, 0, -angle, b.dice);
    for (auto& s : pieces) m.plate(s, low, low + thick, pieces.size() > 1 ? 0 : 0.0016f, map, plyEdge);
    d = d * (1 / std::max(l, 1e-4f));
    P side{-d.y, d.x};
    for (auto& s : pieces) {
        if (!screws) break;
        float first = 1e9f, last = -1e9f;
        for (P p : s) first = std::min(first, cut::dot(p - from, d)), last = std::max(last, cut::dot(p - from, d));
        auto pair = [&](float t) {
            for (float k : {-1.f, 1.f}) {
                P at = from + d * (t + b.dice.range(-0.008f, 0.008f)) + side * (k * wide * b.dice.range(0.2f, 0.3f));
                if (cut::inside(s, at) && cut::length(cut::nearestEdge(s, at) - at) > 0.01f) m.head(at, low + thick, b.dice);
            }
        };
        float in = std::min(0.035f, (last - first) * 0.2f);
        pair(first + in + b.dice.range(0, 0.02f)), pair(last - in - b.dice.range(0, 0.02f));
        if (last - first > 1.7f) pair((first + last) / 2 + b.dice.range(-0.1f, 0.1f));
    }
    b.out.push_back(m.done());
}

static void sheets(Bench& b) {
    static constexpr float thick = 0.012f, base = 0.004f;
    bool lying = b.tall() <= 1.22f && b.wide() > 1.22f;
    float wide = lying ? 2.44f : 1.22f, tall = lying ? 1.22f : 2.44f, lift = 0;
    auto split = [&](float low, float high, float most) {
        std::vector<float> at;
        at.reserve(size_t((high - low) / most * 2) + 4);
        at.push_back(low);
        float whole = high - low;
        if (whole > most) {
            float first = whole < 2 * most ? b.dice.range(std::max(0.3f, whole - most), std::min(most, whole - 0.3f)) : most * b.dice.range(0.45f, 1);
            at.push_back(low + first);
            while (high - at.back() > most) at.push_back(high - at.back() - most < 0.25f ? at.back() + most - 0.27f : at.back() + most);
        }
        at.push_back(high);
        return at;
    };
    auto ys = split(b.low.y, b.high.y, tall);
    for (size_t k = 0; k + 1 < ys.size(); k++) {
        auto xs = split(b.low.x, b.high.x, wide);
        float y0 = k ? ys[k] : b.low.y - 1, y1 = k + 2 < ys.size() ? ys[k + 1] : b.high.y + 1;
        std::vector<float> leans;
        for (size_t i = 0; i < xs.size(); i++) leans.push_back(b.dice.range(-0.006f, 0.006f));
        float centre = (std::max(y0, b.low.y) + std::min(y1, b.high.y)) / 2;
        auto seam = [&](size_t i, float y) { return xs[i] + leans[i] * (y - centre); };
        for (size_t i = 0; i + 1 < xs.size(); i++) {
            bool first = i == 0, last = i + 2 == xs.size();
            float gap = 0.0016f, g0 = k ? gap : 0, g1 = k + 2 < ys.size() ? gap : 0;
            Shape cell{{first ? b.low.x - 1 : seam(i, y0) + gap, y0 + g0}, {last ? b.high.x + 1 : seam(i + 1, y0) - gap, y0 + g0}, {last ? b.high.x + 1 : seam(i + 1, y1) - gap, y1 - g1}, {first ? b.low.x - 1 : seam(i, y1) + gap, y1 - g1}};
            Shapes pieces = cutOut(b.parts, cell);
            if (pieces.empty()) continue;
            Maker m;
            lift = b.dice.range(0, 0.002f);
            Map map = lay(plywood, together(pieces), lying ? 1 : 0, b.dice.range(-0.012f, 0.012f), b.dice);
            for (auto& s : pieces) {
                m.plate(s, base, base + thick + lift, pieces.size() > 1 ? 0 : 0.0012f, map, plyEdge);
                for (size_t c = 0; c < s.size(); c++) screwsAlong(m, s, s[c], s[(c + 1) % s.size()], b.dice.range(0.02f, 0.032f), base + thick + lift, b.dice);
            }
            b.out.push_back(m.done());
            if (!last) {
                P from{seam(i + 1, std::max(y0, b.low.y)), std::max(y0, b.low.y)}, to{seam(i + 1, std::min(y1, b.high.y)), std::min(y1, b.high.y)};
                lath(b, from, to, 0.09f, -0.006f, 0.0095f, false);
                if (b.dice.unit() < 0.3f) lath(b, from, to, b.dice.range(0.06f, 0.085f), base + thick + 0.0022f, 0.016f, true);
            }
        }
        if (k + 2 < ys.size()) lath(b, {b.low.x, ys[k + 1]}, {b.high.x, ys[k + 1]}, 0.09f, -0.0062f, 0.0096f, false);
    }
    if (b.wide() > 0.9f && b.wide() < 3.4f && b.dice.unit() < 0.35f) {
        float y = b.low.y + b.tall() * b.dice.range(0.35f, 0.65f), tilt = b.wide() * b.dice.range(-0.03f, 0.03f);
        lath(b, {b.low.x, y - tilt}, {b.high.x, y + tilt}, b.dice.range(0.085f, 0.13f), base + thick + 0.019f, 0.018f, true);
    }
}

static void planks(Bench& b) {
    static constexpr float back = 0.004f, thick = 0.019f;
    {
        Maker m;
        Map front = lay(plywood, b.room, b.wide() > b.tall() ? 1 : 0, 0, b.dice), rear = lay(plywood, b.room, b.wide() > b.tall() ? 1 : 0, 0, b.dice);
        for (auto& s : b.parts) m.face(s, back, front, false), m.face(s, 0.001f, rear, true), m.walls(s, 0.001f, back, plyEdge);
        b.out.push_back(m.done());
    }
    bool upright = b.wide() < 2.4f && b.dice.unit() < 0.22f;
    float across = upright ? b.tall() : b.wide(), stack = upright ? b.wide() : b.tall();
    auto at = [&](float along, float up) { return upright ? P{b.low.x + up, b.high.y - along} : P{b.low.x + along, b.low.y + up}; };
    float up = -b.dice.range(0, 0.05f);
    for (int row = 0; up < stack; row++) {
        float wide = b.dice.range(0.128f, 0.182f), gap = b.dice.range(0.004f, 0.017f), tilt = b.dice.range(-1, 1) * std::min(0.009f, across * 0.012f), low = back + 0.0002f + 0.0021f * float(row % 2) + b.dice.range(0, 0.0016f);
        if (up + wide > stack - 0.05f) wide = std::min(0.19f, stack - up + 0.01f);
        float middle = up + wide / 2, from = b.dice.range(0, 0.012f), to = across - b.dice.range(0, 0.012f);
        if (up + wide > 0.012f && wide > 0.012f) {
            auto run = [&](float s, float e) { lath(b, at(s, middle - tilt + 2 * tilt * s / across), at(e, middle - tilt + 2 * tilt * e / across), wide, low, thick, true); };
            if (across > 2.35f) {
                float joint = b.dice.range(std::max(0.4f, across - 2.35f * std::floor(across / 2.35f + 0.6f)), std::min(2.35f, across - 0.4f)), last = from;
                while (to - last > 2.35f || last == from) {
                    float next = last == from ? joint : last + 2.35f;
                    if (next > to - 0.2f) break;
                    run(last, next - 0.0012f), last = next;
                }
                run(last, to);
            } else run(from, to);
        }
        up += wide + gap;
    }
    if (across < 2.3f && std::min(across, stack) > 0.7f && b.dice.unit() < 0.45f) {
        P middle{(b.low.x + b.high.x) / 2 + b.wide() * b.dice.range(-0.08f, 0.08f), (b.low.y + b.high.y) / 2 + b.tall() * b.dice.range(-0.12f, 0.12f)};
        float angle = b.dice.range(0.12f, 0.6f) * (b.dice.unit() < 0.5f ? -1.f : 1.f) + (upright ? 1.5707963f : 0);
        Shape inner = widened(b.rim, -0.006f);
        lath(b, edgePoint(inner, middle, angle + 3.1415927f), edgePoint(inner, middle, angle), b.dice.range(0.1f, 0.15f), back + 0.0036f + thick, thick, true);
    }
}

bool sliver(const Shape& rim) {
    float around = 0;
    for (size_t i = 0; i < rim.size(); i++) around += cut::length(rim[(i + 1) % rim.size()] - rim[i]);
    return std::fabs(cut::area(rim)) < 0.02f * around;
}

Stuff stuffFor(const Shape& rim, bool door, uint32_t seed) {
    P low, high;
    limits(rim, low, high);
    float least = std::min(high.x - low.x, high.y - low.y), most = std::max(high.x - low.x, high.y - low.y);
    Dice dice(seed ^ 0x51ed27u);
    if (door || cut::area(rim) < 0.62f || least < 0.42f) return Stuff::Cardboard;
    if (cut::area(rim) < 1.15f && dice.unit() < 0.35f) return Stuff::Cardboard;
    if (most > 4.7f || !cut::bulging(rim)) return Stuff::Plywood;
    return dice.unit() < 0.55f ? Stuff::Plywood : Stuff::Planks;
}

Cover coverOf(const Shape& rim, P up, bool door, uint32_t seed) { return coverOf(rim, up, stuffFor(rim, door, seed), seed); }

Cover coverOf(const Shape& rim, P up, Stuff stuff, uint32_t seed) {
    float l = cut::length(up);
    up = l > 1e-3f ? up * (1 / l) : P{0, 1};
    P right{up.y, -up.x};
    Shape level;
    for (P p : rim)
        if (P q{cut::dot(p, right), cut::dot(p, up)}; level.empty() || cut::length(q - level.back()) > 1e-4f) level.push_back(q);
    while (level.size() > 3 && cut::length(level.front() - level.back()) <= 1e-4f) level.pop_back();
    if (cut::area(level) < 0) std::reverse(level.begin(), level.end());
    Bench b(level, stuff == Stuff::Cardboard ? 0.004f : 0.003f, seed);
    if (stuff == Stuff::Cardboard) cardboard(b);
    if (stuff == Stuff::Plywood) sheets(b);
    if (stuff == Stuff::Planks) planks(b);
    for (auto& piece : b.out) {
        for (Dot& p : piece.points) p = {right.x * p.x + up.x * p.y, right.y * p.x + up.y * p.y, p.z};
        for (Dot& p : piece.normals) p = {right.x * p.x + up.x * p.y, right.y * p.x + up.y * p.y, p.z};
    }
    return {stuff, up, std::move(b.out)};
}
}
