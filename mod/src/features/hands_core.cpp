#include "hands_core.hpp"
#include <cstring>

namespace hands {
static_assert(sizeof(V) == 12);

bool read(const std::string& bytes, Skin& s) {
    struct { char magic[4]; uint32_t version, points, index; } h;
    if (bytes.size() < sizeof h) return false;
    memcpy(&h, bytes.data(), sizeof h);
    if (memcmp(h.magic, "LSKN", 4) || h.version != 1 || !h.points || h.points > 60000 || !h.index || h.index % 3 || h.index > 400000) return false;
    if (bytes.size() != sizeof h + boneCount * 24 + size_t(h.points) * 32 + size_t(h.index) * 4) return false;
    const char* at = bytes.data() + sizeof h;
    auto take = [&](void* to, size_t size) { memcpy(to, at, size), at += size; };
    for (int i = 0; i < boneCount; i++) take(&s.head[i], 12), take(&s.tail[i], 12);
    s.points.resize(h.points), s.normals.resize(h.points), s.bones.resize(h.points * 4), s.weights.resize(h.points * 4), s.index.resize(h.index);
    take(s.points.data(), h.points * 12), take(s.normals.data(), h.points * 12), take(s.bones.data(), h.points * 4), take(s.weights.data(), h.points * 4), take(s.index.data(), h.index * 4);
    for (auto b : s.bones) if (b >= boneCount) return false;
    for (auto i : s.index) if (i >= h.points) return false;
    for (auto& p : s.points) if (!(use::length(p) < 1)) return false;
    return true;
}

Skin mirrored(const Skin& s) {
    Skin m = s;
    for (auto* list : {&m.points, &m.normals}) for (V& p : *list) p.x = -p.x;
    for (int i = 0; i < boneCount; i++) m.head[i].x = -m.head[i].x, m.tail[i].x = -m.tail[i].x;
    for (size_t i = 0; i < m.index.size(); i += 3) std::swap(m.index[i + 1], m.index[i + 2]);
    return m;
}

float thickOf(int finger) { return finger == 0 ? 0.0095f : finger == 4 ? 0.007f : 0.0082f; }

Fingers loose(float curl) {
    Fingers f;
    for (int i = 1; i < 5; i++) {
        float c = curl * (0.9f + i * 0.05f);
        f.bend[i][0] = c * 0.9f, f.bend[i][1] = c * 1.05f, f.bend[i][2] = c * 0.6f;
    }
    f.bend[0][0] = curl * 0.15f, f.bend[0][1] = curl * 0.3f, f.bend[0][2] = curl * 0.45f, f.across = curl * 0.45f;
    return f;
}

Fingers mixed(const Fingers& a, const Fingers& b, float t) {
    Fingers f;
    for (int i = 0; i < 5; i++) for (int k = 0; k < 3; k++) f.bend[i][k] = use::mix(a.bend[i][k], b.bend[i][k], t);
    f.across = use::mix(a.across, b.across, t);
    return f;
}

static Q bendOf(const Skin& s, const Fingers& f, int finger, int k) {
    int bone = 1 + finger * 3 + k;
    V along = use::unit(s.tail[bone] - s.head[bone]);
    float side = s.head[1].x > 0 ? 1.f : -1.f;
    if (finger) return use::around(use::cross(along, {0, 0, 1}), f.bend[finger][k]);
    Q q = use::around(use::cross(along, use::unit(V{-side, 0.25f, 0.35f})), f.bend[0][k]);
    return k ? q : use::around({0, side, 0}, -f.across) * q;
}

Joints jointsOf(const Skin& s, const Fingers& f) {
    Joints j;
    j.at[0] = s.head[0];
    for (int finger = 0; finger < 5; finger++)
        for (int k = 0; k < 3; k++) {
            int bone = 1 + finger * 3 + k, parent = k ? bone - 1 : 0;
            j.at[bone] = j.at[parent] + use::turn(j.turn[parent], s.head[bone] - s.head[parent]);
            j.turn[bone] = j.turn[parent] * bendOf(s, f, finger, k);
        }
    return j;
}

static float between(V a, V b, V c, V d) {
    V u = b - a, v = d - c, w = a - c;
    float uu = use::dot(u, u), uv = use::dot(u, v), vv = use::dot(v, v), uw = use::dot(u, w), vw = use::dot(v, w), den = uu * vv - uv * uv;
    float s = den > 1e-12f ? use::clamp01((uv * vw - vv * uw) / den) : 0, t = use::clamp01((uv * s + vw) / vv);
    s = use::clamp01((uv * t - uw) / uu);
    return use::length(w + u * s - v * t);
}

float gapTo(const Skin& s, const Joints& j, int bone, const Rod& rod) {
    V tip = j.at[bone] + use::turn(j.turn[bone], s.tail[bone] - s.head[bone]), along = use::unit(rod.along) * rod.half;
    return between(j.at[bone], tip, rod.at - along, rod.at + along) - rod.radius - thickOf((bone - 1) / 3);
}

Fingers around(const Skin& s, const Rod& rod) {
    static const float most[3] = {88, 105, 72};
    Fingers f;
    for (int finger = 1; finger < 5; finger++) {
        float* bend = f.bend[finger];
        int held = 0;
        for (int step = 0; step < 90 && held < 3; step++) {
            for (int k = held; k < 3; k++) bend[k] = std::min(most[k], bend[k] + most[k] / 80);
            Joints j = jointsOf(s, f);
            for (int n = 2; n >= held; n--)
                if (gapTo(s, j, 1 + finger * 3 + n, rod) < 0) held = n + 1;
        }
        if (!held) bend[0] = 70, bend[1] = 80, bend[2] = 45;
    }
    float best = 1e9f;
    Fingers pick = f;
    V middle = use::mix(s.head[7], s.head[4], 0.5f);
    for (float across = 0; across <= 75; across += 7.5f)
        for (float a = -10; a <= 40; a += 5)
            for (float b = 0; b <= 60; b += 10)
                for (float c = 0; c <= 60; c += 10) {
                    Fingers t = f;
                    t.across = across, t.bend[0][0] = a, t.bend[0][1] = b, t.bend[0][2] = c;
                    Joints j = jointsOf(s, t);
                    float cost = 0;
                    for (int n = 1; n < 4; n++) {
                        float gap = gapTo(s, j, n, rod);
                        cost += gap < 0 ? -gap * 12 : n == 3 ? gap * 5 : n == 2 ? gap * 2 : 0;
                    }
                    V tip = j.at[3] + use::turn(j.turn[3], s.tail[3] - s.head[3]);
                    for (int n = 4; n < boneCount; n++) {
                        V end = j.at[n] + use::turn(j.turn[n], s.tail[n] - s.head[n]);
                        cost += std::max(0.f, 0.016f - between(j.at[3], tip, j.at[n], end)) * 6;
                    }
                    cost += use::length(tip - (middle + V{0, 0, rod.at.z + rod.radius})) * 0.5f + (across + std::abs(a) + b + c) * 0.00002f;
                    if (cost < best) best = cost, pick = t;
                }
    return pick;
}

Fingers pinch(const Skin& s, V point) {
    Fingers f = loose(62);
    f.bend[2][0] = 52, f.bend[2][1] = 62;
    auto reach = [&](int finger, auto&& set, auto&& tries) {
        float best = 1e9f;
        Fingers pick = f;
        tries([&](float a, float b, float c, float d) {
            Fingers t = f;
            set(t, a, b, c, d);
            Joints j = jointsOf(s, t);
            int bone = 3 + finger * 3;
            V pad = j.at[bone] + use::turn(j.turn[bone], (s.tail[bone] - s.head[bone]) * 0.72f);
            float off = std::abs(use::length(pad - point) - thickOf(finger)) + (a + b + c + d) * 0.00001f;
            V side = use::unit(pad - point);
            off += 0.004f * (1 + (finger ? -side.y : side.y));
            if (off < best) best = off, pick = t;
        });
        f = pick;
    };
    reach(1, [](Fingers& t, float a, float b, float c, float) { t.bend[1][0] = a, t.bend[1][1] = b, t.bend[1][2] = c; }, [](auto&& go) { for (float a = 0; a <= 85; a += 5) for (float b = 10; b <= 95; b += 5) for (float c = 5; c <= 50; c += 9) go(a, b, c, 0); });
    reach(0, [](Fingers& t, float a, float b, float c, float d) { t.across = d, t.bend[0][0] = a, t.bend[0][1] = b, t.bend[0][2] = c; }, [](auto&& go) { for (float d = 0; d <= 75; d += 5) for (float a = 0; a <= 40; a += 5) for (float b = 0; b <= 50; b += 7) for (float c = 0; c <= 45; c += 9) go(a, b, c, d); });
    return f;
}

void shape(const Skin& s, const Fingers& f, Q fore, V* points, V* normals) {
    Joints j = jointsOf(s, f);
    for (size_t i = 0; i < s.points.size(); i++) {
        V p, n;
        for (int k = 0; k < 4; k++) {
            float w = s.weights[i * 4 + k] / 255.f;
            if (w <= 0) continue;
            int b = s.bones[i * 4 + k];
            p = p + (j.at[b] + use::turn(j.turn[b], s.points[i] - s.head[b])) * w, n = n + use::turn(j.turn[b], s.normals[i]) * w;
        }
        if (float back = use::ramp(-s.points[i].y, -0.015f, 0.035f); back > 0) {
            Q q = use::mix(Q{}, fore, back);
            p = use::turn(q, p), n = use::turn(q, n);
        }
        points[i] = p, normals[i] = use::unit(n);
    }
}
}
