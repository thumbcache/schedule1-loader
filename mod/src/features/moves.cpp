#include "moves.hpp"
#include "camera.hpp"
#include "camera_cast.hpp"
#include "module.hpp"
#include "moves_fall.hpp"
#include "moves_ledge.hpp"
#include "moves_math.hpp"
#include "moves_look.hpp"
#include "moves_options.hpp"
#include "vault_window.hpp"
#include "breakin_core.hpp"
#include <random>

namespace moves {
using camera::put;
using camera::quat;
using camera::transformOf;
using camera::vec;
enum Button { ButtonJump = 7, ButtonCrouch = 8 };

struct State {
    il::Held move, player, inventory, body, controller, chaser;
    Slide slide;
    Vault vault;
    int vaults = 0;
    bool wasDown = false;
    float lastSpeed = 0;
    Pass window;
    Tackle tackle;
    Doing doing;
    V at, velocity, way, ground, vaultAt, tilt, sink;
    float radius = 0.35f, tall = 1.85f, air = 0, dt = 0, seconds = 0, chased = 0, safe = 0, hitTime = -99, pushed = 0, seenWindow = 0, lift = 0;
    Task task;
    float taskAge = 99, wants = 0, apart = 0;
    bool ready = false, putAway = false, crouched = false, fine = false, sprinted = false, standUp = false, shut = false;
};
static State s;
const Doing& doing() { return s.doing; }
bool lying() { return fall::running(); }
bool caught() { return s.fine && s.seconds - s.hitTime < 1; }

static bool working() { return s.taskAge < 0.2f; }
void work(const Task& task) { s.task = task, s.taskAge = 0; }
void rest() { s.taskAge = 99; }
void jolt(float down, float side, float roll) { s.tilt = s.tilt + V{down, side, roll}; }

void climbIn() { s.wants = 0.3f; }
void walkNotIn() { s.apart = 0.3f; }

void chase(Object* officer, float seconds) {
    s.chaser.set(officer);
    s.chased = seconds;
}

static bool flag(Object* o, const char* name) { return il::get<bool>(o, name, false); }
static Class* input() { return il::cls("ScheduleOne", "GameInput"); }
static bool pressed(int button) { return il::value(il::callStatic(input(), "GetButtonDown", {&button}), false); }
static bool held(int button) { return il::value(il::callStatic(input(), "GetButton", {&button}), false); }
static Vec2 wish() { return il::value(il::callStatic(input(), "get_MotionAxis"), Vec2{}); }
static bool onLadder() { return il::alive(il::get<Object*>(s.move.object, "<CurrentLadder>k__BackingField", nullptr)); }
static bool inCar() { return il::alive(il::get<Object*>(s.move.object, "<CurrentVehicle>k__BackingField", nullptr)); }
static bool grounded() { return il::value(il::call(s.controller.object, "get_isGrounded"), false); }
static bool canStand() { return il::value(il::call(s.move.object, "CanStand"), false); }

static bool upright() {
    Object* p = s.player.object;
    for (const char* name : {"<IsArrested>k__BackingField", "<IsRagdolled>k__BackingField", "<IsTased>k__BackingField", "<IsUnconscious>k__BackingField"})
        if (il::offset(il::classOf(p), name) > 0 && flag(p, name)) return false;
    Object* health = il::get<Object*>(p, "Health", nullptr);
    return !il::alive(health) || il::value(il::call(health, "get_IsAlive"), true);
}

static void push(V step) { il::call(s.controller.object, "Move", {&step}); }
static bool crouchedNow() { return flag(s.move.object, "<IsCrouched>k__BackingField"); }
static void crouch(bool on) {
    if (crouchedNow() == on) return;
    if (on || canStand()) il::call(s.move.object, "SetCrouched", {&on});
}

using MoveFn = void (*)(Object*, Method*);
static MoveFn originalMove;

static void still(Object* self, Method* m) {
    bool could = flag(self, "_canMove");
    il::write(self, "_canMove", false);
    originalMove(self, m);
    if (could) il::write(self, "_canMove", true);
}

static void measure() {
    V now = vec(s.body.object, "get_position"), moved = now - s.at;
    if (s.dt > 0.0001f) s.velocity = use::length(moved) > 3 ? V{} : use::mix(s.velocity, moved * (1 / s.dt), std::min(1.f, s.dt * 18));
    s.at = now;
    s.air = grounded() ? 0 : s.air + s.dt;
}

static V feet() { return s.at - V{0, s.tall / 2 + 0.08f, 0}; }
static V facing() { return use::unit(flat(camera::ahead(quat(s.body.object, "get_rotation")))); }

static V wanted() {
    Vec2 axis = wish();
    V forward = facing();
    return forward * axis.y + use::cross({0, 1, 0}, forward) * axis.x;
}

static bool ledgeAhead(V& way, Ledge& ledge) {
    way = facing();
    if (findLedge(feet(), way, s.tall, s.radius, ledge)) return true;
    for (float up : {0.45f, 0.9f, 1.4f}) {
        camera::Hit wall = camera::ray(feet() + V{0, up, 0}, way, s.radius + 1.1f, camera::SolidLedge);
        V into = -flat(wall.normal);
        if (!wall.any || use::length(into) < 0.5f || use::dot(use::unit(into), way) < 0.45f) continue;
        into = use::unit(into);
        if (findLedge(feet(), into, s.tall, s.radius, ledge)) return way = into, true;
    }
    return false;
}

static bool startVault(Object* self) {
    if (!opt.climb || !flag(self, "_canMove") || wish().y < 0.1f) return false;
    if (!(pressed(ButtonJump) || (s.air > 0.08f && held(ButtonJump)))) return false;
    Ledge ledge;
    V way;
    if (!ledgeAhead(way, ledge)) return false;
    if (crouchedNow()) crouch(false);
    s.vault.start(ledge), s.way = way, s.vaultAt = s.at;
    s.doing = {}, s.doing.act = Act::Vault, s.doing.over = ledge.over ? (int)overFor(ledge.height, use::length(flat(s.velocity)), ++s.vaults) : 0, s.doing.root = {feet(), camera::looking(way)};
    s.doing.height = s.vault.height, s.doing.reach = ledge.reach + s.radius;
    logf("moves: climbs over %.2f m, %s", ledge.height, ledge.over ? "to the other side" : "onto it");
    il::call(s.player.object, "SendAnimationTrigger", {il::str("Jump")});
    return true;
}

static void stepVault(Object* self) {
    V moved = s.at - s.vaultAt;
    s.vaultAt = s.at;
    V step = s.vault.step({0, moved.y, use::dot(moved, s.way)}, s.dt);
    if (s.vault.on) push((s.way * step.z + V{0, step.y, 0}) * s.dt);
    V speed = s.vault.on ? V{} : s.way * 2.2f;
    il::write(self, "movement", speed);
}

static void enable(bool on) {
    if (s.shut == !on || !il::alive(s.controller.object)) return;
    il::call(s.controller.object, "set_enabled", {&on});
    s.shut = !on;
}

static void stand(V feet) {
    s.at = feet + V{0, s.lift, 0};
    put(s.body.object, "set_position", s.at);
}

static void endWindow(bool cut) {
    if (!s.window.on && !s.shut) return;
    if (!il::alive(s.move.object) || !il::alive(s.body.object)) return void(s.window.on = s.shut = false);
    if (cut && s.window.on && !inCar()) stand(s.window.refuge());
    s.window.on = false;
    if (!inCar()) enable(true);
}

static float eyeHeight() {
    Object* camera = transformOf(il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerCamera")));
    return camera ? std::clamp(vec(camera, "get_position").y - feet().y, 0.8f, 2.f) : 1.7f;
}

V feetNow() { return feet(); }
bool free() {
    return s.ready && il::alive(s.player.object) && il::alive(s.move.object) && il::alive(s.controller.object) && upright() && !inCar() && !onLadder() && !fall::running() && !s.slide.on && !s.vault.on && !s.window.on && !s.shut;
}

Gap windowAhead() {
    Pass pass;
    if (!opt.climb || !free() || working() || !flag(s.move.object, "_canMove")) return {};
    if (!findWindow(feet(), facing(), s.tall, s.radius, eyeHeight(), pass)) return {};
    V at = pass.start + pass.way * pass.reach;
    at.y = (pass.low + pass.high) / 2;
    return {true, at, pass.way, pass.end};
}

static bool startWindow(Object* self) {
    bool asked = s.wants > 0 && opt.climb && flag(self, "_canMove"), forward = opt.climb && flag(self, "_canMove") && wish().y > 0.3f;
    bool jump = asked || (forward && (pressed(ButtonJump) || (s.air > 0.05f && held(ButtonJump))));
    s.pushed = forward && s.apart <= 0 && use::length(flat(s.velocity)) < 1.2f ? s.pushed + s.dt : 0;
    if (!jump && s.pushed < 0.12f) return false;
    V start = feet();
    if (!findWindow(start, facing(), s.tall, s.radius, eyeHeight(), s.window)) return s.pushed = 0, false;
    s.lift = s.at.y - start.y, s.pushed = s.wants = 0, s.seenWindow = s.seconds, s.way = s.window.way;
    s.doing = {}, s.doing.act = Act::Vault, s.doing.window = true, s.doing.over = ++s.vaults % 2, s.doing.root = {start, camera::looking(s.way)};
    s.doing.height = std::max(0.1f, s.window.top() - start.y), s.doing.reach = s.window.reach;
    enable(false);
    logf("moves: through a broken window, sill %.2f m, %.1f m on", s.window.low - start.y, s.window.length);
    il::call(s.player.object, "SendAnimationTrigger", {il::str("Jump")});
    return true;
}

static void stepWindow(Object* self) {
    s.seenWindow = s.seconds;
    V before = s.at;
    stand(s.window.step(s.dt));
    if (s.dt > 0.0001f) s.velocity = (s.at - before) * (1 / s.dt);
    V speed = s.window.on ? V{} : s.way * 1.8f;
    if (!s.window.on) endWindow(false);
    il::write(self, "movement", speed);
}

static void startSlide(bool was, float speed) {
    if (!opt.slide || was || !crouchedNow() || !s.sprinted || s.air > 0.1f || speed < Slide::least) return;
    if (s.slide.start(s.velocity)) logf("moves: slide from %.1f m/s", s.slide.speed);
}

static void stepSlide(Object* self, Method* m) {
    bool jump = pressed(ButtonJump), stand = pressed(ButtonCrouch) || jump;
    still(self, m);
    camera::Hit ground = camera::ray(s.at, {0, -1, 0}, s.tall, camera::SolidBody);
    s.slide.step(wanted(), ground.any ? ground.normal : V{0, 1, 0}, s.dt);
    if (s.slide.on && s.air < 0.25f && !stand && crouchedNow()) {
        float real = use::length(flat(s.velocity));
        if (s.slide.time > 0.25f && real < s.slide.speed * 0.4f) s.slide.speed = real;
        return push((s.slide.way * s.slide.speed + V{0, -3.2f, 0}) * s.dt);
    }
    bool rush = !stand && wish().y > 0.3f && s.slide.time > Slide::longest - 0.1f;
    s.slide.end();
    if (stand || rush) crouch(false);
    V carried = s.slide.way * s.slide.speed;
    if (stand || rush) il::write(self, "movement", carried);
    s.wasDown = true;
}

static void stepWork(Object* self, Method* m) {
    V way = flat(s.task.stand - feet());
    float away = use::length(way), step = std::min(away, 1.9f * s.dt);
    still(self, m);
    push((away > 0.004f ? way * (step / away) : V{}) + V{0, -3 * s.dt, 0});
}

static void onMove(Object* self, Method* m) {
    if (self != s.move.object || !s.ready || !il::alive(s.controller.object) || !il::alive(s.player.object)) return originalMove(self, m);
    s.dt = il::value(il::callStatic(il::cls("UnityEngine", "Time"), "get_deltaTime"), 0.f);
    measure();
    if (inCar() || !upright()) return endWindow(true), s.slide.end(), s.vault.on = false, originalMove(self, m);
    if (s.window.on) return stepWindow(self);
    if (s.shut) enable(true);
    if (fall::running()) {
        still(self, m);
        if (fall::now().push > 0) push((fall::now().way * fall::now().push + V{0, -3, 0}) * s.dt);
        return;
    }
    if (s.vault.on) return stepVault(self);
    if (working() && s.task.hold && !onLadder()) return stepWork(self, m);
    if (onLadder()) return s.slide.end(), originalMove(self, m);
    if (s.slide.on) return stepSlide(self, m);
    if (startWindow(self)) return stepWindow(self);
    if (startVault(self)) return stepVault(self);
    s.slide.step({}, {0, 1, 0}, s.dt);
    bool was = s.wasDown;
    float speed = use::length(flat(s.velocity));
    originalMove(self, m);
    startSlide(was, std::max(speed, s.lastSpeed));
    s.wasDown = crouchedNow(), s.lastSpeed = speed;
    s.sprinted = flag(self, "<IsSprinting>k__BackingField") || (s.sprinted && speed > Slide::least);
}

static bool install() {
    static bool tried, ok;
    if (tried) return ok;
    tried = true;
    ok = il::detour(il::code(il::method(il::cls("ScheduleOne.PlayerScripts", "PlayerMovement"), "Move", 0)), (void*)onMove, (void**)&originalMove);
    logf("moves: movement hook %s", ok ? "ok" : "failed");
    return ok;
}

static void take(const Frame& f) {
    if (s.move.object == f.move && il::alive(s.controller.object)) return void(s.player.set(f.player));
    s.move.set(f.move), s.player.set(f.player), s.inventory.set(f.inventory);
    s.body.set(transformOf(f.player));
    s.controller.set(il::get<Object*>(f.move, "Controller", nullptr));
    if (!il::alive(s.controller.object) || !s.body.object) return;
    s.radius = il::value(il::call(s.controller.object, "get_radius"), 0.35f);
    s.at = vec(s.body.object, "get_position");
    s.ready = originalMove != nullptr;
    logf("moves: controller found, radius %.2f", s.radius);
}

static void handsFree(bool wantedFree) {
    if (wantedFree == s.putAway || !il::alive(s.inventory.object)) return;
    if (wantedFree && !il::value(il::call(s.inventory.object, "get_EquippingEnabled"), false)) return;
    bool on = !wantedFree;
    il::call(s.inventory.object, "SetEquippingEnabled", {&on});
    s.putAway = wantedFree;
}

static void ladderLook() {
    Object* ladder = il::get<Object*>(s.move.object, "<CurrentLadder>k__BackingField", nullptr);
    if (il::alive(ladder) && look::climb(ladder, feet(), s.doing)) s.doing.lean = s.velocity.y;
}

static void describe(float dt) {
    float time = s.doing.time + dt;
    Act before = s.doing.act;
    if (s.window.on) {
        s.doing.risen = std::max(s.doing.risen, feet().y - s.window.start.y), s.doing.share = s.window.share(), s.doing.dip = s.window.dip();
        s.doing.root.at = feet(), s.doing.sill = s.window.low - feet().y, s.doing.beyond = s.window.gone() - s.window.reach, s.doing.ground = (s.doing.beyond < 0 ? s.window.start.y : s.window.end.y) - feet().y;
    } else if (s.vault.on) {
        s.doing.risen = s.vault.risen, s.doing.share = s.vault.share(), s.doing.root.at = feet();
        s.doing.reach = std::max(0.1f, s.doing.reach - use::length(flat(s.velocity)) * dt);
    } else {
        s.doing = {};
        if (fall::running()) s.doing.act = Act::Fall, s.doing.down = fall::now().lying, s.doing.root = {feet() - fall::now().way * (0.72f * fall::now().lying), camera::looking(fall::now().way)};
        else if (s.slide.on) s.doing.act = Act::Slide, s.doing.root = {feet(), camera::looking(s.slide.way)};
        else if (onLadder()) ladderLook();
        else if (working()) {
            s.doing.act = Act::Work, s.doing.root = s.task.root, s.doing.figure = s.task.figure;
            for (int i = 0; i < 2; i++) s.doing.tool[i] = s.task.tool[i];
        }
    }
    s.doing.time = s.doing.act == before ? time : 0;
}

static void tiltCamera(float dt) {
    V turn, sink;
    if (s.slide.on) turn = {-1.5f, 0, 5 * use::ramp(s.slide.time, 0, 0.2f)}, sink = {0, -0.22f, 0};
    if (s.vault.on) {
        float mid = std::sin(s.vault.share() * 3.14f), ease = std::min(1.f, mid * 1.5f);
        V eye = breakin::eyeOf(vaulting(s.doing.height, s.doing.reach, s.doing.risen, s.doing.share, (Over)s.doing.over)), lens = vec(transformOf(il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerCamera"))), "get_position");
        turn = {13 * mid, 0, -3.5f * mid}, sink = {0, std::clamp((feet().y + eye.y - lens.y) * ease, -0.6f, 0.1f), std::clamp(eye.z * ease, 0.f, 0.45f)};
    }
    if (s.doing.act == Act::Climb) turn = {0, 0, 1.4f * std::sin(s.doing.height / s.doing.rung * 3.14159f)}, sink = {0, 0, opt.hands ? 0.17f : 0};
    if (fall::running()) {
        float lie = fall::now().lying;
        V eye = vec(transformOf(il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerCamera"))), "get_position");
        sink = V{0, -std::max(0.f, eye.y - feet().y - 0.34f) * lie, 0};
        turn = {-6 * lie, 0, 13 * lie};
    }
    if (s.window.on) {
        float mid = std::sin(s.window.share() * 3.14f);
        V eye = breakin::eyeOf(slipping(s.doing.sill, s.doing.beyond, s.doing.share, s.doing.over, s.doing.ground)), lens = vec(transformOf(il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerCamera"))), "get_position");
        float ease = std::min(1.f, mid * 1.6f);
        turn = {12 * mid, 0, (s.doing.over ? -3.f : 3.f) * mid}, sink = {0, std::min((feet().y + eye.y - lens.y) * ease, -s.window.dip()), std::clamp(eye.z * ease, -0.1f, 0.4f)};
    }
    V gaze;
    if (s.doing.act == Act::Work) {
        sink = s.task.lean;
        Object* t = s.task.gaze > 0 ? transformOf(il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerCamera"))) : nullptr;
        if (il::alive(t)) {
            V to = use::unit(use::turn(use::inverse(camera::quat(t, "get_rotation")), s.task.focus - vec(t, "get_position") - s.task.lean), {0, 0, 1});
            gaze = V{std::clamp(-std::asin(std::clamp(to.y, -1.f, 1.f)) / use::turnsToRadians, -50.f, 50.f), std::clamp(std::atan2(to.x, to.z) / use::turnsToRadians, -s.task.wide, s.task.wide), 0} * s.task.gaze;
        }
    }
    else if (s.doing.act != Act::None) sink = use::turn(s.doing.root.facing, sink);
    float amount = fall::running() ? std::max(0.5f, opt.tilt.load()) : opt.tilt.load(), rate = fall::running() ? 22.f : s.window.on || s.vault.on ? 18.f : 10.f, follow = s.doing.act == Act::Work ? 18.f : rate;
    s.tilt = use::mix(turn * amount + gaze, s.tilt, std::exp(-rate * dt)), s.sink = use::mix(sink, s.sink, std::exp(-follow * dt));
    if (use::length(s.tilt) < 0.02f && use::length(s.sink) < 0.001f) s.tilt = s.sink = {};
    camera::lean({s.sink.x, s.sink.y, s.sink.z}, {s.tilt.x, s.tilt.y, s.tilt.z});
}

static bool able(Object* officer) {
    if (!il::alive(officer) || !il::value(il::call(officer, "get_IsConscious"), false)) return false;
    Object* avatar = il::call(officer, "get_Avatar");
    return il::alive(avatar) && !il::value(il::call(avatar, "get_Ragdolled"), false);
}

static Object* chaser(float dt) {
    s.chased = std::max(0.f, s.chased - dt);
    s.fine = false;
    Object* crime = il::get<Object*>(s.player.object, "CrimeData", nullptr);
    int level = il::alive(crime) ? il::value(il::call(crime, "get_CurrentPursuitLevel"), 0) : 0;
    Object* beside = level == 2 || level == 3 ? il::call(crime, "get_NearestActivePoliceOfficer") : nullptr;
    if (able(beside)) return beside;
    if (s.chased <= 0 || !able(s.chaser.object)) return nullptr;
    s.fine = true;
    return s.chaser.object;
}

static float awayFrom(Object* officer) {
    V way = vec(transformOf(officer), "get_position") - s.at;
    return std::abs(way.y) > 1.3f ? 99 : use::length(flat(way));
}

static float roll() {
    static std::mt19937 dice{std::random_device{}()};
    return std::uniform_real_distribution<float>(0, 1)(dice);
}

static void falling(float dt) {
    fall::Change change = fall::step(dt);
    if (change == fall::Change::Down) {
        s.slide.end(), s.vault.on = false;
        crouch(true);
        il::call(s.player.object, "SendAnimationTrigger", {il::str("Flinch_Heavy_Forward")});
        logf("moves: down, strength %.1f", fall::now().strength);
    }
    if (change == fall::Change::Up) crouch(false), logf("moves: back on your feet");
}

static void tackling(const Frame& f, bool calm) {
    Rule rule = ruleNow(f.host);
    Object* officer = chaser(f.dt);
    bool free = rule.on && calm && officer && !fall::running() && !s.vault.on && !s.window.on && !working() && !onLadder() && !inCar() && s.seconds > s.safe;
    Tackle::State before = s.tackle.state;
    Tackle::State now = s.tackle.step(officer ? awayFrom(officer) : 99, s.velocity, free, rule.chance, roll(), f.dt);
    if (now == Tackle::Lunge && before != now) look::lunge(officer, Tackle::windup), logf("moves: an officer jumps for you");
    if (now == Tackle::Missed && before == Tackle::Lunge) logf("moves: the officer missed");
    if (now == Tackle::Caught && fall::start(s.tackle.heading, 0.35f, 1.9f)) s.hitTime = s.seconds, logf("moves: tackled%s", s.fine ? " while running from a fine" : "");
    if (fall::running() && s.seconds - s.hitTime < 7 && officer && awayFrom(officer) < 2.7f) fall::hold();
}

static bool menusOpen(const Frame& f) { return f.paused || f.covered || il::value(il::call(f.camera, "get_ActiveUIElementCount"), 0) > 0; }

static void tick(const Frame& f) {
    if (!install()) return;
    take(f);
    if (!s.ready) return;
    s.seconds += f.dt, s.taskAge += f.dt;
    s.wants = std::max(0.f, s.wants - f.dt), s.apart = std::max(0.f, s.apart - f.dt);
    s.tall = il::value(il::call(s.controller.object, "get_height"), 1.85f);
    bool fine = upright();
    if ((s.window.on && s.seconds - s.seenWindow > 0.6f) || (!s.window.on && s.shut)) endWindow(true);
    if (!fine) s.safe = s.seconds + 12;
    if ((!fine || inCar()) && fall::running()) fall::clear(), crouch(false);
    fall::allow(fine && !inCar());
    tackling(f, fine && !menusOpen(f));
    falling(f.dt);
    describe(f.dt);
    bool busy = fall::running() || s.doing.act == Act::Work || (opt.hands && s.doing.act == Act::Climb);
    handsFree(busy);
    camera::holdFirst(s.doing.act == Act::Work && s.task.first);
    camera::ownBody(fall::running() || s.vault.on || s.window.on || busy);
    tiltCamera(f.dt);
    look::share(s.doing.act == Act::Fall ? "fall" : s.doing.act == Act::Work ? s.task.shared : "");
    look::prepare(f);
}

static void enter(const Frame&) { s.safe = s.seconds + 12; }

static void leave() {
    endWindow(true);
    camera::holdFirst(false), handsFree(false), camera::ownBody(false), camera::lean({}, {});
    look::leave();
    fall::clear();
    for (auto* h : {&s.move, &s.player, &s.inventory, &s.body, &s.controller, &s.chaser}) h->set(nullptr);
    s = {};
}
}

extern const Module movesModule;
const Module movesModule = {.name = "Movement", .load = moves::loadOptions, .save = moves::saveOptions, .enter = moves::enter, .tick = moves::tick, .leave = moves::leave, .settings = moves::drawSettings};
