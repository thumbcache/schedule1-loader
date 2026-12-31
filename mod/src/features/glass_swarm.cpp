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

static constexpr float gravity = 9.81f;

void Swarm::pose(Vec3* points, Vec3* normals) const {
    for (size_t i = 0; i < of.size(); i++) {
        const Shard& s = shards[of[i]];
        points[i] = s.at + turned(s.turn, base.points[i]) - origin;
        normals[i] = turned(s.turn, base.normals[i]);
    }
}

Sheet Swarm::posed() const {
    Sheet now;
    now.points.resize(of.size());
    now.normals.resize(of.size());
    pose(now.points.data(), now.normals.data());
    return now;
}

static void begin(Shard& s, cut::Dice& dice) {
    float lean = dice.unit() < 0.3f ? 0.16f : 0.05f, angle = dice.range(0, 6.2831853f), high = lean * dice.unit();
    s.want = unit({std::cos(angle) * high, 1, std::sin(angle) * high});
    s.lift = 0.003f + s.reach * high * 0.7f + dice.unit() * 0.004f;
}

static void addChips(Swarm& b, const Flat& flat, const Pose& pose, const Blow& blow, float room, cut::Dice& dice) {
    Vec3 out = turned(pose.turn, flat.n), u = turned(pose.turn, flat.u), v = turned(pose.turn, flat.v);
    int many = std::clamp(blow.wanted * 3 / 4, 6, 70);
    for (int i = 0; i < many; i++) {
        float angle = dice.range(0, 6.2831853f), away = room * 0.3f * dice.unit() * dice.unit(), size = dice.range(0.0025f, 0.009f);
        cut::P way{std::cos(angle), std::sin(angle)}, at = blow.at + way * away;
        if (!cut::inside(flat.rim, at)) at = blow.at;
        Shard s;
        s.chip = true;
        s.at = pose.out(flat.at(at, blow.open ? 0 : 0.015f));
        s.face = out, s.size = size, s.reach = size;
        float along = blow.open && dice.unit() < 0.35f ? -0.5f : 1.f;
        Vec3 push = blow.open ? blow.push * along : out * 0.8f;
        s.speed = push * (blow.force * dice.range(0.3f, 1.5f)) + (u * way.x + v * way.y) * (blow.force * dice.range(0.05f, 0.5f)) + Vec3{0, dice.range(-0.3f, 1.1f), 0};
        s.spin = {dice.range(-25, 25), dice.range(-25, 25), dice.range(-25, 25)};
        begin(s, dice);
        Vec3 p[3];
        for (int k = 0; k < 3; k++) {
            float turn = 2.0943951f * (k + dice.range(-0.25f, 0.25f));
            p[k] = (u * std::cos(turn) + v * std::sin(turn)) * size;
        }
        b.base.triangle(1, p[0], p[1], p[2], out);
        b.base.triangle(1, p[0], p[2], p[1], out * -1);
        b.of.resize(b.base.points.size(), (int)b.shards.size());
        b.shards.push_back(s);
    }
}

static void launch(Clump& c, const Swarm& b, const Pose& pose, const Flat& flat, const Blow& blow, float room, cut::Dice& dice) {
    Vec3 out = turned(pose.turn, flat.n), spray = c.at - b.origin;
    float away = length(spray), nearness = std::exp(-away / (0.22f * room + 0.05f));
    float along = blow.open && dice.unit() < 0.25f ? -0.4f : 1.f;
    Vec3 way = blow.open ? blow.push * along : out * std::max(0.35f, std::fabs(dot(blow.push, out)));
    c.speed = way * (blow.force * (0.07f + nearness) * dice.range(0.5f, 1.1f)) + unit(spray) * (blow.force * 0.3f * nearness);
    c.speed = c.speed + Vec3{dice.range(-0.15f, 0.15f), dice.range(-0.2f, 0.7f) * nearness, dice.range(-0.15f, 0.15f)};
    float whirl = 0.9f + 9 * nearness;
    c.spin = {dice.range(-whirl, whirl), dice.range(-whirl, whirl) * 0.4f, dice.range(-whirl, whirl)};
    float late = std::clamp(away / std::max(room, 0.05f), 0.f, 1.4f) * std::clamp(4 / std::max(blow.force, 1.f), 0.4f, 1.3f);
    c.wait = nearness > 0.45f ? 0 : late * dice.range(0.02f, 0.24f);
    if (nearness < 0.3f && dice.unit() < 0.14f) c.wait += dice.range(0.3f, 1.2f);
}

