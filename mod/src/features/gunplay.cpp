#include "gunplay.hpp"
#include "gunpose.hpp"
#include "module.hpp"
#include "il2cpp.hpp"
#include <algorithm>
#include <vector>

namespace gunplay {
using feel::Pose;
using feel::Q;
using feel::V;

enum Button { Fire = 0, AimDown = 1 };

static Class* cMelee() { return il::cls("ScheduleOne.Equipping", "Equippable_MeleeWeapon"); }
static Class* cInput() { return il::cls("ScheduleOne", "GameInput"); }
static bool held(int button) { return il::value(il::callStatic(cInput(), "GetButton", {&button}), false); }
static V vec(Object* t, const char* getter) { return il::value(il::call(t, getter), V{}); }
static Q quat(Object* t, const char* getter) { return il::value(il::call(t, getter), Q{}); }
static V point(Object* t, const char* change, V p) { return il::value(il::call(t, change, {&p}), V{}); }
static Object* transformOf(Object* component) {
    Object* t = il::alive(component) ? il::call(component, "get_transform") : nullptr;
    return il::alive(t) ? t : nullptr;
}

struct Weapon {
    il::Held item, avatar, shape, animator, reticle;
    void* native = nullptr;
    bool gun = false, posed = false;
    std::string id;
    GunProfile profile;
    uint32_t seed = 0;
    V restMove, restTurn, tweak, reticleSize;
    Q rest;
    float minZoom = 0, maxZoom = 0, reloadStart = 0, animatorSpeed = 1;
    bool magazine = false, faster = false, reticleHidden = false, lined = false;
    feel::Rig rig;
    bool rigKnown = false;
};
static Weapon now;

struct Motion {
    feel::Spring kick{19, 0.52f, {}, {}}, kickTurn{17, 0.5f, {}, {}};
    feel::Spring body{11, 0.62f, {}, {}}, bodyTurn{11, 0.6f, {}, {}};
    feel::Spring draw{10, 0.8f, {}, {}}, drawTurn{10, 0.78f, {}, {}};
    feel::Recoil recoil;
    V lag, stance, stanceTurn;
    float ads = 0, stride = 0, pace = 0, run = 0, reload = 0, reloadFor = -1, cocking = 0, wound = 0, inspect = -1, calm = 1;
    float sinceFire = 0, sinceShot = 10, fall = 0, load = 0;
    int shots = 0, ammo = 0;
    bool grounded = true, pressed = false, key = false, queued = false, reloading = false, loaded = false;
};
static Motion m;

struct Watch {
    il::Held health;
    void* native = nullptr;
    float until = 0;
};
static Watch watched[8];
static std::vector<void*> counted;
static float clockNow;
static feel::Aim wrote;
static il::Held cameraHeld;
static int probe;
static float probeFrom, probeAsked;

static void impulse(Pose peak) { m.kick.push(peak.move), m.kickTurn.push(peak.turn); }
static void nudge(Pose peak) { m.body.push(peak.move), m.bodyTurn.push(peak.turn); }

using ImpactFn = void (*)(Object*, Object*, Object*, Method*);
static ImpactFn originalImpact;

static bool down(Object* health) {
    return il::get<bool>(health, "<IsDead>k__BackingField", false) || il::get<bool>(health, "<IsKnockedOut>k__BackingField", false);
}

static void watch(Object* health) {
    void* native = il::nativePtr(health);
    auto known = std::find(counted.begin(), counted.end(), native);
    if (known != counted.end()) {
        if (down(health)) return;
        counted.erase(known);
    }
    Watch* slot = &watched[0];
    for (auto& w : watched) {
        if (w.native == native) {
            slot = &w;
            break;
        }
        if (w.until < slot->until) slot = &w;
    }
    slot->health.set(health);
    slot->native = native;
    slot->until = clockNow + 0.8f;
}

static bool headshot(Object* impact) {
    if (!now.gun || !il::alive(now.item.object) || il::get<int>(impact, "ImpactType", 0) != 3) return false;
    float force = il::get<float>(impact, "ImpactForce", 0), each = il::get<float>(now.item.object, "ImpactForce", 0);
    float damage = il::get<float>(impact, "ImpactDamage", 0), one = il::get<float>(now.item.object, "Damage", 0);
    if (each <= 0 || one <= 0 || force <= 0) return false;
    return damage / (force / each * one) > 1.02f;
}

static void splash(Object* effects, Object* impact) {
    Object* prefab = il::get<Object*>(effects, "PunchParticlePrefab", nullptr);
    V at, along;
    if (!il::alive(prefab) || !il::read(impact, "HitPoint", at) || !il::read(impact, "ImpactForceDirection", along)) return;
    Q turn = il::value(il::callStatic(il::cls("UnityEngine", "Quaternion"), "LookRotation", {&along}), Q{});
    il::call(effects, "PlayParticles", {prefab, &at, &turn});
}

static void onImpact(Object* self, Object* impact, Object* target, Method* method) {
    originalImpact(self, impact, target, method);
    if (!opt.on || !impact || !il::alive(target)) return;
    bool npc = il::isA(target, il::cls("ScheduleOne.NPCs", "NPC"));
    if (!npc && !il::isA(target, il::cls("ScheduleOne.PlayerScripts", "Player"))) return;
    bool head = headshot(impact);
    mark(head ? MarkHead : MarkHit);
    if (head) splash(self, impact);
    if (!now.gun && now.posed) impulse({{0, 0, -0.003f}, {-2, 3, 1}});
    Object* health = npc ? il::get<Object*>(target, "<Health>k__BackingField", nullptr) : nullptr;
    if (il::alive(health)) watch(health);
}

static void install() {
    static bool tried;
    if (tried) return;
    tried = true;
    Method* method = il::method(il::cls("ScheduleOne.FX", "FXManager"), "CreateImpactFX", 2);
    bool ok = il::detour(il::code(method), (void*)onImpact, (void**)&originalImpact);
    logf("gunplay hit hook: %s", ok ? "ok" : "failed");
}

static void kills() {
    for (auto& w : watched) {
        if (!w.native) continue;
        bool gone = !il::alive(w.health.object), fell = !gone && down(w.health.object);
        if (fell) {
            mark(MarkKill);
            if (counted.size() > 200) counted.erase(counted.begin());
            counted.push_back(w.native);
        }
        if (gone || fell || clockNow > w.until) {
            w.health.set(nullptr);
            w.native = nullptr, w.until = 0;
        }
    }
}

static Object* viewmodel() { return il::singleton(il::cls("ScheduleOne.PlayerScripts", "ViewmodelAvatar")); }

static void hideReticle(bool hide) {
    if (now.reticleHidden == hide) return;
    if (!now.reticle.object) {
        Object* hud = il::singleton(il::cls("ScheduleOne.UI", "HUD"));
        Object* controller = hud ? il::get<Object*>(hud, "_reticleController", nullptr) : nullptr;
        Object* reticle = controller ? il::get<Object*>(controller, "_reticleUI", nullptr) : nullptr;
        if (Object* t = transformOf(reticle)) now.reticle.set(t), now.reticleSize = vec(t, "get_localScale");
    }
    if (!il::alive(now.reticle.object)) return;
    V size = hide ? V{} : now.reticleSize;
    il::call(now.reticle.object, "set_localScale", {&size});
    now.reticleHidden = hide;
}

static void reloadPace(bool fast) {
    if (now.faster == fast || !il::alive(now.animator.object)) return;
    if (fast) now.animatorSpeed = il::value(il::call(now.animator.object, "get_speed"), 1.f);
    float speed = fast ? now.animatorSpeed * 1.12f : now.animatorSpeed;
    il::call(now.animator.object, "set_speed", {&speed});
    now.faster = fast;
}

static void look(feel::Aim amount) {
    Object* camera = cameraHeld.object;
    if (!il::alive(camera)) return;
    il::write(camera, "focusMouseX", opt.flipSide ? -amount.x : amount.x);
    il::write(camera, "focusMouseY", opt.flipUp ? -amount.y : amount.y);
    wrote = amount;
}

static void putBack() {
    if (wrote.x != 0 || wrote.y != 0) look({});
    m.recoil.clear();
    reloadPace(false);
    hideReticle(false);
    if (now.gun && il::alive(now.item.object)) {
        il::write(now.item.object, "MinAimFOVReduction", now.minZoom);
        il::write(now.item.object, "MaxAimFOVReduction", now.maxZoom);
        il::write(now.item.object, "ReloadStartTime", now.reloadStart);
        if (m.queued) il::write(now.item.object, "shotQueued", false);
    }
    gunpose::drop();
    if (now.posed && il::alive(now.item.object))
        if (Object* avatar = viewmodel()) {
            il::call(avatar, "SetOffset", {&now.restMove});
            il::call(avatar, "SetRotationOffset", {&now.restTurn});
        }
    show({});
}

static void levelHands(const Frame* f) {
    if (!now.posed || il::alive(now.item.object)) return;
    Object* next = f && f->inventory ? il::call(f->inventory, "get_Equippable") : nullptr;
    if (il::alive(next) && il::isA(next, il::cls("ScheduleOne.Equipping", "Equippable_AvatarViewmodel"))) return;
    if (Object* avatar = viewmodel()) il::call(avatar, "SetRotationOffset", {&now.restTurn});
}

static void drop(const Frame* f) {
    if (!now.item.object) return;
    putBack();
    levelHands(f);
    for (auto* h : {&now.item, &now.avatar, &now.shape, &now.animator, &now.reticle}) h->set(nullptr);
    now = {};
    m = {};
}

static std::string idOf(Object* item) {
    Object* instance = il::get<Object*>(item, "itemInstance", nullptr);
    Object* definition = instance ? il::get<Object*>(instance, "_definition", nullptr) : nullptr;
    return definition ? il::text(il::call(definition, "get_ID")) : "";
}

static bool take(Object* camera, Object* item, bool gun) {
    Object* avatar = viewmodel();
    Object* t = transformOf(avatar);
    if (!t) return false;
    now.item.set(item);
    now.native = il::nativePtr(item);
    now.gun = gun;
    now.id = idOf(item);
    now.profile = profileOf(now.id);
    now.seed = feel::seedOf(now.id);
    now.tweak = tweakOf(now.id);
    now.avatar.set(t);
    now.shape.set(transformOf(item));
    now.animator.set(il::get<Object*>(avatar, "Animator", nullptr));
    il::read(item, "ViewmodelAvatarOffset", now.restMove);
    il::read(item, "ViewmodelAvatarRotationOffset", now.restTurn);
    now.rest = feel::euler(now.restTurn);
    il::call(avatar, "SetOffset", {&now.restMove});
    il::call(avatar, "SetRotationOffset", {&now.restTurn});
    now.posed = true;
    if (gun) {
        il::read(item, "MinAimFOVReduction", now.minZoom);
        il::read(item, "MaxAimFOVReduction", now.maxZoom);
        il::read(item, "ReloadStartTime", now.reloadStart);
        il::read(item, "<TimeSinceFire>k__BackingField", m.sinceFire);
        now.magazine = il::get<int>(item, "ReloadType", 1) == 0;
        Object* eye = transformOf(il::get<Object*>(camera, "Camera", nullptr));
        bool longGun = il::isA(item, il::cls("ScheduleOne.Equipping", "Equippable_PumpShotgun"));
        now.lined = eye && gunpose::take(avatar, eye, now.shape.object, now.id, longGun);
    }
    m.draw.x = gun ? V{0.004f, -0.045f, 0} : V{0.002f, -0.03f, -0.005f};
    m.drawTurn.x = gun ? V{26, -8, 6} : V{14, -6, 4};
    m.pressed = held(Fire);
    logf("gunplay: holding %s, automatic %d", now.id.c_str(), (int)now.profile.automatic);
    return true;
}

static float weight() { return std::clamp(now.profile.swaySpread, 0.4f, 2.5f); }

static void shot(Object* camera, bool crouched, float speed) {
    float power = opt.strength, steady = (1 - 0.2f * m.ads) * (crouched ? 0.8f : 1.f) * (1 + 0.15f * std::min(speed / 4, 1.f));
    float rapid = std::clamp(m.sinceShot / 0.07f, 0.1f, 1.f);
    m.shots = m.sinceShot > 0.4f ? 0 : m.shots + 1;
    m.sinceShot = 0;
    m.inspect = -1;
    auto kick = feel::patternAt(now.seed, m.shots, now.profile.climb, now.profile.side);
    float amount = opt.recoil * power * steady * rapid;
    float gap = std::max(il::get<float>(now.item.object, "FireCooldown", 0.3f), 0.05f);
    m.recoil.shot({kick.x * amount, kick.y * amount}, now.profile.recovery, std::min(gap * 1.15f + 0.02f, 0.3f));
    float hold = (1 - 0.45f * m.ads) * rapid, roll = kick.x > 0 ? -1.f : 1.f;
    impulse({V{kick.x * 0.0006f, 0.0006f, -now.profile.kickBack * 0.06f} * (power * hold), V{-now.profile.kickUp, kick.x * 1.5f, roll * now.profile.kickUp * 0.25f} * (power * hold)});
    if (!probe && amount > 0) probe = 1;
    float intensity = now.profile.shake * opt.shake * power * 0.5f, lasting = 0.12f;
    bool fade = true;
    if (intensity > 0.01f) il::call(camera, "StartCameraShake", {&intensity, &lasting, &fade});
    Object* lens = il::get<Object*>(camera, "Camera", nullptr);
    if (il::alive(lens) && opt.shake > 0) {
        float fov = il::value(il::call(lens, "get_fieldOfView"), 60.f) + now.profile.shake * 2.5f * opt.shake * power * rapid;
        il::call(lens, "set_fieldOfView", {&fov});
    }
}

static void checkClimb(float pitch, float player, float asked) {
    if (probe < 1 || probe > 5) return;
    if (probe == 1) probeFrom = pitch, probeAsked = 0;
    else probeAsked += player;
    if (probe++ == 5) logf("gunplay recoil: asked the view to go up %.2f degrees, it went %.2f", probeAsked, pitch - probeFrom);
    probeAsked += asked;
}

static feel::Aim turnView(Object* camera, float dt, bool canLook) {
    feel::Aim player;
    if (canLook) {
        float x = il::get<float>(camera, "mouseX", 0) - il::get<float>(camera, "focusMouseX", 0);
        float y = il::get<float>(camera, "mouseY", 0) - il::get<float>(camera, "focusMouseY", 0);
        if (wrote.x != 0 || wrote.y != 0) il::write(camera, "mouseX", x), il::write(camera, "mouseY", y);
        player = {opt.flipSide ? -x : x, opt.flipUp ? -y : y};
    }
    if (!canLook || il::get<Object*>(camera, "focusRoutine", nullptr)) {
        if (!canLook && (wrote.x != 0 || wrote.y != 0)) look({});
        wrote = {};
        m.recoil.clear();
        return player;
    }
    if (!m.recoil.busy()) {
        if (wrote.x != 0 || wrote.y != 0) look({});
        return player;
    }
    float pitch = -std::remainder(vec(transformOf(camera), "get_localEulerAngles").x, 360.f);
    feel::Aim out = m.recoil.step(dt, player);
    float room = std::max(0.f, 88 - pitch);
    if (out.y > room) m.recoil.blocked(out.y - room), out.y = room;
    checkClimb(pitch, player.y, out.y);
    look(out);
    return player;
}

static void measure(float dt) {
    Object* avatar = now.avatar.object;
    if (!il::alive(now.shape.object)) return;
    float scale = std::max(vec(avatar, "get_lossyScale").x, 0.01f);
    V hand = feel::turn(feel::inverse(quat(avatar, "get_rotation")), vec(now.shape.object, "get_position") - vec(avatar, "get_position")) * (1 / scale);
    now.rig.restMove = now.restMove, now.rig.restTurn = now.rest, now.rig.scale = vec(avatar, "get_localScale").x;
    now.rig.hand = feel::mix(now.rig.hand, hand, now.rigKnown ? 1 - std::exp(-14 * dt) : 1);
    now.rigKnown = true;
}

static void poseMelee(float dt, Pose extra) {
    measure(dt);
    auto placed = feel::place(now.rig, now.restMove, now.rest, extra);
    il::call(now.avatar.object, "set_localPosition", {&placed.position});
    il::call(now.avatar.object, "set_localRotation", {&placed.rotation});
}

static void poseGun(Pose extra) {
    const gunpose::Hold* hold = gunpose::holding();
    if (!hold) return;
    gunpose::Wish wish;
    wish.ads = m.ads, wish.sprint = m.run, wish.reload = m.reload, wish.extra = extra, wish.tweak = now.tweak * 0.25f;
    float length = std::max(now.reloadStart, 0.5f);
    if (hold->magazine) wish.magazine = gunpose::handOnMagazine(m.reloadFor, length), wish.magazineOut = gunpose::magazineOut(m.reloadFor, length);
    else wish.gameLeft = std::max(m.reload, m.cocking);
    if (hold->pump) wish.pump = gunpose::boltBack(true, m.sinceShot, -1, 1);
    gunpose::want(wish);
    now.lined = gunpose::showing();
}

struct Body {
    V speed;
    bool grounded = true, crouched = false, sprinting = false;
};

static Body bodyOf(const Frame& f) {
    Body b;
    b.crouched = il::get<bool>(f.move, "<IsCrouched>k__BackingField", false);
    b.sprinting = il::get<bool>(f.move, "<IsSprinting>k__BackingField", false);
    Object* controller = il::get<Object*>(f.move, "Controller", nullptr);
    if (!il::alive(controller)) return b;
    b.grounded = il::value(il::call(f.move, "get_IsGrounded"), true);
    V world = vec(controller, "get_velocity");
    if (Object* t = transformOf(f.player)) b.speed = point(t, "InverseTransformDirection", world);
    return b;
}

static void steps(const Body& b, float dt) {
    float flat = std::sqrt(b.speed.x * b.speed.x + b.speed.z * b.speed.z), power = opt.strength * opt.bob;
    m.pace = feel::toward(m.pace, b.grounded ? std::min(flat / 3.25f, 2.f) : 0, 9, dt);
    m.stride = std::fmod(m.stride + dt * (4.2f + 2.6f * std::min(flat / 3.25f, 2.f)) * (flat > 0.2f), 6.2831853f);
    if (!b.grounded) m.fall = std::min(m.fall, b.speed.y);
    if (m.grounded && !b.grounded && b.speed.y > 1) nudge({V{0, -0.003f, -0.001f} * power, V{3, 0, 1} * power});
    if (!m.grounded && b.grounded) {
        float hit = std::clamp(-m.fall / 7, 0.2f, 1.8f) * power;
        nudge({V{0, -0.004f, -0.0006f} * hit, V{3, 0, -1} * hit});
        m.fall = 0;
    }
    m.grounded = b.grounded;
}

static Pose stanceOf(const Body& b, bool raised) {
    Pose p;
    float side = std::clamp(b.speed.x / 4, -1.f, 1.f), ahead = std::clamp(b.speed.z / 4, -1.f, 1.f);
    p = p + Pose{{-side * 0.0008f, 0, -ahead * 0.0007f}, {0, side * 0.6f, -side * 1.6f}};
    if (!b.grounded) p = p + Pose{{0, std::clamp(-b.speed.y * 0.0004f, -0.0025f, 0.0025f), 0}, {std::clamp(b.speed.y * 0.4f, -3.f, 3.f), 0, 0}};
    if (b.sprinting && !raised && b.speed.z > 1 && !now.gun) p = p + Pose{{-0.002f, -0.004f, -0.002f}, {5, -8, 4}};
    else if (b.crouched) p = p + Pose{{-0.001f, -0.0008f, 0.0005f}, {0, 0, 3}};
    return p;
}

static void triggers(bool free, float dt) {
    Object* gun = now.item.object;
    bool press = free && held(Fire), edge = press && !m.pressed, quiet = !il::get<bool>(gun, "<IsReloading>k__BackingField", false);
    float since = il::get<float>(gun, "<TimeSinceFire>k__BackingField", 0), gap = il::get<float>(gun, "FireCooldown", 0.3f);
    int ammo = il::get<int>(il::get<Object*>(gun, "weaponItem", nullptr), "Value", 0);
    bool spraying = now.profile.automatic && opt.automatic && press && ammo > 0 && quiet;
    if (since < m.sinceFire && spraying && m.queued) {
        since += std::clamp(m.sinceFire - gap, 0.f, std::min(dt, gap * 0.5f));
        il::write(gun, "<TimeSinceFire>k__BackingField", since);
    }
    if (spraying) il::write(gun, "shotQueued", true);
    else if (m.queued) il::write(gun, "shotQueued", false);
    m.queued = spraying;
    bool ready = quiet && ammo > 0 && since >= gap && !il::get<bool>(gun, "<IsCocking>k__BackingField", false);
    if (edge && opt.hip && ready && il::get<float>(gun, "<Aim>k__BackingField", 1) < 0.1f) il::write(gun, "shotQueued", true);
    if (edge && quiet && ammo <= 0) impulse({V{0.0004f, -0.0003f, 0.0005f} * opt.strength, V{1.2f, 0.6f, -2} * opt.strength});
    m.pressed = press;
    m.sinceFire = since;
    if (ammo > m.ammo && !quiet) impulse({V{0, 0.0012f, 0.0005f} * opt.strength, V{-1.5f, 0, 1.5f} * opt.strength});
    m.ammo = ammo;
}

static bool aiming(bool free) {
    Object* gun = now.item.object;
    if (il::get<bool>(gun, "<IsReloading>k__BackingField", false)) return false;
    return free && il::get<bool>(gun, "aimStarted", false) && held(AimDown);
}

static void gunState(const Frame& f, const Body& body, bool free) {
    Object* gun = now.item.object;
    float before = m.sinceFire;
    int rounds = m.ammo;
    bool fired = il::get<float>(gun, "<TimeSinceFire>k__BackingField", 0) < before;
    triggers(free, f.dt);
    if (fired || m.ammo < rounds) shot(f.camera, body.crouched, feel::size(body.speed));
    m.sinceShot += f.dt;
    bool reloading = il::get<bool>(gun, "<IsReloading>k__BackingField", false), sights = aiming(free);
    if (reloading && !m.reloading) {
        nudge({V{0, -0.0015f, 0} * opt.strength, V{2, 0, 2} * opt.strength});
        if (now.magazine && m.loaded) reloadPace(true);
    }
    if (!reloading) {
        reloadPace(false);
        m.loaded = m.ammo > 0;
        il::write(gun, "ReloadStartTime", now.magazine && m.loaded ? now.reloadStart / 1.12f : now.reloadStart);
    }
    m.reloading = reloading;
    m.ads = feel::toward(m.ads, sights ? 1.f : 0.f, sights ? 13.f : 16.f, f.dt);
    if (m.ads < 0.001f) m.ads = 0;
    m.reload = feel::toward(m.reload, reloading ? 1.f : 0.f, 9, f.dt);
    if (reloading) m.reloadFor = std::max(m.reloadFor, 0.f) + f.dt;
    else m.reloadFor = m.reload < 0.02f ? -1 : m.reloadFor + (m.reloadFor >= 0 ? f.dt : 0);
    m.cocking = feel::toward(m.cocking, il::get<bool>(gun, "<IsCocking>k__BackingField", false) && now.id == "pumpshotgun" ? 1.f : 0.f, 16, f.dt);
    bool running = body.sprinting && body.speed.z > 1 && !sights && !reloading && m.sinceShot > 0.4f && !il::get<bool>(gun, "aimStarted", false);
    m.run = feel::toward(m.run, running ? 1.f : 0.f, 9 / std::sqrt(weight()), f.dt);
    float extra = sights ? opt.zoom * now.profile.adsZoom : 0, least = opt.zoom > 0 ? now.minZoom : 0, most = opt.zoom > 0 ? now.maxZoom : 0;
    il::write(gun, "MinAimFOVReduction", sights ? least + extra * 0.8f : least * 0.4f);
    il::write(gun, "MaxAimFOVReduction", sights ? most + extra : most * 0.4f);
    float sure = il::get<float>(gun, "<Accuracy>k__BackingField", 0);
    if (opt.hip && !sights && sure > 0.35f) il::write(gun, "<Accuracy>k__BackingField", 0.35f);
}

static void meleeState(float dt) {
    Object* bat = now.item.object;
    float load = il::get<float>(bat, "load", 0), most = std::max(il::get<float>(bat, "MaxLoadTime", 1), 0.1f);
    float wound = std::clamp(load / most, 0.f, 1.f);
    if (m.load > 0.02f && load <= 0) {
        float power = opt.strength * (0.5f + 0.5f * m.load);
        impulse({V{0.001f, -0.001f, 0.006f} * power, V{4, 6, -3} * power});
        m.inspect = -1;
    }
    m.load = wound;
    m.wound = feel::toward(m.wound, wound, 12, dt);
}

static void inspecting(float dt, bool free, bool busy) {
    int vk = opt.inspect;
    bool key = free && vk && (GetAsyncKeyState(vk) & 0x8000);
    if (key && !m.key && !busy && m.inspect < 0) m.inspect = 0;
    m.key = key;
    if (m.inspect < 0) return;
    m.inspect += dt;
    if (busy) m.calm = feel::toward(m.calm, 0.f, 18, dt);
    if (m.inspect >= feel::inspectTime || m.calm < 0.01f) m.inspect = -1, m.calm = 1;
}

static Pose together(float dt, feel::Aim player, const Body& body, bool raised) {
    float power = opt.strength, rest = 1 - 0.86f * m.ads, heavy = weight();
    auto stance = stanceOf(body, raised);
    m.stance = feel::toward(m.stance, stance.move, 8 / std::sqrt(heavy), dt);
    m.stanceTurn = feel::toward(m.stanceTurn, stance.turn, 8 / std::sqrt(heavy), dt);
    m.lag = feel::toward(m.lag, V{}, 9, dt);
    m.lag.x = std::clamp(m.lag.x - player.x * 0.16f * heavy, -6.f, 6.f);
    m.lag.y = std::clamp(m.lag.y - player.y * 0.16f * heavy, -5.f, 5.f);
    m.kick.step({}, dt), m.kickTurn.step({}, dt), m.body.step({}, dt), m.bodyTurn.step({}, dt), m.draw.step({}, dt), m.drawTurn.step({}, dt);
    Pose p{m.kick.x + m.draw.x, m.kickTurn.x + m.drawTurn.x};
    p = p + Pose{m.body.x + m.stance * power, m.bodyTurn.x + m.stanceTurn * power} * rest;
    p = p + Pose{{m.lag.x * 0.0002f, m.lag.y * 0.0002f, 0}, {-m.lag.y * 0.5f, m.lag.x * 0.5f, -m.lag.x * 0.3f}} * (opt.sway * power * rest);
    p = p + feel::bobAt(m.stride, m.pace * heavy) * (opt.bob * power * rest);
    p = p + feel::breathAt(clockNow, heavy * (body.crouched ? 0.6f : 1.f)) * (opt.sway * power * (1 - 0.5f * m.ads));
    float tremble = m.wound > 0.95f ? 0.0002f : 0;
    p = p + Pose{{std::sin(clockNow * 47) * tremble, std::cos(clockNow * 53) * tremble, -0.003f * m.wound}, {-3 * m.wound, -2 * m.wound, 3 * m.wound}} * power;
    if (m.inspect >= 0) p = p + feel::play(feel::inspectKeys, m.inspect) * m.calm;
    return p;
}

static bool playing(const Frame& f, Object* hud) {
    Object* canvas = il::alive(hud) ? il::get<Object*>(hud, "canvas", nullptr) : nullptr;
    if (il::alive(canvas) && !il::value(il::call(canvas, "get_enabled"), true)) return false;
    if (il::alive(il::call(f.player, "get_CurrentVehicle"))) return false;
    Object* health = il::get<Object*>(f.player, "Health", nullptr);
    return !il::alive(health) || il::value(il::call(health, "get_IsAlive"), true);
}

static void crosshair(const Frame& f, const Body& body, bool free, bool busy) {
    View v;
    int style = opt.crossStyle;
    Object* hud = il::singleton(il::cls("ScheduleOne.UI", "HUD"));
    bool clear = now.gun && free && playing(f, hud);
    if (clear && style == CrossGame && il::get<float>(now.item.object, "<Aim>k__BackingField", 0) <= 0.5f) {
        bool shown = true;
        il::call(hud, "SetCrosshairVisible", {&shown});
    }
    v.cross = clear && style < CrossGame;
    static bool told;
    if (!told && clear) told = true, logf("gunplay: crosshair style %d, game hud %s", style, il::alive(hud) ? "found" : "missing");
    if (v.cross) {
        v.fade = (1 - m.ads * (now.lined ? 1.f : 0.5f)) * (busy ? 0.35f : 1.f);
        float flat = std::sqrt(body.speed.x * body.speed.x + body.speed.z * body.speed.z);
        v.move = body.grounded ? std::min(flat / 6, 1.f) : 1.f;
        v.kick = std::clamp(-m.kickTurn.x.x, 0.f, 12.f);
    }
    show(v);
    hideReticle(now.gun && style != CrossGame);
}

static Object* holding(const Frame& f, bool& gun) {
    gun = f.gun != nullptr;
    if (gun) return f.gun;
    Object* item = f.inventory ? il::call(f.inventory, "get_Equippable") : nullptr;
    return il::alive(item) && il::isA(item, cMelee()) ? item : nullptr;
}

static void tick(const Frame& f) {
    clockNow = f.seconds;
    cameraHeld.set(f.camera);
    if (opt.on) install();
    if (originalImpact) kills();
    bool gun = false;
    Object* item = opt.on ? holding(f, gun) : nullptr;
    if (now.item.object && (item != now.item.object || !il::alive(item) || il::nativePtr(item) != now.native)) drop(&f);
    if (!item) return;
    if (!now.item.object && !take(f.camera, item, gun)) return;
    if (!il::alive(now.avatar.object)) return drop(&f);
    if (f.paused || f.dt <= 0) return show({});
    bool canLook = il::get<bool>(f.camera, "<CanLook>k__BackingField", false) && !il::get<bool>(f.camera, "<transformOverriden>k__BackingField", false);
    bool typing = il::value(il::callStatic(cInput(), "get_IsTyping"), false);
    bool free = f.focused && !f.covered && canLook && !typing && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 0) == 0;
    Body body = bodyOf(f);
    steps(body, f.dt);
    if (gun) gunState(f, body, free);
    else meleeState(f.dt);
    bool raised = gun ? il::get<bool>(item, "aimStarted", false) : m.wound > 0.05f;
    inspecting(f.dt, free, raised || m.reloading || (body.sprinting && body.speed.z > 1));
    auto player = turnView(f.camera, f.dt, canLook);
    Pose extra = together(f.dt, player, body, raised);
    if (gun) poseGun(extra);
    else poseMelee(f.dt, extra);
    crosshair(f, body, free, m.reloading || m.inspect >= 0 || (body.sprinting && !raised));
}

static void leave() {
    drop(nullptr);
    for (auto& w : watched) w.health.set(nullptr), w = {};
    counted.clear();
    cameraHeld.set(nullptr);
    wrote = {};
    show({});
}

}

extern const Module gunplayModule;
const Module gunplayModule = {
    .name = "Gunplay",
    .load = gunplay::loadOptions,
    .save = gunplay::saveOptions,
    .tick = gunplay::tick,
    .leave = gunplay::leave,
    .draw = gunplay::drawView,
    .settings = gunplay::drawSettings,
    .covers = gunplay::demoOpen,
    .close = gunplay::closeDemo,
    .demo = gunplay::demoView,
};
