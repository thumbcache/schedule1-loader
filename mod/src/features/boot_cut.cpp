#include "boot_core.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <tuple>

namespace boot {
using Face = std::vector<Corner>;
constexpr float skinDeep = 0.022f, recess = 0.06f;
struct Plane { V n; float d; float at(V p) const { return use::dot(n, p) + d; } };
static std::vector<Plane> region(const Lid& l) {
    float tall = l.high.y - l.low.y, in = l.high.x - l.slim, size = std::hypot(tall, in);
    V right{-tall / size, -in / size, 0}, left{tall / size, -in / size, 0};
    return {{right, -use::dot(right, {l.high.x, l.low.y, 0})}, {left, -use::dot(left, {l.low.x, l.low.y, 0})}, {{0, 1, 0}, -l.low.y}, {{0, -1, 0}, l.high.y}, {{0, 0, -1}, l.high.z}};
}

static void add(Shape& s, size_t part, const std::vector<Corner>& face) {
    if (face.size() < 3) return;
    int first = (int)s.corners.size();
    s.corners.insert(s.corners.end(), face.begin(), face.end());
    for (int i = 2; i < (int)face.size(); i++)
        for (int k : {0, i - 1, i}) s.parts[part].push_back(first + k);
}

static void both(Shape& s, Face face, V want) {
    V flat = use::cross(face[1].at - face[0].at, face[2].at - face[0].at);
    if (face.size() > 3) flat = flat + use::cross(face[2].at - face[0].at, face[3].at - face[0].at);
    if (use::length(flat) < 1e-9f) return;
    if (use::dot(flat, want) < 0) std::reverse(face.begin(), face.end());
    add(s, 0, face);
    std::reverse(face.begin(), face.end());
    for (auto& c : face) c.normal = c.normal * -1.f;
    add(s, 0, face);
}
static void quad(Shape& s, V a, V b, V c, V d, V want) {
    V n = use::unit(want);
    float size = use::length(b - a) * 3, tall = use::length(d - a) * 3;
    both(s, {{a, n, 0, 0}, {b, n, size, 0}, {c, n, size, tall}, {d, n, 0, tall}}, want);
}

static Corner mix(const Corner& a, const Corner& b, float t) {
    V n = a.normal + (b.normal - a.normal) * t;
    return {a.at + (b.at - a.at) * t, use::unit(n, a.normal), a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t};
}

static std::vector<int> groups(const Shape& s) {
    std::map<std::tuple<int, int, int>, int> seen;
    std::vector<int> to(s.corners.size());
    for (int i = 0; i < (int)to.size(); i++) {
        V p = s.corners[(size_t)i].at;
        to[(size_t)i] = seen.emplace(std::make_tuple((int)std::lround(p.x * 2000), (int)std::lround(p.y * 2000), (int)std::lround(p.z * 2000)), i).first->second;
    }
    auto top = [&](int i) {
        while (to[(size_t)i] != i) i = to[(size_t)i] = to[(size_t)to[(size_t)i]];
        return i;
    };
    for (auto& part : s.parts)
        for (size_t i = 0; i + 2 < part.size(); i += 3) to[(size_t)top(part[i])] = top(part[i + 1]), to[(size_t)top(part[i + 1])] = top(part[i + 2]);
    for (int i = 0; i < (int)to.size(); i++) to[(size_t)i] = top(i);
    return to;
}

using Field = std::function<float(V)>;
static void part(const Face& face, const Field& field, Face& in, Face& off) {
    for (size_t k = 0; k < face.size(); k++) {
        const Corner &a = face[k], &b = face[(k + 1) % face.size()];
        float da = field(a.at), db = field(b.at);
        (da >= 0 ? in : off).push_back(a);
        if ((da >= 0) != (db >= 0)) in.push_back(mix(a, b, da / (da - db))), off.push_back(in.back());
    }
}
static Face inside(Face face, const std::vector<Plane>& planes, std::vector<Face>& rest) {
    for (auto& p : planes) {
        Face in, off;
        part(face, [&](V at) { return p.at(at); }, in, off);
        if (off.size() > 2) rest.push_back(off);
        face = in;
        if (face.size() < 3) return {};
    }
    return face;
}

struct Tri { V a, b, c; bool clear = false; };
static float hit(const Tri& t, V from, V way) {
    V e = t.b - t.a, g = t.c - t.a, h = use::cross(way, g);
    float det = use::dot(e, h);
    if (std::fabs(det) < 1e-9f) return -1;
    V s = from - t.a, q = use::cross(s, e);
    float u = use::dot(s, h) / det, v = use::dot(way, q) / det;
    return u < -1e-3f || v < -1e-3f || u + v > 1.001f ? -1 : use::dot(g, q) / det;
}
struct Near { float y, z, wide; int tri; };
struct Skin {
    std::vector<Tri> all;
    std::vector<Near> column[64];
    static int cell(float x) { return std::clamp((int)std::floor((x + 1.6f) * 20), 0, 63); }
    void take(const Tri& t) {
        V mid = (t.a + t.b + t.c) * (1 / 3.f);
        auto far_ = [&](V p) { return std::hypot(p.y - mid.y, p.z - mid.z); };
        Near n{mid.y, mid.z, std::max({far_(t.a), far_(t.b), far_(t.c)}) * 1.01f + 0.001f, (int)all.size()};
        all.push_back(t);
        int last = cell(std::max({t.a.x, t.b.x, t.c.x}) + 0.002f);
        for (int i = cell(std::min({t.a.x, t.b.x, t.c.x}) - 0.002f); i <= last; i++) column[i].push_back(n);
    }
    float ray(V from, V way, bool* clear = nullptr) const {
        float best = 1e9f;
        float long_ = std::hypot(way.y, way.z);
        for (auto& n : column[cell(from.x)]) {
            if (std::fabs((n.y - from.y) * way.z - (n.z - from.z) * way.y) > n.wide * long_) continue;
            const Tri& t = all[(size_t)n.tri];
            if (float d = hit(t, from, way); d > 0 && d < best) {
                best = d;
                if (clear) *clear = t.clear;
            }
        }
        return best;
    }
};

struct Box {
    V low{9, 9, 9}, high{-9, -9, -9};
    void take(V p) { low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)}, high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)}; }
};

