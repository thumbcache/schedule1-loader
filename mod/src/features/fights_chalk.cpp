#include "fights.hpp"
#include "glass_break.hpp"
#include "models.hpp"
#include "places_build.hpp"
#include <cmath>

namespace fights {
struct Stroke { std::vector<Vec3> line; float wide = 0.08f; };

static float wobble(float t, float seed) { return std::sin(t * 2.1f + seed) * 0.55f + std::sin(t * 5.3f + seed * 1.7f) * 0.3f + std::sin(t * 11.7f + seed * 2.3f) * 0.15f; }

static Stroke circle(float radius, float from, float sweep, float wide, float shake, float seed) {
    Stroke s;
    s.wide = wide;
    int steps = std::max(12, int(radius * sweep / 0.16f));
    for (int i = 0; i <= steps; i++) {
        float part = float(i) / (float)steps, a = from + sweep * part, r = radius + shake * wobble(a * radius, seed) + 0.05f * part * std::sin(seed);
        s.line.push_back({std::cos(a) * r, 0, std::sin(a) * r});
    }
    return s;
}
static Stroke straight(Vec3 a, Vec3 b, float wide, float seed) {
    Stroke s;
    s.wide = wide;
    for (int i = 0; i <= 8; i++) {
        Vec3 p = a + (b - a) * (float(i) / 8);
        s.line.push_back({p.x, 0, p.z + 0.012f * wobble((float)i, seed)});
    }
    return s;
}

static bool ground(Vec3& p, Vec3 centre, Vec3& normal) {
    struct { Vec3 point, normal; uint32_t face; float distance; float uv[2]; int32_t collider; int32_t spare[4]; } hit{};
    Vec3 from = centre + p + Vec3{0, 0.8f, 0}, way{0, -1, 0};
    float reach = 2;
    int mask = 1 | 1 << 24 | 1 << 15 | 1 << 18, solidOnly = 1;
    bool found = il::value(il::callStatic(il::cls("UnityEngine", "Physics"), "Raycast", {&from, &way, &hit, &reach, &mask, &solidOnly}, "Vector3,Vector3,RaycastHit,Single,Int32,QueryTriggerInteraction"), false);
    if (!found || hit.normal.y < 0.7f || std::fabs(hit.point.y - centre.y) > 0.3f) return false;
    p.y = hit.point.y - centre.y + 0.006f, normal = hit.normal;
    return true;
}

static void lay(panes::Sheet& sheet, const Stroke& s, Vec3 centre) {
    struct Rung { Vec3 a, b, na, nb; bool ok = false; float along = 0; };
    std::vector<Rung> rungs;
    float along = 0;
    for (size_t i = 0; i < s.line.size(); i++) {
        Vec3 way = s.line[std::min(i + 1, s.line.size() - 1)] - s.line[i ? i - 1 : 0];
        float l = std::max(1e-4f, std::hypot(way.x, way.z)), half = s.wide * (0.5f + 0.16f * wobble((float)i * 0.4f, s.wide * 90));
        Vec3 side{-way.z / l * half, 0, way.x / l * half};
        if (i) along += std::hypot(s.line[i].x - s.line[i - 1].x, s.line[i].z - s.line[i - 1].z);
        Rung r{s.line[i] - side, s.line[i] + side, {0, 1, 0}, {0, 1, 0}, false, along / (s.wide * 6)};
        r.ok = ground(r.a, centre, r.na) && ground(r.b, centre, r.nb);
        rungs.push_back(r);
    }
    auto corner = [&](Vec3 a, Vec3 b, Vec3 c, Vec2 ua, Vec2 ub, Vec2 uc, Vec3 n) {
        Vec3 u = b - a, v = c - a;
        bool up = u.z * v.x - u.x * v.z > 0;
        size_t first = sheet.uv.size();
        up ? sheet.triangle(0, a, b, c, n) : sheet.triangle(0, a, c, b, n);
        sheet.uv.resize(sheet.points.size());
        sheet.uv[first] = ua, sheet.uv[first + 1] = up ? ub : uc, sheet.uv[first + 2] = up ? uc : ub;
    };
    for (size_t i = 0; i + 1 < rungs.size(); i++) {
        const Rung &p = rungs[i], &q = rungs[i + 1];
        if (!p.ok || !q.ok) continue;
        corner(p.a, p.b, q.a, {p.along, 0}, {p.along, 1}, {q.along, 0}, p.na);
        corner(p.b, q.b, q.a, {p.along, 1}, {q.along, 1}, {q.along, 0}, p.nb);
    }
}

bool drawChalk(Object* parent, Vec3 centre) {
    panes::Sheet sheet;
    sheet.faces.resize(1);
    static constexpr float turn = 6.2831853f;
    lay(sheet, circle(4.4f, 0.4f, turn + 0.22f, 0.13f, 0.045f, 1.3f), centre);
    lay(sheet, circle(4.37f, 2.6f, 1.5f, 0.09f, 0.07f, 4.1f), centre);
    lay(sheet, circle(4.43f, 5.1f, 0.9f, 0.08f, 0.07f, 2.2f), centre);
    lay(sheet, circle(0.8f, 1.1f, turn + 0.35f, 0.09f, 0.024f, 3.2f), centre);
    for (float s : {-1.f, 1.f}) lay(sheet, straight({-0.45f, 0, 2.2f * s}, {0.46f, 0, 2.2f * s + 0.03f}, 0.11f, 2 + s), centre);
    Object *mesh = panes::meshOf(sheet), *look = mesh ? places::chalk() : nullptr;
    bool ok = look && il::alive(models::attach(parent, "chalk", mesh, {look}, 0));
    logf("fights: chalk ring %s, %d corners", ok ? "drawn" : "failed", (int)sheet.points.size());
    return ok;
}
}
