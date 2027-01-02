#include "breakin_car.hpp"
#include "car_seats.hpp"
#include "cardoor_core.hpp"
#include <map>

namespace breakin {
static const std::map<std::string, float> skins = {{"shitbox", 0.88f}, {"hounddog", 0.9f}, {"cheetah", 0.93f}, {"bruiser", 0.94f}, {"hotbox", 0.96f}, {"veeper", 1.01f}, {"dinkler", 0.99f},
    {"leet_apex", 0.95f}, {"leet_castle", 0.95f}, {"leet_compact", 0.79f}, {"leet_coupe", 1.02f}, {"leet_grand", 0.93f}, {"leet_hauler", 0.98f}, {"leet_hyper", 0.91f}, {"leet_muscle", 0.86f}, {"leet_pipit", 0.80f}, {"leet_racer", 0.94f}, {"leet_saloon", 0.88f}, {"leet_tourer", 0.91f}, {"leet_trail", 0.90f}, {"leet_tuner", 0.90f}, {"leet_vintage", 0.68f}};

std::optional<Side> sideOf(const std::string& body, const std::string& cabin) {
    const cardoor::Plan* plan = cardoor::planOf(body);
    const cars::seats::Cabin* seats = cars::seats::cabinLike(cabin);
    if (!seats) seats = cars::seats::cabinLike(body);
    if (!plan || !seats || seats->spots.empty()) return std::nullopt;
    Side s;
    s.hinge = plan->hinge(), s.latch = plan->latch(), s.hip = seats->spots[0].hip, s.skin = skins.at(plan->code);
    float bottom = plan->outline[0].y, sill = 9;
    for (auto& p : plan->outline)
        if (p.z == s.hinge && p.y > bottom + 0.1f) sill = std::min(sill, p.y);
    s.sill = sill;
    return s;
}

Job carJob(Kind kind, const Side& side, use::Place car, float ground) {
    Job j;
    j.kind = kind;
    float along = side.hip.z - 0.15f, high = side.hip.y;
    if (kind == Kind::Unlatch || kind == Kind::Tug) along = side.latch - 0.24f, high = side.sill - 0.1f, j.reach.deep = side.hinge - side.latch - 0.12f;
    else if (kind == Kind::Pry) along = side.latch + 0.08f, high = side.sill;
    else j.reach.deep = side.skin - std::abs(side.hip.x);
    if (kind == Kind::Drag) along = side.hip.z - 0.1f;
    V out = use::turn(car.facing, {-1, 0, 0}), plane = car.at + use::turn(car.facing, {-side.skin, high, along});
    Doorway way = facing(plane, use::unit(V{out.x, 0, out.z}));
    j.yaw = way.yaw(), j.at = plane + way.out * gapOf(kind), j.at.y = ground;
    float over = plane.y - ground;
    j.floor = -(kind == Kind::Pry ? std::clamp(over, 1.f, 1.45f) : over);
    return j;
}

Job bedJob(Kind kind, use::Place bed, V feet, float high) {
    static constexpr float wide = 0.62f, deep = 1.05f, apart = 0.66f;
    V here = use::turn(use::inverse(bed.facing), feet - bed.at), edge, out;
    float row = std::clamp(std::round(here.z / apart), -1.f, 1.f) * apart;
    bool side = std::abs(here.x) - wide > std::abs(here.z) - deep;
    float way = (side ? here.x : here.z) < 0 ? -1.f : 1.f;
    if (side) edge = {way * (wide + 0.02f), 0, row}, out = {way, 0, 0};
    else edge = {0, 0, way * (deep + 0.02f)}, out = {0, 0, way};
    Doorway door = facing(bed.at + use::turn(bed.facing, edge), use::turn(bed.facing, out));
    Job j;
    j.kind = kind, j.yaw = door.yaw(), j.at = door.origin + door.out * gapOf(kind), j.at.y = feet.y;
    j.floor = -(bed.at.y + high - feet.y);
    j.reach.deep = kind == Kind::Water ? 0.52f : side ? 0.46f : 0.4f;
    return j;
}
}