static bool under(const std::vector<Plane>& planes, V p, float slack) {
    return std::all_of(planes.begin(), planes.end(), [&](auto& q) { return q.at(p) >= -slack; });
}

enum class Side { Cut, Lid, Body, Wing, Strut };
static std::map<int, Side> sort(const Shape& whole, const std::vector<int>& group, const std::vector<Plane>& planes, V pivot, Hang hang) {
    std::map<int, Box> boxes;
    for (size_t i = 0; i < group.size(); i++) boxes[group[i]].take(whole.corners[i].at);
    std::map<int, Side> out;
    for (auto& [id, b] : boxes) {
        V size = b.high - b.low, mid = (b.low + b.high) * 0.5f;
        bool wing = size.x > 0.6f && size.y < 0.4f && size.z < 0.5f && std::fabs(mid.x) < 0.05f && b.high.y > pivot.y + 0.05f && mid.z < pivot.z - 0.25f;
        bool all = under(planes, b.low, 0.02f) && under(planes, b.high, 0.02f) && under(planes, {b.low.x, b.high.y, b.low.z}, 0.02f), near_ = b.high.y > planes[2].d * -1 && b.low.z < planes[4].d;
        out[id] = wing && under(planes, {0, mid.y, mid.z}, 0.05f) ? Side::Wing : all ? Side::Lid : near_ ? Side::Cut : Side::Body;
    }
    std::set<int> wings, wheels;
    for (auto& [id, b] : boxes) {
        V size = b.high - b.low;
        if (out[id] == Side::Wing) wings.insert(id);
        if (hang == Hang::Right && size.x > 0.5f && size.y > 0.5f && size.z < 0.4f && b.low.z < pivot.z - 0.15f && std::fabs(size.x - size.y) < 0.1f) wheels.insert(id);
    }
    for (auto& [id, b] : boxes)
        for (int wheel : wheels) {
            const Box& w = boxes[wheel];
            constexpr float near_ = 0.04f;
            bool in = b.low.x > w.low.x - near_ && b.high.x < w.high.x + near_ && b.low.y > w.low.y - near_ && b.high.y < w.high.y + near_ && b.low.z > w.low.z - near_ && b.high.z < w.high.z + near_;
            if (in) out[id] = Side::Wing;
        }
    for (auto& [id, b] : boxes)
        for (auto& [other, w] : boxes) {
            V mid = (b.low + b.high) * 0.5f, size = b.high - b.low;
            bool touches = mid.x > w.low.x - 0.1f && mid.x < w.high.x + 0.1f && mid.y > w.low.y - 0.25f && mid.z > w.low.z - 0.15f && mid.z < w.high.z + 0.15f;
            if (wings.count(other) && out[id] != Side::Wing && use::length(size) < 0.9f && b.high.y > pivot.y && touches) out[id] = under({planes[0], planes[1]}, mid, 0) ? Side::Strut : Side::Wing;
        }
    return out;
}