Swarm swarmOf(const Site& site, const Pose& pose, const Blow& blow) {
    Swarm b;
    const Flat& flat = site.flat;
    cut::Dice dice(blow.seed ^ 0xa5a5u);
    b.origin = pose.out(flat.at(blow.at));
    Vec3 out = turned(pose.turn, flat.n);
    float room = std::sqrt(std::max(cut::area(flat.rim), 0.01f)), lift = blow.open ? 0 : 0.012f;
    b.reach = room;
    auto made = cut::shatter(flat.rim, blow.at, blow.seed, blow.wanted, site.make);
    auto& pieces = made.fall;
    size_t most = site.make == cut::Make::Plain ? size_t(blow.wanted) * 2 : 240;
    if (pieces.size() > most) {
        std::nth_element(pieces.begin(), pieces.begin() + most, pieces.end(), [](auto& x, auto& y) { return cut::area(x.shape) > cut::area(y.shape); });
        pieces.resize(most);
    }
    std::map<int, int> index;
    std::vector<float> weight;
    std::vector<Vec3> front;
    for (auto& piece : pieces) {
        auto [it, fresh] = index.try_emplace(piece.clump, (int)b.clumps.size());
        if (fresh) b.clumps.emplace_back(), weight.push_back(0);
        Vec3 middle = flat.at(cut::middle(piece.shape), lift);
        float area = cut::area(piece.shape);
        front.clear();
        Shard s;
        for (cut::P p : piece.shape) {
            front.push_back(turned(pose.turn, flat.at(p, lift) - middle));
            s.reach = std::max(s.reach, length(front.back()));
        }
        b.base.plate(0, 1, front, out, 0.005f);
        b.of.resize(b.base.points.size(), (int)b.shards.size());
        s.at = pose.out(middle), s.face = out, s.size = std::sqrt(area), s.clump = it->second;
        begin(s, dice);
        Clump& c = b.clumps[it->second];
        c.at = c.at + s.at * area;
        weight[it->second] += area;
        b.shards.push_back(s);
    }
    for (size_t i = 0; i < b.clumps.size(); i++) {
        Clump& c = b.clumps[i];
        c.at = c.at * (1 / std::max(weight[i], 1e-9f));
        c.size = std::sqrt(weight[i]);
        launch(c, b, pose, flat, blow, room, dice);
    }
    for (auto& s : b.shards) s.off = s.at - b.clumps[s.clump].at;
    addChips(b, flat, pose, blow, room, dice);
    return b;
}

static float scatter(uint32_t& state) {
    state = state * 1664525u + 1013904223u;
    return float(state >> 8) / 8388608.f - 1;
}

static bool meetWall(const Swarm& b, Vec3& at, Vec3& speed) {
    if (!b.walled) return false;
    float inside = dot(at - b.wall, b.wallFace), towards = dot(speed, b.wallFace);
    if (inside > 0.01f || inside < -0.6f || towards >= 0) return false;
    at = at + b.wallFace * (0.01f - inside);
    speed = (speed - b.wallFace * (towards * 1.2f)) * 0.7f;
    return true;
}

static void lie(Shard& s, float dt) {
    Vec3 n = turned(s.turn, s.face), want = n.y < 0 ? s.want * -1 : s.want, axis = cross(n, want);
    float off = length(axis);
    if (off > 0.01f) {
        float angle = std::asin(std::min(off, 1.f)), part = std::min(1.f, dt * 13);
        s.turn = tidy(times(turnBy(axis * (angle / off), part), s.turn));
    }
    float drag = std::max(0.f, 1 - dt * (s.chip ? 5 : 7));
    s.speed = {s.speed.x * drag, 0, s.speed.z * drag};
    s.at = s.at + s.speed * dt;
    s.at.y += (s.floor + s.lift - s.at.y) * std::min(1.f, dt * 16);
    if (off < 0.03f && std::fabs(s.speed.x) + std::fabs(s.speed.z) < 0.03f && std::fabs(s.floor + s.lift - s.at.y) < 0.004f) s.still = true;
}

