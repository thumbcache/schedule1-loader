#include "breakage.hpp"
#include "cashtruck.hpp"
#include "wreck.hpp"
#include "atmos.hpp"
#include "exhaust.hpp"
#include "marks.hpp"
#include "camera_cast.hpp"
#include "glass_break.hpp"
#include "models.hpp"
#include "module.hpp"
#include "places_build.hpp"
#include "props_world.hpp"
#include <array>
#include <cmath>
#include <random>

namespace marks {
using use::Q;
using use::V;
constexpr int most = 160;
static auto& holes = *new std::array<il::Held, most>;
static int next;

static bool clearOf(V from, V way, float length) {
    panes::Seen pane;
    V at = from + way * length;
    return !panes::paneNear({at.x, at.y, at.z}, 0.04f, pane);
}

static Object* made(int kind) {
    Object *mesh = models::mesh("locks/bullet" + std::to_string(kind) + ".mesh"), *hole = places::paint("paint-060607"), *chip = places::paint("paint-8d8981");
    return mesh && il::alive(hole) && il::alive(chip) ? models::attach(nullptr, "leet bullet hole", mesh, {hole, chip}, 0) : nullptr;
}

void shot(V from, V way, float range) {
    loose::shot(from, way, std::min(range, 120.f));
    wreck::shot(from, way, range);
    breakage::shot(from, way, range);
    cashtruck::shot(from, way, range);
    way = use::unit(way);
    camera::Hit wall = camera::ray(from, way, std::min(range, 300.f), camera::SolidMark), first = camera::ray(from, way, std::min(range, 300.f), camera::SolidAim);
    if (!wall.any || (first.any && first.distance < wall.distance - 0.03f) || !clearOf(from, way, wall.distance)) return;
    static std::minstd_rand dice{std::random_device{}()};
    il::Held& held = holes[next];
    next = (next + 1) % most;
    props::drop(held);
    held.set(made((int)(dice() % 3)));
    if (!il::alive(held.object)) return;
    V out = use::dot(wall.normal, way) > 0 ? wall.normal * -1.f : wall.normal, side = use::cross(std::fabs(out.y) > 0.9f ? V{1, 0, 0} : V{0, 1, 0}, out);
    exhaust::dust(wall.point.x, wall.point.y, wall.point.z, out.x, out.y, out.z, 0.65f);
    Q turn = use::yz(use::cross(out, use::unit(side)), out) * use::around({0, 0, 1}, (float)(dice() % 360));
    Object* t = camera::transformOf(held.object);
    camera::put(t, "set_position", wall.point + out * 0.002f), camera::put(t, "set_rotation", turn);
    static bool told;
    if (!told) told = true, logf("marks: first bullet hole ok");
}

static void leave() {
    for (auto& h : holes) props::drop(h);
    next = 0;
}
}

extern const Module marksModule;
const Module marksModule{.name = "Bullet holes", .leave = marks::leave};