static float halfAt(const Lid& l, float y) { return l.high.x + (l.slim - l.high.x) * use::clamp01((y - l.low.y) / (l.high.y - l.low.y)); }

struct Sheet {
    static constexpr int wide = 41;
    const Lid& l;
    bool round;
    std::vector<float> key, edge, face, pane;
    int tall() const { return (int)key.size(); }
    size_t cell(int i, int j) const { return (size_t)(j * wide + i); }
    static float across(int i) { return (float)i / (wide - 1) * 2 - 1; }
    V way(float k) const { return round ? V{0, std::cos(k), -std::sin(k)} : V{0, 0, -1}; }
    V at(float u, float k, float r) const {
        V p = V{0, round ? l.low.y : k, l.high.z} + way(k) * r;
        return {u * halfAt(l, p.y), p.y, p.z};
    }
    V skin(int i, int j) const { return at(across(i), key[(size_t)j], edge[cell(i, j)]); }
    V back(int i, int j) const { return at(across(i), key[(size_t)j], face[cell(i, j)]); }
    float reach(V p) const { return round ? std::hypot(p.y - l.low.y, l.high.z - p.z) : l.high.z - p.z; }
    float read(const std::vector<float>& from, V p) const {
        float k = round ? std::atan2(l.high.z - p.z, p.y - l.low.y) : p.y, u = (use::clamp01(p.x / halfAt(l, p.y) * 0.5f + 0.5f)) * (wide - 1);
        int j = std::clamp((int)(std::upper_bound(key.begin(), key.end(), k) - key.begin()) - 1, 0, tall() - 2), i = std::min((int)u, wide - 2);
        float v = use::clamp01((k - key[(size_t)j]) / (key[(size_t)j + 1] - key[(size_t)j])), w = u - (float)i;
        auto row = [&](int n) { return from[cell(i, n)] * (1 - w) + from[cell(i + 1, n)] * w; };
        return row(j) * (1 - v) + row(j + 1) * v;
    }
};

static float castAt(const Sheet& s, const Skin& skin, float u, float k, float r, bool inner, bool& clear) {
    for (int again = 0; again < (s.round ? 4 : 1); again++) {
        V from = s.at(u, k, r), way = s.way(k);
        from.y = (s.round ? s.l.low.y : k) + way.y * 3.5f, from.z = s.l.high.z + way.z * 3.5f;
        if (inner) from.z = s.l.high.z;
        float d = skin.ray(from, inner ? way : way * -1.f, &clear);
        r = d > 1e8f ? 0 : inner ? d : std::max(0.f, 3.5f - d);
    }
    return r;
}

static void look(Sheet& s, const Skin& skin, bool inner) {
    s.edge.assign((size_t)(s.tall() * Sheet::wide), 0), s.pane = s.edge;
    for (int j = 0; j < s.tall(); j++)
        for (int i = 0; i < Sheet::wide; i++) {
            bool clear = false;
            s.edge[s.cell(i, j)] = castAt(s, skin, Sheet::across(i), s.key[(size_t)j], j ? s.edge[s.cell(i, j - 1)] : 0.3f, inner, clear);
        }
    for (int j = 0; j < s.tall(); j++)
        for (int i = 0; i < Sheet::wide; i++)
            for (int n = 0; n < 9; n++) {
                float u = std::clamp(Sheet::across(i) + (float)(n % 3 - 1) * 0.0166f, -1.f, 1.f);
                int next = std::clamp(j + n / 3 - 1, 0, s.tall() - 1);
                float k = s.key[(size_t)j] + (s.key[(size_t)next] - s.key[(size_t)j]) / 3;
                bool clear = false;
                castAt(s, skin, u, k, s.edge[s.cell(i, j)], inner, clear), s.pane[s.cell(i, j)] += clear / 9.f;
            }
}