static void sail(Vec3& speed, float size, float dt) {
    speed.y -= gravity * dt;
    float drag = std::max(0.f, 1 - dt * (0.15f + 0.1f / (size + 0.1f)));
    speed = {speed.x * drag, speed.y, speed.z * drag};
}

static void drop(const Swarm& b, Shard& s, float dt, Landing& landed, uint32_t& luck) {
    sail(s.speed, s.size, dt);
    s.at = s.at + s.speed * dt;
    s.turn = tidy(times(turnBy(s.spin, dt), s.turn));
    meetWall(b, s.at, s.speed);
    float high = std::fabs(std::sin(std::acos(std::clamp(turned(s.turn, s.face).y, -1.f, 1.f)))) * s.reach * 0.5f;
    if (s.at.y > s.floor + high + 0.006f) return;
    s.at.y = s.floor + high + 0.006f;
    float fall = -s.speed.y;
    int most = s.chip ? 3 : s.size < 0.07f ? 2 : 1;
    if (fall < 0.7f || s.bounces >= most) {
        s.down = true;
        return;
    }
    if (!s.bounces && !s.chip) landed.at = s.at, landed.size = std::max(landed.size, s.size), landed.count++;
    s.bounces++;
    float spring = s.chip ? 0.34f : 0.2f, slide = fall * 0.12f;
    s.speed = {s.speed.x * 0.6f + slide * scatter(luck), fall * spring * (1 + 0.4f * scatter(luck)), s.speed.z * 0.6f + slide * scatter(luck)};
    s.spin = s.spin * 0.55f;
}

static void split(Swarm& b, int index, Landing& landed, uint32_t& luck) {
    Clump& c = b.clumps[index];
    c.whole = false;
    float fall = std::max(0.f, -c.speed.y), hop = std::min(fall * 0.16f, 0.9f);
    landed.at = {c.at.x, c.floor, c.at.z}, landed.size = std::max(landed.size, c.size), landed.count += 2;
    for (auto& s : b.shards) {
        if (s.clump != index) continue;
        Vec3 arm = turned(c.turn, s.off);
        Vec3 way = unit({arm.x, 0, arm.z});
        s.clump = -1, s.bounces = 1, s.asked = s.size < 0.05f, s.floor = c.floor;
        s.speed = c.speed * 0.35f + cross(c.spin, arm) * 0.5f + way * (hop * (0.5f + 0.5f * scatter(luck)));
        s.speed.y = hop * (0.6f + 0.6f * scatter(luck));
        s.spin = c.spin * 0.6f + Vec3{3 * scatter(luck), 2 * scatter(luck), 3 * scatter(luck)};
    }
}

static void fall(Swarm& b, int index, float dt, Landing& landed, uint32_t& luck) {
    Clump& c = b.clumps[index];
    if (c.wait > 0) {
        c.wait -= dt;
        return;
    }
    sail(c.speed, c.size, dt);
    c.at = c.at + c.speed * dt;
    c.turn = tidy(times(turnBy(c.spin, dt), c.turn));
    meetWall(b, c.at, c.speed);
    float low = 1e30f;
    for (auto& s : b.shards) {
        if (s.clump != index) continue;
        Vec3 arm = turned(c.turn, s.off), n = turned(c.turn, s.face);
        low = std::min(low, c.at.y + arm.y - s.reach * 0.6f * std::sqrt(std::max(0.f, 1 - n.y * n.y)));
        s.at = c.at + arm;
    }
    if (low > c.floor + 0.004f) return;
    split(b, index, landed, luck);
}

void Swarm::step(float dt, Landing& landed) {
    static uint32_t luck = 77;
    still = 0;
    for (size_t i = 0; i < clumps.size(); i++)
        if (clumps[i].whole) fall(*this, (int)i, dt, landed, luck);
    for (auto& s : shards) {
        if (s.clump >= 0) {
            s.turn = clumps[s.clump].turn;
            continue;
        }
        if (s.chip && !s.asked) s.floor = floor;
        if (s.at.y < origin.y - 60) s.still = true;
        if (!s.still) s.down ? lie(s, dt) : drop(*this, s, dt, landed, luck);
        still += s.still;
    }
}
}
