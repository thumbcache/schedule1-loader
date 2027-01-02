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

uint8_t behindOf(const Flat& flat, int group) {
    static constexpr uint8_t home[] = {Slat, Linen, Metal, Wine, Slat, Moss, Linen};
    return cut::area(flat.rim) > 3 ? (uint8_t)Metal : home[(uint32_t(group) * 2654435761u >> 16) % 7];
}

struct Cover {
    Pencil pencil;
    std::vector<std::array<cut::P, 3>> tris;
    cut::P low{1e9f, 1e9f}, high{-1e9f, -1e9f};
    Vec3 across, along;
    Cover(Sheet& sheet, const Flat& f, const Pose& pose, bool back) : pencil(sheet, f, pose, back), across(unturned(pose.turn, f.u)), along(unturned(pose.turn, f.v)) {
        pencil.out = back ? -f.depth : 0;
        if (f.tris.empty()) {
            auto t = cut::triangulate(f.rim);
            for (size_t i = 0; i + 2 < t.size(); i += 3) tris.push_back({f.rim[t[i]], f.rim[t[i + 1]], f.rim[t[i + 2]]});
        }
        for (size_t i = 0; i + 2 < f.tris.size(); i += 3) {
            auto flat = [&](size_t k) { return cut::P{f.skin[f.tris[k]].x, f.skin[f.tris[k]].y}; };
            tris.push_back({flat(i), flat(i + 1), flat(i + 2)});
        }
        for (auto& t : tris)
            for (cut::P p : t) low = {std::min(low.x, p.x), std::min(low.y, p.y)}, high = {std::max(high.x, p.x), std::max(high.y, p.y)};
    }
    Vec3 lean(bool upright, float angle) const { return unit(pencil.n * std::cos(angle) + (upright ? across : along) * std::sin(angle)); }
    static void keep(cut::Shape& s, bool upright, float edge, bool above) {
        cut::Shape out;
        auto height = [&](cut::P p) { return ((upright ? p.x : p.y) - edge) * (above ? 1.f : -1.f); };
        for (size_t i = 0; i < s.size(); i++) {
            cut::P a = s[i], b = s[(i + 1) % s.size()];
            float x = height(a), y = height(b);
            if (x >= 0) out.push_back(a);
            if ((x > 0 && y < 0) || (x < 0 && y > 0)) out.push_back(cut::mix(a, b, x / (x - y)));
        }
        s = std::move(out);
    }
    void band(int look, bool upright, float from, float to, float first, float last, float lift = 0) {
        Sheet& sheet = pencil.sheet;
        for (auto& t : tris) {
            auto side = [&](cut::P p) { return upright ? p.x : p.y; };
            if (std::max({side(t[0]), side(t[1]), side(t[2])}) <= from || std::min({side(t[0]), side(t[1]), side(t[2])}) >= to) continue;
            cut::Shape s{t[0], t[1], t[2]};
            keep(s, upright, from, true), keep(s, upright, to, false);
            for (size_t i = 1; i + 1 < s.size(); i++) {
                size_t at = sheet.normals.size();
                cut::P p[3] = {s[0], s[i], s[i + 1]};
                pencil.tri(1 + look, p[0], p[1], p[2], pencil.n, lift);
                if (pencil.back) std::swap(p[1], p[2]);
                for (int k = 0; k < 3; k++) sheet.normals[at + k] = lean(upright, first + (last - first) * std::clamp((side(p[k]) - from) / std::max(to - from, 1e-5f), 0.f, 1.f));
            }
        }
    }
};

static void slats(Cover& c, int look) {
    float pitch = look == Metal ? 0.062f : 0.05f;
    for (float top = c.high.y; top > c.low.y; top -= pitch) {
        float foot = top - pitch, lip = foot + pitch * 0.13f, belly = foot + pitch * 0.62f;
        c.band(Shade, false, foot, lip, 0, 0);
        c.band(look, false, lip, belly, -0.55f, 0.12f), c.band(look, false, belly, top, 0.12f, 0.62f);
    }
    float wide = c.high.x - c.low.x;
    int cords = std::max(2, (int)std::lround(wide / 0.7f));
    for (int i = 0; i < cords; i++) {
        float x = c.low.x + wide * (i + 0.5f) / cords;
        c.band(Shade, true, x - 0.002f, x + 0.002f, 0, 0, 0.0008f);
    }
}

static void folds(Cover& c, int look, uint32_t seed) {
    cut::Dice dice(seed);
    static constexpr int strips = 14;
    float middle = (c.low.x + c.high.x) / 2;
    for (float x = c.low.x; x < c.high.x;) {
        float wide = dice.range(0.07f, 0.16f), deep = dice.range(0.5f, 1.f), crest = dice.range(0.36f, 0.6f), steep = dice.range(0.7f, 1.1f);
        auto slope = [&](float t) { return t < crest ? t / crest - 1 : (t - crest) / (1 - crest); };
        for (int i = 0; i < strips; i++) {
            float a = float(i) / strips, b = float(i + 1) / strips, side = slope((a + b) / 2), dark = std::pow(std::fabs(side), 1.7f) * deep;
            int tone = std::clamp((int)(dark * 5.2f + (side > 0 ? 0.35f : 0.f)), 0, 4);
            c.band(look + tone, true, x + wide * a, x + wide * b, slope(a) * steep * deep, slope(b) * steep * deep);
        }
        x += wide;
    }
    if (c.high.x - c.low.x > 0.8f) {
        float gap = dice.range(0.004f, 0.01f);
        c.band(Shade, true, middle - gap, middle + gap, 0, 0, 0.0008f);
        c.band(look + 3, true, middle + gap, middle + gap + 0.012f, 0.5f, 0.2f, 0.0008f);
    }
}

static void backing(Sheet& sheet, const Site& s, const Pose& pose, uint32_t seed, bool back) {
    if (!s.behind) return face(sheet, 1 + Hollow, s.flat, pose, back);
    if (sheet.points.size() > 36000) return face(sheet, 1 + s.behind, s.flat, pose, back);
    Cover cover(sheet, s.flat, pose, back);
    if (s.behind == Slat || s.behind == Metal) slats(cover, s.behind);
    else folds(cover, s.behind, seed);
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
    backing(sheet, s, pose, seed, false);
    if (both) backing(sheet, s, pose, seed, true);
}
}
