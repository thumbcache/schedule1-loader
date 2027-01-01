#include "il2cpp.hpp"
#include "moves.hpp"
#include "roulette.hpp"
#include "toll_game.hpp"
#include <ctime>

namespace toll::walk {
static Walk path;
static float push, kickLeft, kickSize;

static bool flag(Object* o, const char* name) { return il::get<bool>(o, name, false); }
static void told(bool ok) {
    static bool said;
    if (!said) said = true, logf("toll: walking drift %s", ok ? "ok" : "failed");
}

void begin() { path.begin(float(std::time(nullptr) % 997)), push = kickLeft = kickSize = 0; }

static bool footing(V feet, V side) {
    V from = feet + side * 0.8f + V{0, 0.7f, 0};
    return camera::ray(from, {0, -1, 0}, 1.6f, camera::SolidBody).any || camera::ray(feet + V{0, 0.7f, 0}, side, 0.8f, camera::SolidBody).any;
}

static void apply(Object* move, V drift) {
    float force = std::hypot(drift.x, drift.z), left = il::get<float>(move, "residualVelocityTimeRemaining", 0), now = il::get<float>(move, "residualVelocityForce", 0);
    if (left > 0 && now != push) return void(push = 0);
    if (force < 0.005f && push <= 0) return;
    Vec3 way{force > 0.005f ? drift.x / force : 1, 0, force > 0.005f ? drift.z / force : 0};
    float lasts = force > 0.005f ? 0.12f : 0;
    push = force > 0.005f ? force : 0;
    bool ok = false;
    il::call(move, "SetResidualVelocity", {&way, &push, &lasts}, nullptr, &ok);
    told(ok);
}

static bool able(const Frame& f) {
    if (f.covered || f.paused || !moves::free() || moves::doing().act != moves::Act::None || roulette::seatBusy()) return false;
    return flag(f.player, "<IsGrounded>k__BackingField") && !flag(f.player, "<IsSkating>k__BackingField") && il::value(il::call(f.move, "get_CanMove"), false) && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 1) == 0;
}

void tick(const Frame& f, const Loads& loads, bool allowed) {
    Gait g;
    g.dt = f.paused ? 0 : f.dt, g.allowed = allowed && able(f);
    kickLeft = std::max(0.f, kickLeft - g.dt);
    V side{1, 0, 0};
    if (Object* body = g.allowed ? camera::transformOf(f.player) : nullptr) {
        V ahead = camera::vec(body, "get_forward");
        side = camera::vec(body, "get_right");
        g.wish = side * il::get<float>(f.move, "horizontalAxis", 0) + ahead * il::get<float>(f.move, "verticalAxis", 0);
        g.wish.y = 0;
        Object* controller = il::get<Object*>(f.move, "Controller", nullptr);
        V speed = il::alive(controller) ? camera::vec(controller, "get_velocity") : V{};
        g.speed = std::clamp(use::dot({speed.x, 0, speed.z}, use::unit(g.wish)), 0.f, 7.f);
        g.sprint = flag(f.move, "<IsSprinting>k__BackingField"), g.crouch = flag(f.move, "<IsCrouched>k__BackingField");
    }
    V drift = path.step(loads, g, std::clamp(opt.weave.load() / 100, 0.f, 1.5f));
    if (use::length(g.wish) < 0.1f) drift = {};
    else if (kickLeft > 0) drift = drift + side * (kickSize * std::sin(kickLeft / 0.55f * 3.14159f));
    if (float size = use::length(drift); size > 0.05f && !footing(moves::feetNow(), drift * (1 / size))) drift = {};
    apply(f.move, drift);
}

void kick(const Frame&, float strength) {
    static int turn;
    kickLeft = 0.55f, kickSize = strength * (++turn * 7 % 3 ? 1.f : -1.f);
}

void steer(const Frame& f, Stage stage) {
    Object* car = stage >= Stage::Wasted && !f.paused ? il::get<Object*>(f.move, "<CurrentVehicle>k__BackingField", nullptr) : nullptr;
    static float time;
    if (!il::alive(car) || !flag(car, "<LocalPlayerIsDriver>k__BackingField")) return;
    time += f.dt;
    Vec2 axis = il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_MotionAxis"), Vec2{});
    float rate = il::get<float>(car, "steerRate", 0), now = il::get<float>(car, "<CurrentSteerAngle>k__BackingField", 0);
    if (std::fabs(axis.x) > 0.1f || !(rate > 0)) return;
    float aim = (stage >= Stage::Blackout ? 5.f : 3.f) * std::clamp(opt.weave.load() / 100, 0.f, 1.5f) * std::sin(time * 0.9f + 1.2f * std::sin(time * 0.31f));
    float next = steerTo(now, aim, rate, f.dt);
    if (opt.weave > 0) il::call(car, "set_CurrentSteerAngle", {&next});
}

void leave() { push = kickLeft = 0; }
}
