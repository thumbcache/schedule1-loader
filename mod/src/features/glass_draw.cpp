#include "glass_break.hpp"

namespace panes {
uint32_t seedOf(const Body& b, int site) {
    uint32_t base = b.group >= 0 ? 7919u * (b.group + 1) : 104729u * (b.id + 2);
    return base * 31 + site;
}

void Sheet::triangle(int part, Vec3 a, Vec3 b, Vec3 c, Vec3 n) {
    if ((int)faces.size() <= part) faces.resize(part + 1);
    int at = (int)points.size();
    for (Vec3 p : {a, b, c}) points.push_back(p), normals.push_back(n), uv.push_back({});
    faces[part].insert(faces[part].end(), {at, at + 1, at + 2});
}

void Sheet::plate(int part, int edge, const std::vector<Vec3>& front, Vec3 n, float thick) {
    if ((int)faces.size() <= std::max(part, edge)) faces.resize(std::max(part, edge) + 1);
    auto &flat = faces[part], &rim = faces[edge];
    int count = (int)front.size(), at = (int)points.size();
    float around = 0, whole = 0;
    for (int i = 0; i < count; i++) {
        around += length(front[(i + 1) % count] - front[i]);
        if (i > 1) whole += length(cross(front[i - 1] - front[0], front[i] - front[0])) / 2;
    }
    float bevel = std::min(thick * 0.6f, 0.7f * whole / std::max(around, 1e-6f));
    auto add = [&](Vec3 p, Vec3 way) { points.push_back(p), normals.push_back(way), uv.push_back({}); };
    auto inwardAt = [&](int i, float& wide) {
        Vec3 a = unit(front[(i + count - 1) % count] - front[i]), b = unit(front[(i + 1) % count] - front[i]);
        Vec3 in = a + b;
        float half = length(in) / 2;
        if (half < 0.02f) in = cross(n, b), half = 0;
        wide = std::min(1 / std::max(std::sqrt(std::max(0.f, 1 - half * half)), 0.25f), 4.f);
        return unit(in);
    };
    for (int ring = 0; ring < 6; ring++)
        for (int i = 0; i < count; i++) {
            float wide = 1;
            Vec3 in = inwardAt(i, wide), inner = front[i] + in * (bevel * wide), middle = front[i] - n * (thick / 2);
            if (ring == 0) add(inner, n);
            if (ring == 1) add(inner, unit(n - in));
            if (ring == 2) add(middle, unit(n * 0.35f - in));
            if (ring == 3) add(middle, unit(n * -0.35f - in));
            if (ring == 4) add(inner - n * thick, unit(n * -1 - in));
            if (ring == 5) add(inner - n * thick, n * -1);
        }
    for (int i = 1; i + 1 < count; i++) {
        flat.insert(flat.end(), {at, at + i, at + i + 1});
        flat.insert(flat.end(), {at + 5 * count, at + 5 * count + i + 1, at + 5 * count + i});
    }
    for (int i = 0; i < count; i++) {
        int k = (i + 1) % count;
        for (int ring : {1, 3}) {
            int a = at + ring * count + i, b = at + ring * count + k, c = a + count, d = b + count;
            rim.insert(rim.end(), {a, c, b, b, c, d});
        }
    }
}

struct Spread {
    Vec2 origin, along, up;
    Vec2 at(cut::P p) const { return {origin.x + along.x * p.x + up.x * p.y, origin.y + along.y * p.x + up.y * p.y}; }
};

static Spread spreadOf(const Flat& f) {
    Spread s;
    float best = 0;
    for (size_t i = 1; i + 1 < f.rim.size() && i + 1 < f.uv.size(); i++) {
        cut::P a = f.rim[0], b = f.rim[i] - a, c = f.rim[i + 1] - a;
        float whole = cut::cross(b, c);
        if (std::fabs(whole) <= best) continue;
        best = std::fabs(whole);
        Vec2 u0 = f.uv[0], u1{f.uv[i].x - u0.x, f.uv[i].y - u0.y}, u2{f.uv[i + 1].x - u0.x, f.uv[i + 1].y - u0.y};
        s.along = {(u1.x * c.y - u2.x * b.y) / whole, (u1.y * c.y - u2.y * b.y) / whole};
        s.up = {(u2.x * b.x - u1.x * c.x) / whole, (u2.y * b.x - u1.y * c.x) / whole};
        s.origin = {u0.x - s.along.x * a.x - s.up.x * a.y, u0.y - s.along.y * a.x - s.up.y * a.y};
    }
    return s;
}

static void face(Sheet& sheet, int part, const Flat& f, const Pose& pose, bool back) {
    std::vector<std::array<cut::P, 3>> tris;
    if (f.tris.empty()) {
        auto t = cut::triangulate(f.rim);
        for (size_t i = 0; i + 2 < t.size(); i += 3) tris.push_back({f.rim[t[i]], f.rim[t[i + 1]], f.rim[t[i + 2]]});
    } else {
        auto flat = [&](int i) { return cut::P{f.skin[f.tris[i]].x, f.skin[f.tris[i]].y}; };
        for (size_t i = 0; i + 2 < f.tris.size(); i += 3) tris.push_back({flat(i), flat(i + 1), flat(i + 2)});
    }
    Spread spread = spreadOf(f);
    for (auto& t : tris) {
        Vec3 at[3];
        for (int i = 0; i < 3; i++) at[i] = pose.in(f.at(t[i], back ? -f.depth : 0));
        Vec3 n = unit(cross(at[1] - at[0], at[2] - at[0]));
        size_t first = sheet.uv.size();
        if (back) sheet.triangle(part, at[0], at[2], at[1], n * -1);
        else sheet.triangle(part, at[0], at[1], at[2], n);
        for (int i = 0; i < 3; i++) sheet.uv[first + i] = spread.at(t[back ? (3 - i) % 3 : i]);
    }
}

struct Pencil {
    Sheet& sheet;
    const Flat& f;
    const Pose& pose;
    bool back;
    float out;
    Vec3 n;
    Pencil(Sheet& s, const Flat& flat, const Pose& p, bool behind) : sheet(s), f(flat), pose(p), back(behind), out(behind ? -flat.depth - 0.003f : 0.003f), n(unturned(p.turn, flat.n) * (behind ? -1.f : 1.f)) {}
    void tri(int part, cut::P a, cut::P b, cut::P c, Vec3 lit, float lift = 0) {
        float high = out + (back ? -lift : lift);
        Vec3 x = pose.in(f.at(a, high)), y = pose.in(f.at(b, high)), z = pose.in(f.at(c, high));
        if (back) sheet.triangle(part, x, z, y, lit);
        else sheet.triangle(part, x, y, z, lit);
    }
    void line(int part, const cut::Line& l, cut::Dice& dice) {
        cut::P d = l.b - l.a;
        float whole = cut::length(d);
        if (whole < 1e-4f) return;
        cut::P side{-d.y / whole, d.x / whole};
        Vec3 lean = unturned(pose.turn, f.u * side.x + f.v * side.y), lit = unit(n + lean * dice.range(-1.1f, 1.1f));
        int steps = f.tris.empty() ? 1 : std::clamp((int)std::ceil(whole / 0.1f), 1, 8);
        for (int i = 0; i < steps; i++) {
            float from = float(i) / steps, to = float(i + 1) / steps;
            cut::P p = cut::mix(l.a, l.b, from), q = cut::mix(l.a, l.b, to);
            cut::P w = side * ((l.wa + (l.wb - l.wa) * from) / 2), v = side * ((l.wa + (l.wb - l.wa) * to) / 2);
            tri(part, p - w, q - v, p + w, lit), tri(part, p + w, q - v, q + v, lit);
        }
    }
    void disc(int part, cut::P at, const cut::Shape& rim, float inner, float lift) {
        for (size_t i = 0; i < rim.size(); i++) {
            cut::P a = rim[i], b = rim[(i + 1) % rim.size()];
            if (inner <= 0) {
                tri(part, at, a, b, n, lift);
                continue;
            }
            cut::P c = at + (a - at) * (inner / std::max(cut::length(a - at), 1e-4f)), d = at + (b - at) * (inner / std::max(cut::length(b - at), 1e-4f));
            tri(part, c, a, b, n, lift), tri(part, c, b, d, n, lift);
        }
    }
};

static void damage(Sheet& sheet, const Site& s, const Pose& pose, uint32_t seed, bool back) {
    const Flat& f = s.flat;
    Pencil pencil(sheet, f, pose, back);
    float size = std::sqrt(std::max(cut::area(f.rim), 0.01f));
    bool open = s.pane->flags & Open;
    std::vector<cut::Line> all;
    cut::Dice dice(seed);
    for (size_t i = 0; i < s.holes.size(); i++) {
        const Hole& h = s.holes[i];
        uint32_t own = seed + 977 * (uint32_t)i;
        cut::P at = cut::settle(f.rim, h.at);
        bool shot = h.shot && s.make != cut::Make::Laminated;
        float reach = std::clamp(size * (0.34f + 0.07f * i), 0.09f, 0.95f);
        auto lines = cut::cracks(f.rim, at, own, reach, shot, all);
        for (auto& l : lines) pencil.line(1 + Scratch, l, dice);
        all.insert(all.end(), lines.begin(), lines.end());
        float hole = h.shot ? std::min(0.0085f, size * 0.05f) : 0, crushed = std::min(h.shot ? 0.03f : 0.042f, size * 0.12f);
        pencil.disc(1 + Frost, at, cut::bruise(at, own, crushed), hole, 0.0006f);
        if (!h.shot) continue;
        cut::Shape ring;
        for (int k = 0; k < 10; k++) ring.push_back(at + cut::P{std::cos(k * 0.6283f), std::sin(k * 0.6283f)} * hole);
        if (open) pencil.disc(1 + Edge, at, ring, hole * 0.7f, 0.0012f);
        else pencil.disc(1 + Hollow, at, ring, 0, 0.0012f);
    }
}

static void teethOf(Sheet& sheet, int part, const Flat& f, const Pose& pose, const Site& s, uint32_t seed) {
    Vec3 n = unturned(pose.turn, f.n);
    for (auto& tooth : cut::teeth(f.rim, s.hit, seed, s.make)) {
        std::vector<Vec3> front;
        for (cut::P p : tooth) front.push_back(pose.in(f.at(p, 0.007f)));
        sheet.plate(part, 1 + Edge, front, n, 0.006f);
    }
}

void drawSite(Sheet& sheet, const Site& s, const Pose& pose, uint32_t seed, bool hidden) {
    bool open = s.pane->flags & Open, both = s.pane->flags & Double;
    if (s.state < Broken && hidden) {
        face(sheet, 0, s.flat, pose, false);
        if (both) face(sheet, 0, s.flat, pose, true);
    }
    if (s.state == Cracked) {
        damage(sheet, s, pose, seed, false);
        if (both || open) damage(sheet, s, pose, seed, true);
    }
    if (s.state < Broken) return;
    if (s.state == Broken) teethOf(sheet, 1 + (open ? Clear : Tinted), s.flat, pose, s, seed);
    if (open) return;
    face(sheet, 1 + Hollow, s.flat, pose, false);
    if (both) face(sheet, 1 + Hollow, s.flat, pose, true);
}
}