static float middle(const Sheet& s, const std::vector<float>& from, int i, int j, int w, int h) {
    std::vector<float> all;
    for (int y = std::max(0, j - h); y <= std::min(s.tall() - 1, j + h); y++)
        for (int x = std::max(0, i - w); x <= std::min(Sheet::wide - 1, i + w); x++) all.push_back(from[s.cell(x, y)]);
    std::nth_element(all.begin(), all.begin() + (long)all.size() / 2, all.end());
    return all[all.size() / 2];
}

static void carried(std::vector<float>& line) {
    constexpr float jump = 0.045f;
    constexpr size_t longest = 9;
    for (size_t i = 3; i < line.size(); i++) {
        float slope = std::clamp((line[i - 1] - line[i - 3]) / 2, -0.03f, 0.f), from = line[i - 1];
        if (line[i] >= from + slope - jump) continue;
        size_t end = i;
        while (end < line.size() && line[end] < from + slope * (float)(end - i + 1) - jump) end++;
        if (end - i > (end < line.size() ? 4 : longest)) continue;
        for (size_t k = i; k < end; k++) line[k] = from + (end < line.size() ? (line[end] - from) * (float)(k - i + 1) / (float)(end - i + 1) : slope * (float)(k - i + 1));
        i = end;
    }
}

static void mended(Sheet& s) {
    std::vector<float> was = s.edge;
    for (int j = 0; j < s.tall(); j++)
        for (int i = 0; i < Sheet::wide; i++) s.edge[s.cell(i, j)] = std::max(was[s.cell(i, j)], middle(s, was, i, j, 2, 2) - 0.02f);
    for (int j = 0; j < s.tall(); j++)
        for (int way : {-1, 1}) {
            std::vector<float> line;
            for (int i = Sheet::wide / 2; i >= 0 && i < Sheet::wide; i += way) line.push_back(s.edge[s.cell(i, j)]);
            carried(line);
            for (size_t n = 0; n < line.size(); n++) s.edge[s.cell(Sheet::wide / 2 + way * (int)n, j)] = line[n];
        }
    int turn = 0;
    while (turn + 1 < s.tall() && s.key[(size_t)turn] < 0.7854f) turn++;
    for (int i = 0; i < Sheet::wide; i++)
        for (int way : {-1, 1}) {
            auto part = [&](int j) { float k = s.key[(size_t)j]; return way < 0 ? std::cos(k) : std::sin(k); };
            std::vector<float> line;
            for (int j = turn; j >= 0 && j < s.tall(); j += way) line.push_back(s.edge[s.cell(i, j)] * part(j));
            carried(line);
            for (size_t n = 0; n < line.size(); n++) s.edge[s.cell(i, turn + way * (int)n)] = line[n] / part(turn + way * (int)n);
        }
}

static void bridged(Sheet& s) {
    constexpr int n = Sheet::wide;
    for (int j = 0; j < s.tall(); j++) {
        float* row = &s.edge[s.cell(0, j)];
        std::vector<int> top;
        for (int i = 0; i < n; i++) {
            while (top.size() > 1) {
                int a = top[top.size() - 2], b = top.back();
                if (row[b] - row[a] > (row[i] - row[a]) * (float)(b - a) / (float)(i - a)) break;
                top.pop_back();
            }
            top.push_back(i);
        }
        for (size_t k = 1; k < top.size(); k++)
            for (int i = top[k - 1]; i < top[k]; i++) row[i] = std::max(row[i], row[top[k - 1]] + (row[top[k]] - row[top[k - 1]]) * (float)(i - top[k - 1]) / (float)(top[k] - top[k - 1]) - recess);
    }
}

