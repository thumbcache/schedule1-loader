#include "cardoor_core.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <numeric>
#include <tuple>

namespace cardoor {
const std::vector<Plan> plans = {
    {"shitbox", {{-0.28f, -0.2f}, {0.78f, -0.2f}, {0.78f, 0.3f}, {0.5f, 0.69f}, {-0.28f, 0.69f}}, 0.45f, 0.07f, {0.38f, 0.13f, 0.53f}, {0.15f, -0.05f, -1.65f}},
    {"veeper", {{0.55f, 0.0f}, {1.5f, 0.0f}, {1.68f, 0.45f}, {1.68f, 0.9f}, {1.4f, 1.24f}, {0.55f, 1.24f}}, 0.55f, 0.08f, {0.45f, 0.63f, 1.69f}, {0, 0.13f, -2.2f}},
    {"bruiser", {{-0.3f, -0.28f}, {0.85f, -0.28f}, {0.85f, 0.42f}, {0.42f, 0.93f}, {-0.3f, 0.93f}}, 0.68f, 0.08f, {0.4f, 0.22f, 0.39f}, {0.15f, 0, -2.05f}},
    {"dinkler", {{-0.3f, -0.15f}, {1.3f, -0.15f}, {1.42f, 0.66f}, {0.95f, 1.12f}, {-0.3f, 1.12f}}, 0.5f, 0.08f, {0.45f, 0.43f, 1.08f}, {0.15f, 0.09f, -2.35f}},
    {"hounddog", {{-0.3f, -0.36f}, {0.9f, -0.36f}, {0.9f, 0.28f}, {0.38f, 0.64f}, {-0.3f, 0.7f}}, 0.42f, 0.07f, {0.38f, 0.15f, 0.56f}, {0.15f, 0.035f, -2.1f}},
    {"cheetah", {{-0.5f, -0.24f}, {0.72f, -0.24f}, {0.72f, 0.3f}, {0.2f, 0.58f}, {-0.3f, 0.61f}, {-0.5f, 0.57f}}, 0.42f, 0.07f, {0.37f, 0.13f, 0.34f}, {0.15f, 0.085f, -2.15f}},
    {"hotbox", {{-0.05f, -0.2f}, {0.9f, -0.2f}, {0.9f, 0.58f}, {0.58f, 1.12f}, {-0.05f, 1.12f}}, 0.5f, 0.08f, {0.42f, 0.43f, 0.64f}, {0.15f, 0.04f, -2.2f}},
    {"leet_apex", {{-0.22f, -0.5f}, {0.95f, -0.5f}, {1.12f, -0.25f}, {1.1f, -0.04f}, {0.85f, 0.17f}, {0.55f, 0.28f}, {0.25f, 0.3f}, {-0.1f, 0.2f}, {-0.33f, 0.05f}}, 0.34f, 0.075f, {0.31f, -0.065f, 0.995f}, {0.15f, 0.05f, -1.5f}, 0.23f},
    {"leet_castle", {{0.085f, -0.46f}, {0.905f, -0.46f}, {0.905f, 0.3f}, {0.5f, 0.76f}, {0.42f, 0.79f}, {0.085f, 0.79f}}, 0.34f, 0.075f, {0.39f, 0.232f, 0.543f}, {0.15f, 0.05f, -1.75f}, 0.23f},
    {"leet_compact", {{-0.29f, -0.36f}, {0.8f, -0.36f}, {0.8f, 0.2f}, {0.33f, 0.61f}, {0.2f, 0.635f}, {-0.34f, 0.635f}}, 0.34f, 0.075f, {0.305f, 0.206f, 0.642f}, {0.15f, 0.05f, -1.35f}, 0.23f},
    {"leet_coupe", {{-0.67f, -0.2f}, {0.3f, -0.26f}, {0.95f, -0.26f}, {0.98f, 0.12f}, {0.55f, 0.27f}, {0, 0.38f}, {-0.43f, 0.385f}}, 0.34f, 0.075f, {0.36f, -0.065f, 0.93f}, {0.15f, 0.05f, -1.62f}, 0.23f},
    {"leet_grand", {{-0.625f, -0.43f}, {0.7f, -0.43f}, {0.7f, 0.16f}, {0.5f, 0.28f}, {0.1f, 0.455f}, {-0.1f, 0.47f}, {-0.625f, 0.46f}}, 0.34f, 0.075f, {0.36f, 0.025f, 0.095f}, {0.15f, 0.05f, -1.85f}, 0.23f},
    {"leet_hauler", {{0.14f, -0.16f}, {1.2f, -0.16f}, {1.2f, 0.5f}, {0.58f, 0.98f}, {0.5f, 1}, {0.14f, 1}}, 0.34f, 0.075f, {0.407f, 0.545f, 0.961f}, {0.15f, 0.05f, -1.7f}, 0.23f},
    {"leet_hyper", {{-0.325f, -0.54f}, {0.98f, -0.54f}, {0.98f, 0.1f}, {0.75f, 0.2f}, {0.4f, 0.335f}, {0.1f, 0.345f}, {-0.325f, 0.3f}}, 0.34f, 0.075f, {0.36f, -0.055f, 0.455f}, {0.15f, 0.05f, -1.8f}, 0.23f},
    {"leet_muscle", {{-0.46f, -0.38f}, {0.85f, -0.38f}, {0.85f, 0.24f}, {0.73f, 0.35f}, {0.4f, 0.62f}, {-0.46f, 0.62f}}, 0.34f, 0.075f, {0.305f, 0.215f, 0.725f}, {0.15f, 0.05f, -2.1f}, 0.23f},
    {"leet_pipit", {{-0.23f, -0.42f}, {0.87f, -0.42f}, {0.87f, 0.25f}, {0.73f, 0.42f}, {0.36f, 0.63f}, {0.1f, 0.66f}, {-0.23f, 0.66f}}, 0.34f, 0.075f, {0.33f, 0.215f, 0.47f}, {0.15f, 0.05f, -1.4f}, 0.23f},
    {"leet_racer", {{-0.525f, -0.56f}, {0.835f, -0.56f}, {0.835f, 0.15f}, {0.62f, 0.25f}, {0.2f, 0.43f}, {-0.05f, 0.455f}, {-0.525f, 0.44f}}, 0.34f, 0.075f, {0.36f, 0.005f, 0.215f}, {0.15f, 0.05f, -1.85f}, 0.23f},
    {"leet_saloon", {{-0.055f, -0.48f}, {0.76f, -0.48f}, {0.76f, 0.22f}, {0.57f, 0.36f}, {0.25f, 0.55f}, {0.1f, 0.58f}, {-0.055f, 0.58f}}, 0.34f, 0.075f, {0.36f, 0.14f, 0.418f}, {0.15f, 0.05f, -1.9f}, 0.23f},
    {"leet_tourer", {{-0.35f, -0.36f}, {0.81f, -0.4f}, {0.83f, 0.1f}, {0.76f, 0.21f}, {0.35f, 0.48f}, {0.05f, 0.58f}, {-0.2f, 0.6f}, {-0.55f, 0.58f}, {-0.51f, 0.1f}, {-0.47f, -0.18f}}, 0.34f, 0.075f, {0.42f, 0.215f, 0.535f}, {0.15f, 0.05f, -2}, 0.23f},
    {"leet_trail", {{0.075f, -0.28f}, {1.04f, -0.28f}, {1.04f, 0.35f}, {0.62f, 0.96f}, {0.075f, 0.97f}}, 0.34f, 0.075f, {0.37f, 0.43f, 0.751f}, {0.15f, 0.05f, -1.7f}, 0.23f},
    {"leet_tuner", {{-0.565f, -0.53f}, {0.72f, -0.53f}, {0.72f, 0.21f}, {0.5f, 0.33f}, {0.1f, 0.49f}, {-0.2f, 0.525f}, {-0.565f, 0.51f}}, 0.34f, 0.075f, {0.36f, 0.065f, 0.135f}, {0.15f, 0.05f, -1.75f}, 0.23f},
    {"leet_vintage", {{-0.545f, -0.28f}, {0.42f, -0.28f}, {0.42f, 0.45f}, {0.3f, 0.72f}, {0.15f, 0.84f}, {-0.05f, 0.87f}, {-0.545f, 0.87f}}, 0.34f, 0.075f, {0.295f, 0.46f, 0.37f}, {0.15f, 0.05f, -1.5f}, 0.23f},
};

int Shape::triangles() const {
    size_t n = 0;
    for (auto& p : parts) n += p.size() / 3;
    return (int)n;
}
float Plan::hinge() const { return std::max_element(outline.begin(), outline.end(), [](auto& a, auto& b) { return a.z < b.z; })->z; }
float Plan::latch() const { return std::min_element(outline.begin(), outline.end(), [](auto& a, auto& b) { return a.z < b.z; })->z; }

const Plan* planOf(const std::string& code) {
    for (auto& p : plans)
        if (code.rfind(p.code, 0) == 0) return &p;
    return nullptr;
}

static float edge(Point a, Point b, Point p) {
    float dz = b.z - a.z, dy = b.y - a.y, l = std::hypot(dz, dy);
    return (dz * (p.y - a.y) - dy * (p.z - a.z)) / l;
}

bool inside(const Plan& plan, Point p, float slack) {
    for (size_t i = 0; i < plan.outline.size(); i++)
        if (edge(plan.outline[i], plan.outline[(i + 1) % plan.outline.size()], p) < -slack) return false;
    return true;
}

static Corner mix(const Corner& a, const Corner& b, float t) {
    V n = a.normal + (b.normal - a.normal) * t;
    float l = use::length(n);
    return {a.at + (b.at - a.at) * t, l > 1e-6f ? n * (1 / l) : a.normal, a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t};
}

static void add(Shape& s, size_t part, const std::vector<Corner>& face) {
    if (face.size() < 3) return;
    int first = (int)s.corners.size();
    s.corners.insert(s.corners.end(), face.begin(), face.end());
    for (int i = 2; i < (int)face.size(); i++)
        for (int k : {0, i - 1, i}) s.parts[part].push_back(first + k);
}

static std::vector<int> groups(const Shape& s) {
    std::map<std::tuple<int, int, int>, int> seen;
    std::vector<int> to(s.corners.size());
    auto key = [](V p) { return std::make_tuple((int)std::lround(p.x * 2000), (int)std::lround(p.y * 2000), (int)std::lround(p.z * 2000)); };
    for (int i = 0; i < (int)to.size(); i++) to[i] = seen.emplace(key(s.corners[i].at), i).first->second;
    auto top = [&](int i) {
        while (to[i] != i) i = to[i] = to[to[i]];
        return i;
    };
    for (auto& part : s.parts)
        for (size_t i = 0; i + 2 < part.size(); i += 3) to[top(part[i])] = top(part[i + 1]), to[top(part[i + 1])] = top(part[i + 2]);
    for (int i = 0; i < (int)to.size(); i++) to[i] = top(i);
    return to;
}

constexpr int grid = 320;
constexpr float span = 1.6f, cell = 0.01f;
static int cellOf(float v) { return (int)std::floor((v + span) / cell); }

struct Span { V low{9, 9, 9}, high{-9, -9, -9}; };

static std::vector<float> outer(const Shape& whole, int side) {
    std::vector<float> deep((size_t)(grid * grid), -9);
    for (auto& list : whole.parts)
        for (size_t i = 0; i + 2 < list.size(); i += 3) {
            V p[3] = {whole.corners[(size_t)list[i]].at, whole.corners[(size_t)list[i + 1]].at, whole.corners[(size_t)list[i + 2]].at};
            V flat = use::cross(p[1] - p[0], p[2] - p[0]);
            float l = use::length(flat), det = (p[1].y - p[2].y) * (p[0].z - p[2].z) + (p[2].z - p[1].z) * (p[0].y - p[2].y);
            if (l < 1e-9f || flat.x * side / l < 0.25f || std::fabs(det) < 1e-10f) continue;
            int z0 = cellOf(std::min({p[0].z, p[1].z, p[2].z})), z1 = cellOf(std::max({p[0].z, p[1].z, p[2].z})) + 1, y0 = cellOf(std::min({p[0].y, p[1].y, p[2].y})), y1 = cellOf(std::max({p[0].y, p[1].y, p[2].y})) + 1;
            for (int z = std::max(0, z0); z <= std::min(grid - 1, z1); z++)
                for (int y = std::max(0, y0); y <= std::min(grid - 1, y1); y++) {
                    float pz = (float)z * cell - span, py = (float)y * cell - span;
                    float u = ((p[1].y - p[2].y) * (pz - p[2].z) + (p[2].z - p[1].z) * (py - p[2].y)) / det, v = ((p[2].y - p[0].y) * (pz - p[2].z) + (p[0].z - p[2].z) * (py - p[2].y)) / det, w = 1 - u - v;
                    if (u < -0.02f || v < -0.02f || w < -0.02f) continue;
                    float& best = deep[(size_t)(z * grid + y)];
                    best = std::max(best, (p[0].x * u + p[1].x * v + p[2].x * w) * side);
                }
        }
    return deep;
}

Cut split(const Shape& whole, const Plan& plan, int side, const std::vector<bool>& stays, const std::vector<bool>& clear) {
    Cut out;
    bool panes = plan.depth <= 0 && !clear.empty();
    std::vector<float> skinMap = plan.depth > 0 || panes ? outer(whole, side) : std::vector<float>{}, shell = panes ? std::vector<float>{} : skinMap;
    auto under = [&](V p) {
        int z = cellOf(p.z + cell / 2), y = cellOf(p.y + cell / 2);
        float skin = z < 0 || y < 0 || z >= grid || y >= grid ? -9.f : skinMap[(size_t)(z * grid + y)];
        return skin < 0 ? 9.f : skin - p.x * side;
    };
    out.body.parts.resize(whole.parts.size()), out.door.parts.resize(whole.parts.size()), out.lining.parts.resize(1);
    std::vector<int> group = groups(whole);
    std::map<int, Span> spans;
    for (size_t i = 0; i < group.size(); i++) {
        Span& s = spans[group[i]];
        V p = whole.corners[i].at;
        s.low = {std::min(s.low.x, p.x), std::min(s.low.y, p.y), std::min(s.low.z, p.z)}, s.high = {std::max(s.high.x, p.x), std::max(s.high.y, p.y), std::max(s.high.z, p.z)};
    }
    std::map<int, bool> carried, whole_, card;
    for (auto& [id, s] : spans) {
        V size = s.high - s.low, mid = (s.high + s.low) * 0.5f;
        bool little = size.x < 0.45f && size.y < 0.4f && size.z < 0.4f;
        carried[id] = little && mid.x * side > plan.inner && inside(plan, {mid.z, mid.y}, shell.empty() ? 0.12f : 0.05f);
        if (shell.empty()) continue;
        card[id] = size.x < 0.16f && size.z > 0.3f && size.z > size.y * 1.5f && std::max(s.high.x * side, s.low.x * side) > plan.inner + 0.1f && under({side > 0 ? s.high.x : s.low.x, mid.y, mid.z}) < plan.depth + 0.05f;
        if (carried[id]) carried[id] = under({side > 0 ? s.high.x : s.low.x, mid.y, mid.z}) < 0.1f || std::max(s.high.x * side, s.low.x * side) > plan.inner + 0.5f;
        whole_[id] = inside(plan, {s.low.z, s.low.y}, 0.06f) && inside(plan, {s.high.z, s.low.y}, 0.06f) && inside(plan, {s.low.z, std::min(s.high.y, mid.y)}, 0.06f);
    }
    float reach = 0;
    std::vector<std::vector<Corner>> panel, backing;
    auto line = [&](size_t part, const std::vector<Corner>& face) {
        if (!panes || face.size() < 3 || (part < clear.size() && clear[part])) return;
        V m, flat = use::cross(face[1].at - face[0].at, face[2].at - face[0].at);
        for (auto& c : face) m = m + c.at * (1.f / (float)face.size());
        if (flat.x * side >= 0.25f * use::length(flat) && under(m) < 0.05f) backing.push_back(face);
    };
    float bottom = 9;
    for (auto& p : plan.outline) bottom = std::min(bottom, p.y);
    for (size_t part = 0; part < whole.parts.size(); part++) {
        auto& list = whole.parts[part];
        for (size_t i = 0; i + 2 < list.size(); i += 3) {
            std::vector<Corner> face = {whole.corners[list[i]], whole.corners[list[i + 1]], whole.corners[list[i + 2]]};
            if (carried[group[list[i]]]) {
                add(out.door, part, face);
                if (Span& s = spans[group[list[i]]]; s.high.y - s.low.y > 0.22f) line(part, face);
                continue;
            }
            V flat = use::cross(face[1].at - face[0].at, face[2].at - face[0].at);
            float l = use::length(flat), least = std::min({face[0].at.x * side, face[1].at.x * side, face[2].at.x * side});
            bool seat = part < stays.size() && stays[part] && !card[group[list[i]]];
            if (l < 1e-9f || (shell.empty() && flat.x * side / l < 0.25f) || least < plan.inner || (seat && !shell.empty())) {
                add(out.body, part, face);
                continue;
            }
            const std::vector<Corner> uncut = face;
            std::vector<std::vector<Corner>> rest;
            for (size_t e = 0; e < plan.outline.size() && !face.empty(); e++) {
                Point a = plan.outline[e], b = plan.outline[(e + 1) % plan.outline.size()];
                std::vector<Corner> in, off;
                for (size_t k = 0; k < face.size(); k++) {
                    const Corner &p = face[k], &q = face[(k + 1) % face.size()];
                    float dp = edge(a, b, {p.at.z, p.at.y}), dq = edge(a, b, {q.at.z, q.at.y});
                    (dp >= 0 ? in : off).push_back(p);
                    if ((dp >= 0) != (dq >= 0)) {
                        Corner c = mix(p, q, dp / (dp - dq));
                        in.push_back(c), off.push_back(c);
                    }
                }
                rest.push_back(off), face = in;
            }
            if (!shell.empty() && face.size() > 2) {
                V m;
                for (auto& c : face) m = m + c.at * (1.f / (float)face.size());
                float below = under(m), turn = std::fabs(flat.x) / l, slope = std::sqrt(std::max(0.f, 1 - turn * turn)) / std::max(turn, 0.2f), loose = 0.02f + 0.02f * slope;
                bool sill = m.y < bottom + 0.07f && turn < 0.6f, front = m.z > plan.hinge() - 0.1f;
                if (below > 0.04f + loose && (below > plan.depth || sill || front || turn < 0.25f) && !(whole_[group[list[i]]] && below < plan.depth && !sill)) {
                    add(out.body, part, uncut);
                    continue;
                }
                if (below > 0.04f + loose && !whole_[group[list[i]]]) face.clear();
                else if (below <= loose && flat.x * side / l >= 0.25f && !(part < clear.size() && clear[part])) backing.push_back(face);
            }
            if (V m = face.size() > 2 ? (face[0].at + face[1].at + face[2].at) * (1 / 3.f) : V{}; panes && face.size() > 2 && under(m) > 0.15f && under(m) < 2) {
                add(out.body, part, uncut);
                continue;
            }
            line(part, face);
            for (auto& off : rest) add(out.body, part, off);
            add(out.door, part, face);
            if (face.size() > 2 && flat.x * side / l >= 0.25f) panel.push_back(face);
            for (auto& c : face) reach = std::max(reach, c.at.x * side);
        }
    }
    auto skin = [&](Point p) {
        float best = -1;
        for (auto& face : panel)
            for (size_t i = 2; i < face.size(); i++) {
                V a = face[0].at, b = face[i - 1].at, c = face[i].at;
                float det = (b.y - c.y) * (a.z - c.z) + (c.z - b.z) * (a.y - c.y);
                if (std::fabs(det) < 1e-9f) continue;
                float u = ((b.y - c.y) * (p.z - c.z) + (c.z - b.z) * (p.y - c.y)) / det, v = ((c.y - a.y) * (p.z - c.z) + (a.z - c.z) * (p.y - c.y)) / det, w = 1 - u - v;
                if (u < -0.002f || v < -0.002f || w < -0.002f) continue;
                best = std::max(best, (a.x * u + b.x * v + c.x * w) * side);
            }
        return best;
    };
    Point middle;
    for (auto& p : plan.outline) middle.z += p.z / plan.outline.size(), middle.y += p.y / plan.outline.size();
    constexpr int around = 8, rings = 4;
    std::vector<std::vector<V>> front(rings + 1), back(rings + 1);
    size_t n = plan.outline.size();
    float last = reach;
    for (int r = 0; r <= rings; r++)
        for (size_t e = 0; e < n; e++)
            for (int k = 0; k < around; k++) {
                float t = (float)k / around, near_ = 0.997f * r / rings;
                Point a = plan.outline[e], b = plan.outline[(e + 1) % n], p{a.z + (b.z - a.z) * t, a.y + (b.y - a.y) * t};
                p = {middle.z + (p.z - middle.z) * near_, middle.y + (p.y - middle.y) * near_};
                float x = skin(p);
                if (x < 0) x = last;
                last = x;
                front[r].push_back({(x - 0.004f) * side, p.y, p.z}), back[r].push_back({(x - plan.thick) * side, p.y, p.z});
            }
    auto quad = [&](V a, V b, V c, V d, V want) {
        V flat = use::cross(b - a, c - a) + use::cross(c - a, d - a);
        float l = use::length(flat);
        if (l < 1e-9f) return;
        flat = flat * (1 / l);
        if (use::dot(flat, want) < 0) std::swap(b, d), flat = flat * -1.f;
        add(out.lining, 0, {{a, flat, 0, 0}, {b, flat, 1, 0}, {c, flat, 1, 1}, {d, flat, 0, 1}});
    };
    int all = (int)n * around;
    V centre{(reach - plan.thick / 2) * side, middle.y, middle.z};
    if (!backing.empty()) {
        std::map<std::pair<std::tuple<int, int, int>, std::tuple<int, int, int>>, std::pair<V, V>> open;
        auto key = [](V p) { return std::make_tuple((int)std::lround(p.x * 1000), (int)std::lround(p.y * 1000), (int)std::lround(p.z * 1000)); };
        V in{-plan.thick * side, 0, 0}, skinned{-0.002f * side, 0, 0};
        for (auto& face : backing) {
            std::vector<Corner> back;
            for (size_t k = face.size(); k-- > 0;) back.push_back({face[k].at + in, face[k].normal * -1.f, face[k].u, face[k].v});
            add(out.lining, 0, back);
            for (size_t k = 0; k < face.size(); k++) {
                V a = face[k].at, b = face[(k + 1) % face.size()].at;
                auto ka = key(a), kb = key(b);
                if (ka == kb) continue;
                if (auto twin = open.find({kb, ka}); twin != open.end()) open.erase(twin);
                else open[{ka, kb}] = {a, b};
            }
        }
        for (auto& [_, e] : open) {
            V a = e.first, b = e.second, flat = use::cross(b - a, V{(float)side, 0, 0});
            if (float l = use::length(flat); l > 1e-5f) quad(a + skinned, b + skinned, b + in, a + in, flat * (1 / l));
        }
        all = 0;
    }
    for (int k = 0; k < all; k++) {
        int next = (k + 1) % all;
        for (int r = 0; r < rings; r++) quad(back[r][k], back[r][next], back[r + 1][next], back[r + 1][k], {(float)-side, 0, 0});
        V outward = front[rings][k] - centre;
        outward.x = 0;
        quad(front[rings][k], front[rings][next], back[rings][next], back[rings][k], outward);
    }
    float deep = skin({plan.hinge() - 0.02f, middle.y});
    out.hinge = {(deep < 0 ? reach : deep) * side, 0, plan.hinge()};
    return out;
}

static int widthOf(int format) { return format == 0 ? 4 : format == 1 || format == 4 || format == 5 ? 2 : format == 2 || format == 3 ? 1 : 0; }

static float half(uint16_t v) {
    int e = v >> 10 & 31, m = v & 1023;
    float f = e == 0 ? std::ldexp((float)m, -24) : e == 31 ? 0.f : std::ldexp((float)(m + 1024), e - 25);
    return v & 0x8000 ? -f : f;
}

static float number(const uint8_t* p, int format) {
    if (format == 0) { float f; std::memcpy(&f, p, 4); return f; }
    if (format == 2) return (float)*p / 255.f;
    if (format == 3) return std::max(-1.f, (float)(int8_t)*p / 127.f);
    uint16_t v;
    std::memcpy(&v, p, 2);
    return format == 1 ? half(v) : format == 4 ? (float)v / 65535.f : std::max(-1.f, (float)(int16_t)v / 32767.f);
}

static bool take(const Packed& p, const Channel& c, int i, int many, float* out) {
    int wide = widthOf(c.format);
    if (!wide || c.stream < 0 || c.stream > 3) return false;
    auto& bytes = p.streams[c.stream];
    size_t from = (size_t)i * (size_t)p.stride[c.stream] + (size_t)c.offset;
    if (from + (size_t)(many * wide) > bytes.size()) return false;
    for (int k = 0; k < many; k++) out[k] = number(bytes.data() + from + (size_t)(k * wide), c.format);
    return true;
}

bool unpack(const Packed& p, int corners, Shape& out) {
    Shape s;
    s.corners.resize((size_t)std::max(corners, 0));
    for (int i = 0; i < corners; i++) {
        float at[3], normal[3] = {0, 1, 0}, uv[2] = {};
        if (!take(p, p.at, i, 3, at) || !std::isfinite(at[0] + at[1] + at[2])) return false;
        take(p, p.normal, i, 3, normal), take(p, p.uv, i, 2, uv);
        s.corners[(size_t)i] = {{at[0], at[1], at[2]}, {normal[0], normal[1], normal[2]}, uv[0], uv[1]};
    }
    size_t each = p.wide ? 4 : 2;
    for (auto& part : p.parts) {
        auto& list = s.parts.emplace_back();
        if (((size_t)part.start + part.count) * each > p.index.size()) return false;
        for (size_t k = part.start; k < (size_t)part.start + part.count / 3 * 3; k++) {
            uint32_t v = 0;
            std::memcpy(&v, p.index.data() + k * each, each);
            if (v + part.base >= (uint32_t)corners) return false;
            list.push_back((int)(v + part.base));
        }
    }
    if (!s.triangles()) return false;
    out = std::move(s);
    return true;
}

V swing(V p, V hinge, int side, float degrees) {
    float a = degrees * 3.14159265f / 180 * side, c = std::cos(a), s = std::sin(a);
    V d = p - hinge;
    return {hinge.x + d.x * c - d.z * s, p.y, hinge.z + d.x * s + d.z * c};
}
}
