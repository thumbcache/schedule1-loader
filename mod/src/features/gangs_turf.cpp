#include "gangs_turf.hpp"
#include <algorithm>
#include <cmath>

namespace gangs {
static constexpr float reach = 46, soft = 7;

bool sound(const Sheet& s) {
    float d = s.right.x * s.forward.y - s.right.y * s.forward.x;
    return std::isfinite(d) && std::fabs(d) > 1e-6f && std::isfinite(s.at.x) && std::isfinite(s.at.y);
}

unsigned sideColour(int side) { return side == 0 ? 0x54E717 : side > 0 && side <= crews ? crewList[side - 1].colour : 0xBCBCBC; }

Turf survey(const Sheet& s, int size) {
    Turf t;
    if (!sound(s) || size < 8) return t;
    t.size = size, t.low = {1e9f, 1e9f}, t.high = {-1e9f, -1e9f};
    for (auto& one : streets)
        for (auto& p : one.spots)
            for (float x : {-reach, reach})
                for (float z : {-reach, reach}) {
                    Flat q = s.put(p.x + x, p.z + z);
                    t.low = {std::min(t.low.x, q.x), std::min(t.low.y, q.y)}, t.high = {std::max(t.high.x, q.x), std::max(t.high.y, q.y)};
                }
    size_t n = size_t(size) * size;
    t.street.assign(n, -1), t.other.assign(n, -1), t.edge.assign(n, 255), t.rim.assign(n, 0);
    float d = s.right.x * s.forward.y - s.right.y * s.forward.x;
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            float u = t.low.x + (t.high.x - t.low.x) * (x + 0.5f) / size - s.at.x, v = t.low.y + (t.high.y - t.low.y) * (y + 0.5f) / size - s.at.y;
            float wx = (u * s.forward.y - v * s.forward.x) / d, wz = (v * s.right.x - u * s.right.y) / d;
            float a = 1e9f, b = 1e9f;
            int first = -1, second = -1;
            for (int i = 0; i < (int)streets.size(); i++) {
                float least = 1e9f;
                for (auto& p : streets[i].spots) least = std::min(least, std::hypot(p.x - wx, p.z - wz));
                if (least < a) b = a, second = first, a = least, first = i;
                else if (least < b) b = least, second = i;
            }
            if (a >= reach) continue;
            size_t k = size_t(y) * size + x;
            t.street[k] = (signed char)first;
            if (b < reach) t.other[k] = (signed char)second;
            t.edge[k] = (unsigned char)std::clamp((b - a) * 20.f, 0.f, 255.f);
            t.rim[k] = (unsigned char)(std::min(1.f, (reach - a) / soft) * 255);
        }
    return t;
}

std::vector<Shade> shades(const Board& b, const bool* open) {
    std::vector<Shade> out(streets.size());
    if (!b.begun) return out;
    for (int s = 0; s < (int)streets.size(); s++)
        if (open[streets[s].region]) out[s].owner = ownerOf(b, s);
    for (auto& i : b.incidents)
        if (i.kind != Kind::Robbery && out[i.street].owner >= 0) out[i.street].rival = i.kind == Kind::Takeover ? 0 : i.gang + 1;
    return out;
}

std::vector<unsigned char> paintTurf(const Turf& t, const std::vector<Shade>& all) {
    std::vector<unsigned char> out(size_t(t.size) * t.size * 4, 0);
    for (size_t k = 0; k < t.street.size(); k++) {
        int s = t.street[k];
        if (s < 0 || s >= (int)all.size() || all[s].owner < 0) continue;
        int x = int(k % t.size), y = int(k / t.size), side = all[s].owner;
        if (all[s].rival >= 0 && (x + y) / std::max(2, t.size / 64) % 2) side = all[s].rival;
        int next = t.other[k] < 0 ? -1 : all[t.other[k]].owner;
        float line = t.edge[k] < 44 && next != all[s].owner ? 1 - t.edge[k] / 44.f : 0, rim = t.rim[k] / 255.f;
        float alpha = (0.34f + 0.46f * line) * rim;
        unsigned c = sideColour(side);
        out[k * 4] = c >> 16 & 255, out[k * 4 + 1] = c >> 8 & 255, out[k * 4 + 2] = c & 255, out[k * 4 + 3] = (unsigned char)(alpha * 255);
    }
    return out;
}
}