static void blur(const Sheet& s, std::vector<float>& field, bool least) {
    std::vector<float> was = field;
    for (int j = 0; j < s.tall(); j++)
        for (int i = 0; i < Sheet::wide; i++) {
            float sum = 0, low = 9;
            int count = 0;
            for (int y = std::max(0, j - 1); y <= std::min(s.tall() - 1, j + 1); y++)
                for (int x = std::max(0, i - 1); x <= std::min(Sheet::wide - 1, i + 1); x++) sum += was[s.cell(x, y)], low = std::min(low, was[s.cell(x, y)]), count++;
            field[s.cell(i, j)] = least ? low : sum / (float)count;
        }
}

static void level(Sheet& s) {
    float n = 0, ys = 0, rs = 0, yy = 0, yr = 0;
    for (int j = 0; j < s.tall(); j++) {
        std::vector<float> row(s.edge.begin() + (long)s.cell(0, j), s.edge.begin() + (long)s.cell(0, j) + Sheet::wide);
        std::sort(row.begin(), row.end());
        float r = row[row.size() / 4], y = s.key[(size_t)j];
        n++, ys += y, rs += r, yy += y * y, yr += y * r;
    }
    float slope = (n * yr - ys * rs) / std::max(n * yy - ys * ys, 1e-6f), base = (rs - slope * ys) / n;
    s.face = s.edge;
    for (int j = 0; j < s.tall(); j++)
        for (int i = 0; i < Sheet::wide; i++) {
            float r = std::max(0.01f, base + slope * s.key[(size_t)j] - skinDeep * 2);
            s.face[s.cell(i, j)] = r, s.edge[s.cell(i, j)] = std::clamp(s.edge[s.cell(i, j)], r + skinDeep, r + skinDeep * 3);
        }
}

static Sheet sheetOf(const Lid& l, const Skin& skin, V pivot) {
    Sheet s{l, l.hang == Hang::Up, {}, {}, {}, {}};
    float high = s.round ? std::max(0.1f, pivot.y - l.low.y) : l.high.y - l.low.y, rear = skin.ray({0, l.low.y + 0.01f, -4}, {0, 0, 1}) - 4, deep = s.round ? std::max(0.1f, l.high.z - rear) : 0;
    int steps = std::clamp((int)((high + deep) / 0.028f), 12, 72);
    for (int k = 0; k <= steps; k++) {
        float way = (high + deep) * (float)k / (float)steps;
        s.key.push_back(!s.round ? l.low.y + way : k == steps ? 1.5707963f : way < deep ? std::atan2(way, high) : std::atan2(deep, high + deep - way));
    }
    if (l.hang == Hang::Down) {
        look(s, skin, true);
        std::vector<float> in = s.edge;
        look(s, skin, false), s.face = in;
        return s;
    }
    look(s, skin, false);
    if (!s.round) level(s);
    else {
        mended(s), bridged(s), s.face = s.edge, blur(s, s.face, true), blur(s, s.face, false), blur(s, s.face, false);
        for (size_t i = 0; i < s.face.size(); i++) s.face[i] = std::max(0.01f, std::min(s.face[i], s.edge[i]) - skinDeep);
    }
    blur(s, s.pane, false);
    return s;
}

static V normalAt(const Sheet& s, int i, int j) {
    V a = s.back(std::max(0, i - 1), j), b = s.back(std::min(Sheet::wide - 1, i + 1), j), c = s.back(i, std::max(0, j - 1)), d = s.back(i, std::min(s.tall() - 1, j + 1));
    V n = use::unit(use::cross(b - a, d - c), {0, -1, 0});
    return use::dot(n, s.way(s.key[(size_t)j])) > 0 ? n * -1.f : n;
}

