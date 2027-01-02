#include "boot_jobs.hpp"
#include <algorithm>
#include <cmath>

namespace boot {
using breakin::Job;
using breakin::Kind;

static Job rooted(Kind kind, use::Place car, V stand, float turned, float ground) {
    Job j;
    V ahead = use::turn(car.facing * use::around({0, 1, 0}, turned), {0, 0, 1});
    j.kind = kind, j.at = car.at + use::turn(car.facing, {stand.x, 0, stand.z}), j.at.y = ground;
    j.yaw = std::atan2(ahead.x, ahead.z) / use::turnsToRadians;
    j.seconds = kind == Kind::Lift ? breakin::liftTime : breakin::fetchTime;
    return j;
}

static void aim(Job& j, use::Place car, V pivot, V grip, float turned) {
    use::Q back = use::inverse(use::around({0, 1, 0}, j.yaw));
    auto in = [&](V p) { return use::turn(back, car.at + use::turn(car.facing, p) - j.at); };
    j.reach.entry = in(pivot), j.reach.grip = in(grip), j.reach.swivelIn = -turned, j.floor = -j.reach.grip.y;
}

Job liftJob(const Lid& l, use::Place car, float ground) {
    V lip = edgeOf(l, l.pivot);
    float swell = 0;
    for (float u = 0; u <= 1; u += 0.05f) swell = std::max(swell, lip.z - gripAt(l, l.pivot, u).z);
    V stand{lip.x - 0.17f, 0, lip.z - std::clamp(0.34f + swell, 0.5f, 0.7f)};
    if (l.hang == Hang::Down) stand = {lip.x - 0.19f, 0, lip.z - 0.4f - 0.6f * (l.high.y - l.low.y)};
    if (l.hang == Hang::Right) stand = {lip.x - 0.2f, 0, lip.z - 0.8f};
    if (l.hang == Hang::Twin) stand = {0, 0, lip.z - 0.74f};
    Job j = rooted(Kind::Lift, car, stand, 0, ground);
    j.style = (int)l.hang;
    aim(j, car, l.pivot, lip, 0), j.reach.swivelAt = l.wide;
    return j;
}

Job fetchJob(const Lid& l, use::Place car, float ground, V thing, float high) {
    float gate = l.hang == Hang::Down ? l.high.y - l.low.y + 0.06f : 0.26f, x = std::clamp(thing.x - 0.15f, -l.room.x, l.room.x);
    V rim{thing.x, l.hang == Hang::Down || l.hang == Hang::Twin ? l.floor.y : std::max(l.low.y, l.floor.y), l.low.z + 0.04f};
    Job j = rooted(Kind::Fetch, car, {x, 0, l.low.z - gate}, 0, ground);
    aim(j, car, rim, thing, 0), j.reach.swivelAt = high;
    return j;
}

V dashIn(const Dash& d, V tray, float open) { return d.at + use::turn(use::around({1, 0, 0}, -glassFall * open), tray); }

static constexpr float across = -52;
static V beside(const Dash& d) { return {d.skin + 0.3f, 0, std::clamp(d.at.z - 0.42f, d.latch + 0.25f, d.hinge - 0.28f)}; }

Job dashJob(const Dash& d, use::Place car, float ground) {
    Job j = rooted(Kind::Lift, car, beside(d), across, ground);
    j.style = (int)Hang::Down;
    aim(j, car, d.at, dashIn(d, {0.02f, 0.165f, -0.02f}, 0), across), j.reach.swivelAt = glassFall, j.seconds = 1.1f;
    return j;
}

Job dashFetch(const Dash& d, use::Place car, float ground, V thing, float high) {
    Job j = rooted(Kind::Fetch, car, beside(d), across, ground);
    V in = dashIn(d, thing, 1);
    aim(j, car, {d.skin, d.at.y + 0.28f, beside(d).z + 0.24f}, in, across), j.reach.swivelAt = high;
    return j;
}
}
