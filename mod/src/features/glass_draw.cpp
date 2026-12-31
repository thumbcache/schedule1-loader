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

void Sheet::plate(int part, const std::vector<Vec3>& front, const std::vector<int>& tris, Vec3 n, float thick) {
    if ((int)faces.size() <= part) faces.resize(part + 1);
    auto& f = faces[part];
    Vec3 back = n * -thick;
    int at = (int)points.size(), count = (int)front.size();
    for (int side = 0; side < 2; side++)
        for (Vec3 p : front) points.push_back(side ? p + back : p), normals.push_back(side ? n * -1 : n), uv.push_back({});
    for (size_t i = 0; i + 2 < tris.size(); i += 3) {
        f.insert(f.end(), {at + tris[i], at + tris[i + 1], at + tris[i + 2]});
        f.insert(f.end(), {at + count + tris[i], at + count + tris[i + 2], at + count + tris[i + 1]});
    }
    for (int i = 0; i < count; i++) {
        Vec3 a = front[i], b = front[(i + 1) % count], out = unit(cross(b - a, n));
        int k = (int)points.size();
        for (Vec3 p : {a, b, b + back, a + back}) points.push_back(p), normals.push_back(out), uv.push_back({});
        f.insert(f.end(), {k, k + 2, k + 1, k, k + 3, k + 2});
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

static void lines(Sheet& sheet, int part, const Flat& f, const Pose& pose, const Site& s, uint32_t seed, bool back) {
    float out = back ? -f.depth - 0.003f : 0.003f;
    Vec3 n = unturned(pose.turn, f.n) * (back ? -1.f : 1.f);
    auto flat = [&](cut::P a, cut::P b, cut::P c) {
        Vec3 x = pose.in(f.at(a, out)), y = pose.in(f.at(b, out)), z = pose.in(f.at(c, out));
        if (back) sheet.triangle(part, x, z, y, n);
        else sheet.triangle(part, x, y, z, n);
    };
    float size = std::sqrt(std::max(cut::area(f.rim), 0.01f));
    for (auto& l : cut::cracks(f.rim, s.hit, seed, std::clamp(size * 0.42f, 0.12f, 0.75f))) {
        cut::P d = l.b - l.a;
        float whole = cut::length(d);
        if (whole < 1e-4f) continue;
        cut::P side{-d.y / whole, d.x / whole};
        cut::P a = l.a + side * (l.wa / 2), b = l.a - side * (l.wa / 2), c = l.b - side * (l.wb / 2), e = l.b + side * (l.wb / 2);
        flat(b, c, a), flat(a, c, e);
    }
    cut::Shape spot = cut::bruise(cut::settle(f.rim, s.hit), seed, std::min(0.016f, size * 0.08f));
    for (size_t i = 1; i + 1 < spot.size(); i++) flat(spot[0], spot[i], spot[i + 1]);
}

static void teethOf(Sheet& sheet, int part, const Flat& f, const Pose& pose, const Site& s, uint32_t seed) {
    Vec3 n = unturned(pose.turn, f.n);
    for (auto& tooth : cut::teeth(f.rim, s.hit, seed)) {
        std::vector<Vec3> front;
        for (cut::P p : tooth) front.push_back(pose.in(f.at(p, 0.006f)));
        sheet.plate(part, front, cut::triangulate(tooth), n, 0.005f);
    }
}

void drawSite(Sheet& sheet, const Site& s, const Pose& pose, uint32_t seed, bool hidden) {
    bool open = s.pane->flags & Open, both = s.pane->flags & Double;
    if (s.state != Broken && hidden) {
        face(sheet, 0, s.flat, pose, false);
        if (both) face(sheet, 0, s.flat, pose, true);
    }
    if (s.state == Cracked) {
        lines(sheet, 1 + Scratch, s.flat, pose, s, seed, false);
        if (both || open) lines(sheet, 1 + Scratch, s.flat, pose, s, seed, true);
    }
    if (s.state != Broken) return;
    teethOf(sheet, 1 + (open ? Clear : Tinted), s.flat, pose, s, seed);
    if (open) return;
    face(sheet, 1 + Hollow, s.flat, pose, false);
    if (both) face(sheet, 1 + Hollow, s.flat, pose, true);
}
}