static void lineLid(Shape& out, const Sheet& s) {
    for (int j = 0; j + 1 < s.tall(); j++)
        for (int i = 0; i + 1 < Sheet::wide; i++) {
            auto corner = [&](int x, int y) { V p = s.back(x, y); return Corner{p, normalAt(s, x, y), p.x * 3, (p.y - p.z) * 3}; };
            Face cell{corner(i, j), corner(i + 1, j), corner(i + 1, j + 1), corner(i, j + 1)}, in, off;
            V want = s.way(s.key[(size_t)j]) * -1.f;
            part(cell, [&](V p) { return 0.5f - s.read(s.pane, p); }, in, off);
            if (in.size() > 2) both(out, in, want);
            if (in.size() < 3 || off.size() < 3) continue;
            for (size_t k = 0; k < in.size(); k++) {
                V a = in[k].at, b = in[(k + 1) % in.size()].at, up = s.way(s.key[(size_t)j]) * skinDeep;
                if (std::fabs(s.read(s.pane, a) - 0.5f) < 1e-3f && std::fabs(s.read(s.pane, b) - 0.5f) < 1e-3f) quad(out, a, b, b + up, a + up, use::unit(use::cross(b - a, up), {1, 0, 0}));
            }
        }
}

static void edges(const Sheet& s, const std::function<void(V, V, V, V, V)>& strip) {
    int last = s.tall() - 1;
    for (int i : {0, Sheet::wide - 1})
        for (int j = 0; j < last; j++) strip(s.skin(i, j), s.skin(i, j + 1), s.back(i, j + 1), s.back(i, j), {i ? 1.f : -1.f, 0, 0});
    for (int j : {0, last})
        for (int i = 0; i + 1 < Sheet::wide; i++) strip(s.skin(i, j), s.skin(i + 1, j), s.back(i + 1, j), s.back(i, j), s.round ? j ? V{0, -1, 0} : V{0, 0, 1} : V{0, j ? 1.f : -1.f, 0});
}

struct Hold {
    float wide = 0, floor = 0, rear = 0, corner = 0, front = 0, roof = 0;
    float bend() const { return wide * 0.6f; }
    float wall(float x) const { return rear + (corner - rear) * use::clamp01((std::fabs(x) - bend()) / (wide - bend())); }
};
static Hold holdOf(const Lid& l, V pivot, const Skin& skin, const Sheet& s) {
    Hold h{l.high.x, l.floor.y, -9, -9, l.high.z + 0.28f, l.hang == Hang::Right ? l.high.y - 0.1f : pivot.y - 0.05f};
    if (!s.round) return h.rear = h.corner = s.back(0, 0).z + 0.01f, h;
    std::vector<std::pair<float, float>> all;
    for (int i = -10; i <= 10; i++)
        for (float y = h.floor + 0.03f; y < l.low.y; y += 0.04f)
            if (float x = (float)i * 0.1f * h.wide, d = skin.ray({x, y, -4}, {0, 0, 1}); d < 1e8f) all.push_back({d - 4, std::fabs(x)});
    if (all.empty()) all.push_back({l.high.z - 0.6f, 0.f});
    std::sort(all.begin(), all.end());
    float mid = all[all.size() / 2].first;
    for (auto [z, x] : all)
        if (z < mid + 0.24f) (x <= h.bend() + 0.01f ? h.rear : h.corner) = z;
    h.rear = std::max(h.rear, mid) + 0.03f, h.corner = std::max(h.corner + 0.03f, h.rear);
    return h;
}
static std::vector<std::vector<Plane>> rooms(const Lid& l, const Hold& h) {
    std::vector<Plane> under_{{{1, 0, 0}, h.wide}, {{-1, 0, 0}, h.wide}, {{0, 1, 0}, -h.floor}, {{0, -1, 0}, l.low.y}, {{0, 0, 1}, -h.rear}, {{0, 0, -1}, h.front}}, ahead = region(l);
    for (float side : {-1.f, 1.f}) {
        V n = use::unit(V{side * (h.rear - h.corner), 0, h.wide - h.bend()});
        under_.push_back({n, -use::dot(n, {side * h.bend(), 0, h.rear})});
    }
    ahead[3].d = h.roof, ahead[4] = {{0, 0, 1}, -l.high.z}, ahead.push_back({{0, 0, -1}, h.front});
    if (l.low.y - h.floor < 0.02f) return {ahead};
    return {under_, ahead};
}

