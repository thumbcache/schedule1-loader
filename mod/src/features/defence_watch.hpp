#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <vector>

namespace defence::watch {
struct P { float x = 0, y = 0, z = 0; };
inline float flat(P a, P b) { return std::hypot(a.x - b.x, a.z - b.z); }

inline std::vector<P> ring(P low, P high, float out, float every) {
    low.x -= out, low.z -= out, high.x += out, high.z += out;
    const P corners[] = {{low.x, low.y, low.z}, {high.x, low.y, low.z}, {high.x, low.y, high.z}, {low.x, low.y, high.z}};
    std::vector<P> all;
    if (!(high.x - low.x < 200) || !(high.z - low.z < 200) || every < 0.5f) return all;
    for (int i = 0; i < 4; i++) {
        P a = corners[i], b = corners[(i + 1) % 4];
        int parts = std::max(1, (int)std::lround(flat(a, b) / every));
        for (int k = 0; k < parts; k++) all.push_back({a.x + (b.x - a.x) * k / parts, a.y, a.z + (b.z - a.z) * k / parts});
    }
    return all;
}

inline int startAt(int walker, int walkers, int points) { return points < 1 ? 0 : (int)((long long)walker * points / std::max(1, walkers)) % points; }
inline bool staysPut(int post, int guards) { return post == 0 && guards >= 2; }

struct Round {
    static constexpr float stuck = 30;
    int at = 0, way = 1;
    float pause = 0, since = 0;

    bool step(int points, bool there, float dt, unsigned luck) {
        if (points < 1) return false;
        at = std::clamp(at, 0, points - 1);
        if (pause > 0) return (pause -= dt) <= 0 ? next(points, luck) : false;
        if (there) return pause = luck % 3 ? 0.6f : 3.f + (float)(luck / 3 % 6), false;
        return (since += dt) > stuck ? next(points, luck) : false;
    }

private:
    bool next(int points, unsigned luck) {
        if (luck / 18 % 9 == 0) way = -way;
        at = (at + way + points) % points, pause = since = 0;
        return true;
    }
};

struct Passer { uint64_t who = 0; float away = 0; };
class Gate {
public:
    static constexpr float reach = 5, patience = 3, rest = 60;
    uint64_t step(const std::vector<Passer>& close, bool free, float dt) {
        for (auto it = known.begin(); it != known.end();) {
            bool here = std::any_of(close.begin(), close.end(), [&](const Passer& p) { return p.who == it->first && p.away < reach; });
            it->second.quiet = std::max(0.f, it->second.quiet - dt);
            if (!here) it->second.stood = 0;
            it = !here && it->second.quiet <= 0 ? known.erase(it) : std::next(it);
        }
        const Passer* best = nullptr;
        for (auto& p : close) {
            if (!p.who || !(p.away < reach)) continue;
            Seen& s = known[p.who];
            if (s.quiet > 0) continue;
            if ((s.stood += dt) >= patience && (!best || p.away < best->away)) best = &p;
        }
        if (!best || !free) return 0;
        known[best->who] = {0, rest};
        return best->who;
    }
    void clear() { known.clear(); }
    size_t size() const { return known.size(); }

private:
    struct Seen { float stood = 0, quiet = 0; };
    std::map<uint64_t, Seen> known;
};

inline P between(P guarded, P stranger, float gap) {
    float away = flat(guarded, stranger), part = away < 0.01f ? 0 : std::min(gap, away * 0.6f) / away;
    return {stranger.x + (guarded.x - stranger.x) * part, stranger.y, stranger.z + (guarded.z - stranger.z) * part};
}
inline P awayFrom(P guarded, P stranger, P out, float length) {
    P way{stranger.x - guarded.x + out.x * 2, 0, stranger.z - guarded.z + out.z * 2};
    float size = std::hypot(way.x, way.z);
    if (size < 0.01f) way = {0, 0, 1}, size = 1;
    return {stranger.x + way.x / size * length, stranger.y, stranger.z + way.z / size * length};
}
}
