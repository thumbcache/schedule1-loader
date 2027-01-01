#include "car_seats.hpp"

namespace cars::seats {
Q Rim::facing(float turned) const { return use::euler({tilt, 0, 0}) * use::euler({0, 0, -turned}); }
V Rim::on(float degrees, float turned) const {
    float a = degrees * use::turnsToRadians;
    return at + use::turn(facing(turned), V{std::cos(a), std::sin(a), 0} * radius);
}

const Cabin* cabinOf(const std::string& id) {
    for (auto& c : cabins)
        if (id == c.id) return &c;
    return nullptr;
}

const Cabin* cabinLike(const std::string& code) {
    if (const Cabin* c = cabinOf(code)) return c;
    for (auto& c : cabins)
        if (code.find(c.id) != std::string::npos) return &c;
    return nullptr;
}

static Q footAt(float yaw, float pitch) {
    Q turn = use::euler({pitch, yaw, 0});
    return moves::footOn(use::turn(turn, {0, -0.49f, 0.87f}), use::turn(turn, {0, 0.87f, 0.49f}));
}

static moves::Limb onRim(const Cabin& c, const Spot& s, int side, float turned) {
    float mirror = side ? 1.f : -1.f, held = std::clamp(turned, -35.f, 35.f);
    Q tilt = use::euler({c.rim.tilt, 0, 0});
    float angle = (side ? 12.f : 168.f) - held;
    V grip = c.rim.on(angle), away = use::unit(grip - c.rim.at);
    V wrist = grip + (use::turn(tilt, {0, -0.02f, -0.05f}) + away * 0.022f) * c.size;
    V palm = -away, fingers = use::turn(tilt, {0, 0.35f, 0.94f});
    V bend = s.hip + V{mirror * 0.5f, 0.1f, 0.05f} * c.size;
    return {(wrist - s.hip) * (1 / c.size), (bend - s.hip) * (1 / c.size), moves::handOn(fingers, palm)};
}

static moves::Limb onLap(int side, float lean) {
    float mirror = side ? 1.f : -1.f;
    return {{mirror * 0.12f, 0.12f + lean * 0.002f, 0.3f - lean * 0.005f}, {mirror * 0.55f, 0.15f, -0.15f}, moves::handOn({mirror * -0.25f, -0.12f, 1}, {0, -1, -0.1f})};
}

static Sitting posed(const Cabin& c, int index, float turned, float lean) {
    const Spot& s = c.spots[index];
    bool driver = index == 0;
    Sitting out;
    out.at = s.hip, out.size = c.size;
    moves::Figure& f = out.figure;
    f.hips = {};
    f.pelvis = use::euler({-lean, 0, 0});
    f.back = {lean * 0.3f + (s.lean - lean) * 0.4f, 0, 0}, f.look = {lean * 0.7f - (s.lean - lean) * 0.4f, driver ? std::clamp(turned * 0.12f, -14.f, 14.f) : 0, 0};
    float ground = (s.floor - s.hip.y) / c.size + moves::sizes.sole;
    float drop = ground + 0.0583f, longest = std::sqrt(std::max(0.05f, 0.74f - drop * drop));
    for (int side = 0; side < 2; side++) {
        float mirror = side ? 1.f : -1.f, ahead = std::min(s.reach / c.size + (driver && side ? 0.05f : 0), longest);
        f.hand[side] = driver ? onRim(c, s, side, turned) : onLap(side, lean);
        f.foot[side] = {{mirror * 0.11f, ground, ahead}, {mirror * 0.2f, 1.4f, 0.9f}, footAt(mirror * 6, driver ? -14 : 0)};
    }
    f.curl = driver ? 72 : 16;
    return out;
}

Sitting sit(const Cabin& c, int index, float turned) {
    float lean = c.spots[index].lean;
    Sitting out = posed(c, index, 0, lean);
    if (index) return out;
    for (; lean > 0 && moves::build(out.figure).missing > 0.01f; lean -= 2) out = posed(c, 0, 0, lean);
    return posed(c, 0, turned, lean);
}

V eyeOf(const Cabin& c, int index) {
    Sitting s = sit(c, index);
    moves::Body b = moves::build(s.figure);
    return s.world(moves::boneAt(b, moves::Head) + use::turn(b.turn[moves::Head], {0, 0.1f, 0.12f}));
}

int allowed(int own, int total, bool shared) { return shared ? total : std::min(own, total); }
}