static void lineHold(Shape& out, const Lid& l, const Hold& h, const Sheet& s) {
    float w = h.wide, top = halfAt(l, h.roof), low = l.low.y, z = l.high.z, back = s.round ? h.corner : z;
    const float xs[] = {-w, -h.bend(), h.bend(), w};
    for (int k = 0; k < 3; k++) {
        float a = xs[k], b = xs[k + 1], za = s.round ? h.wall(a) : z, zb = s.round ? h.wall(b) : z;
        quad(out, {a, h.floor, za}, {b, h.floor, zb}, {b, h.floor, h.front}, {a, h.floor, h.front}, {0, 1, 0});
        if (s.round) quad(out, {a, h.floor, za}, {b, h.floor, zb}, {b, low, zb}, {a, low, za}, {0, 0, 1});
    }
    quad(out, {-w, h.floor, h.front}, {w, h.floor, h.front}, {w, low, h.front}, {-w, low, h.front}, {0, 0, -1});
    quad(out, {-w, low, h.front}, {w, low, h.front}, {top, h.roof, h.front}, {-top, h.roof, h.front}, {0, 0, -1});
    quad(out, {-top, h.roof, z}, {top, h.roof, z}, {top, h.roof, h.front}, {-top, h.roof, h.front}, {0, -1, 0});
    for (float e : {-1.f, 1.f}) {
        quad(out, {w * e, h.floor, back}, {w * e, h.floor, h.front}, {w * e, low, h.front}, {w * e, low, back}, {-e, 0, 0});
        quad(out, {w * e, low, z}, {w * e, low, h.front}, {top * e, h.roof, h.front}, {top * e, h.roof, z}, {-e, 0, 0});
    }
    auto foot = [&](V p) { return V{std::clamp(p.x, -w, w), low, h.wall(p.x)}; };
    edges(s, [&](V a, V b, V, V, V way) {
        if (!s.round) quad(out, a, b, {b.x, b.y, z}, {a.x, a.y, z}, way * -1.f);
        else if (way.x != 0) quad(out, a, b, {w * way.x, low, b.z}, {w * way.x, low, a.z}, way * -1.f);
        else if (way.y < 0) quad(out, a, b, foot(b), foot(a), {0, 1, 0});
        else quad(out, a, b, {b.x, h.roof, z}, {a.x, h.roof, z}, {0, 0, -1});
    });
}

static V pivotOf(const Lid& l, const Skin& skin) {
    if (l.hang == Hang::Down) return {0, l.low.y, l.high.z - 0.14f};
    if (l.hang == Hang::Right) {
        float d = skin.ray({l.high.x - 0.02f, 0.3f, -4}, {0, 0, 1});
        return {l.high.x, 0.3f, d < 4 ? d - 4 : l.high.z};
    }
    float d = skin.ray({0, 3, l.high.z - 0.005f}, {0, -1, 0});
    return {0, std::min(l.high.y, d < 6 ? 3 - d : l.high.y), l.high.z};
}

static void measure(Carved& out, const Lid& l, const Hold& h, const Sheet& s) {
    if (l.hang == Hang::Down) return void((out.floor = {0, l.floor.y, out.rear + 0.6f}, out.room = {0.6f, 0.45f, 0.3f}));
    float low = h.roof, ahead = std::min(h.front, l.high.z + 0.1f);
    for (int i : {2, Sheet::wide / 2, Sheet::wide - 3}) {
        float end = h.rear + 0.1f, last = 9;
        for (int j = 0; j < s.tall(); j++) last = std::min(last, s.back(i, j).z);
        end = std::max(end, last + 0.04f);
        for (int j = 0; s.round && j < s.tall() && s.back(i, j).z > end; j++) low = std::min(low, s.back(i, j).y);
    }
    out.floor = {0, h.floor, (h.rear + ahead) / 2}, out.room = {h.wide - 0.03f, low - h.floor - 0.02f, (ahead - h.rear) / 2 - 0.02f};
}

static bool marked(const std::vector<bool>& list, size_t part) { return part < list.size() && list[part]; }
static void gather(Skin& skin, const Shape& whole, float ahead, const std::function<bool(size_t, int)>& skip, const std::vector<bool>& clear) {
    for (size_t part = 0; part < whole.parts.size(); part++)
        for (size_t i = 0; i + 2 < whole.parts[part].size(); i += 3) {
            auto& list = whole.parts[part];
            Tri t{whole.corners[(size_t)list[i]].at, whole.corners[(size_t)list[i + 1]].at, whole.corners[(size_t)list[i + 2]].at, marked(clear, part)};
            if (std::min({t.a.z, t.b.z, t.c.z}) < ahead && !skip(part, list[i])) skin.take(t);
        }
}

