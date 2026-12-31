#include "glass_break.hpp"

namespace panes {
static Quat turnBy(Vec3 spin, float dt) {
    float rate = length(spin), half = rate * dt / 2;
    if (half < 1e-6f) return {};
    Vec3 axis = spin * (std::sin(half) / rate);
    return {axis.x, axis.y, axis.z, std::cos(half)};
}

static Quat tidy(Quat q) {
    float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return l < 1e-6f ? Quat{} : Quat{q.x / l, q.y / l, q.z / l, q.w / l};
}

Sheet Swarm::posed() const {
    Sheet now;
    now.points.resize(of.size());
    now.normals.resize(of.size());
    for (size_t i = 0; i < of.size(); i++) {
        const Shard& s = shards[of[i]];
        now.points[i] = s.at + turned(s.turn, base.points[i]) - origin;
        now.normals[i] = turned(s.turn, base.normals[i]);
    }
    return now;
}

Swarm swarmOf(const Flat& flat, const Pose& pose, cut::P hit, Vec3 push, float force, uint32_t seed, bool open, int wanted) {
    Swarm b;
    cut::Dice dice(seed ^ 0xa5a5u);
    b.origin = pose.out(flat.at(hit));
    Vec3 out = turned(pose.turn, flat.n);
    float room = std::sqrt(std::max(cut::area(flat.rim), 0.01f));
    auto pieces = cut::shatter(flat.rim, hit, seed, wanted);
    if ((int)pieces.size() > wanted * 2) {
        std::sort(pieces.begin(), pieces.end(), [](auto& x, auto& y) { return cut::area(x) > cut::area(y); });
        pieces.resize(wanted * 2);
    }
    for (auto& piece : pieces) {
        cut::P centre = cut::middle(piece);
        Vec3 middle = flat.at(centre, open ? 0 : 0.012f);
        std::vector<Vec3> front;
        for (cut::P p : piece) front.push_back(turned(pose.turn, flat.at(p, open ? 0 : 0.012f) - middle));
        b.base.plate(0, front, cut::triangulate(piece), out, 0.004f);
        b.of.resize(b.base.points.size(), (int)b.shards.size());
        Shard s;
        s.at = pose.out(middle);
        s.face = out;
        s.size = std::sqrt(cut::area(piece));
        float nearness = std::exp(-cut::length(centre - hit) / (0.35f * room + 0.05f));
        Vec3 spray = pose.out(middle) - b.origin;
        float along = open && dice.unit() < 0.72f ? 1.f : -0.45f;
        Vec3 way = push * along;
        if (!open) way = out * std::max(0.35f, std::fabs(dot(push, out)));
        s.speed = way * (force * (0.25f + nearness) * dice.range(0.35f, 1.f)) + unit(spray) * (force * 0.35f * nearness) + Vec3{dice.range(-0.35f, 0.35f), dice.range(-0.3f, 0.5f) * (0.4f + nearness), dice.range(-0.35f, 0.35f)};
        float whirl = 2 + 9 * nearness;
        s.spin = {dice.range(-whirl, whirl), dice.range(-whirl, whirl) * 0.5f, dice.range(-whirl, whirl)};
        b.shards.push_back(s);
    }
    return b;
}

static void lie(Shard& s, float dt) {
    Vec3 n = turned(s.turn, s.face), want{0, n.y < 0 ? -1.f : 1.f, 0}, axis = cross(n, want);
    float off = length(axis);
    if (off > 0.01f) {
        float angle = std::asin(std::min(off, 1.f)), part = std::min(1.f, dt * 14);
        s.turn = tidy(times(turnBy(axis * (angle / off), part), s.turn));
    }
    float drag = std::max(0.f, 1 - dt * 7);
    s.speed = {s.speed.x * drag, 0, s.speed.z * drag};
    if (off < 0.03f && std::fabs(s.speed.x) + std::fabs(s.speed.z) < 0.03f) s.still = true;
}

static void drop(Shard& s, float dt) {
    s.speed.y -= 9.81f * dt;
    float drag = std::max(0.f, 1 - dt * (0.15f + 0.12f / (s.size + 0.1f)));
    s.speed = {s.speed.x * drag, s.speed.y, s.speed.z * drag};
    s.at = s.at + s.speed * dt;
    s.turn = tidy(times(turnBy(s.spin, dt), s.turn));
    if (s.at.y > s.floor + 0.006f) return;
    s.at.y = s.floor + 0.006f;
    if (!s.bounced && s.speed.y < -1.6f) {
        s.bounced = true;
        s.speed = {s.speed.x * 0.55f, s.speed.y * -0.2f, s.speed.z * 0.55f};
        s.spin = s.spin * 0.5f;
        return;
    }
    s.down = true;
}

void glide(Shard& s, float dt) {
    if (!s.down) return drop(s, dt);
    s.at = s.at + s.speed * dt;
    lie(s, dt);
}
}