Carved carve(const Shape& whole, const Lid& l, const std::vector<bool>& stays, const std::vector<bool>& clear) {
    Carved out;
    for (Shape* s : {&out.body, &out.lid}) s->parts.resize(whole.parts.size());
    out.lining.parts.resize(1), out.tub.parts.resize(1);
    std::vector<Plane> planes = region(l);
    std::vector<int> group = groups(whole);
    Skin rough, skin;
    gather(rough, whole, l.high.z + 0.1f, [](size_t, int) { return false; }, clear);
    std::map<int, Side> sides = sort(whole, group, planes, pivotOf(l, rough), l.hang);
    gather(skin, whole, l.high.z + 0.1f, [&](size_t part, int i) { Side side = sides[group[(size_t)i]]; return side == Side::Wing || side == Side::Strut || marked(stays, part); }, clear);
    out.pivot = pivotOf(l, skin);
    Sheet sheet = sheetOf(l, skin, out.pivot);
    bool flap = l.hang == Hang::Down;
    Hold hold = flap ? Hold{} : holdOf(l, out.pivot, skin, sheet);
    std::vector<std::vector<Plane>> empty;
    if (!flap) empty = rooms(l, hold);
    Field above = [&](V p) { return sheet.reach(p) - sheet.read(sheet.face, p) - 0.002f; };
    auto keep = [&](size_t part, const Face& face) {
        std::vector<Face> left{face};
        for (auto& room : empty) {
            std::vector<Face> next;
            for (auto& f : left) out.dropped += !inside(f, room, next).empty();
            left = std::move(next);
        }
        for (auto& f : left) add(out.body, part, f);
    };
    out.rear = 9;
    auto lift = [&](size_t part, const Face& face) {
        for (auto& c : face) if (face.size() > 2) out.rear = std::min(out.rear, c.at.z);
        add(out.lid, part, face);
        if (!marked(clear, part)) return;
        Face under(face.rbegin(), face.rend());
        for (auto& c : under) c.normal = c.normal * -1.f;
        add(out.lid, part, under);
    };
    for (size_t k = 0; k < whole.parts.size(); k++)
        for (size_t i = 0; i + 2 < whole.parts[k].size(); i += 3) {
            auto& list = whole.parts[k];
            Face face{whole.corners[(size_t)list[i]], whole.corners[(size_t)list[i + 1]], whole.corners[(size_t)list[i + 2]]}, in, off;
            if (sides[group[(size_t)list[i]]] == Side::Wing) {
                add(out.lid, k, face);
                continue;
            }
            std::vector<Face> rest;
            face = inside(face, planes, rest);
            for (auto& f : rest) keep(k, f);
            if (face.empty()) continue;
            if (flap) lift(k, face);
            else if (marked(stays, k)) out.dropped++;
            else part(face, above, in, off), lift(k, in), out.dropped += off.size() > 2;
        }
    edges(sheet, [&](V a, V b, V c, V d, V way) { if (flap || sheet.read(sheet.pane, (a + b) * 0.5f) < 0.5f) quad(out.lining, a, b, c, d, way); });
    if (!flap) lineLid(out.lining, sheet), lineHold(out.tub, l, hold, sheet);
    else {
        edges(sheet, [&](V a, V b, V c, V d, V way) { if (way.y <= 0) quad(out.tub, a, b, c, d, way * -1.f); });
        quad(out.tub, {l.low.x, l.floor.y - 0.005f, l.high.z + 0.02f}, {l.high.x, l.floor.y - 0.005f, l.high.z + 0.02f}, {l.high.x, l.floor.y - 0.005f, out.pivot.z - 0.01f}, {l.low.x, l.floor.y - 0.005f, out.pivot.z - 0.01f}, {0, 1, 0});
    }
    measure(out, l, hold, sheet);
    return out;
}
}
