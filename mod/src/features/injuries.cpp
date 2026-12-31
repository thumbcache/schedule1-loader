#include "injuries.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "inventory_core.hpp"
#include "module.hpp"
#include "moves_fall.hpp"
#include "style.hpp"
#include "substances.hpp"
#include "weapons.hpp"
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

namespace injuries {
static std::atomic<bool> on{true}, display{true};
static std::atomic<float> strength{100};
static const char* const label = "leetinjury";

struct Gun {
    void* native = nullptr;
    il::Held object;
    float start = 0, each = 0, end = 0;
};
struct Applied {
    float speed = 1, stamina = 0, yaw = 0, pitch = 0;
    bool blocked = false;
};
struct State {
    Body body;
    Breath breath;
    std::filesystem::path file;
    std::string written;
    int minute = -1;
    float cooldown = 0, grace = 3, stride = 0, clock = 0, bled = 0, sinceItems = 9, sinceSave = 0, promptAge = 99;
    bool pressed = false, fell = false;
    void* held = nullptr;
};
static State s;
static Gun gun;
static Applied did;

static V vec(Object* t, const char* getter) { return il::value(il::call(t, getter), V{}); }
static bool flag(Object* o, const char* field) { return il::get<bool>(o, field, false); }
static Object* healthOf(Object* player) {
    Object* health = il::get<Object*>(player, "Health", nullptr);
    return il::alive(health) ? health : nullptr;
}
static float strong() { return std::clamp(strength.load() / 100, 0.25f, 2.f); }
static bool alive(Object* player) {
    Object* health = healthOf(player);
    return !health || il::value(il::call(health, "get_IsAlive"), true);
}
static bool inCar(const Frame& f) { return il::alive(il::get<Object*>(f.move, "<CurrentVehicle>k__BackingField", nullptr)); }

static void told(const char* what, bool ok) {
    static std::vector<std::string> known;
    if (std::find(known.begin(), known.end(), what) != known.end()) return;
    known.push_back(what);
    logf("injuries: %s %s", what, ok ? "ok" : "failed");
}

static std::filesystem::path optionFile() { return std::filesystem::path(gameDir()) / L"leet-injuries.ini"; }
static void load() {
    declareItems();
    std::ifstream f(optionFile());
    for (std::string line; std::getline(f, line);) {
        if (line.rfind("on=", 0) == 0) on = line != "on=0";
        if (line.rfind("display=", 0) == 0) display = line != "display=0";
        if (line.rfind("strength=", 0) == 0) {
            float v = (float)std::atof(line.c_str() + 9);
            strength = std::isfinite(v) ? std::clamp(v, 25.f, 200.f) : 100;
        }
    }
}
static void save() { std::ofstream(optionFile()) << "on=" << on.load() << "\ndisplay=" << display.load() << "\nstrength=" << strength.load() << '\n'; }

static std::filesystem::path worldFile(Object* player) {
    int seed = il::value(il::callStatic(il::cls("ScheduleOne.DevUtilities", "GameManager"), "get_Seed"), 0);
    std::string code = il::text(il::call(player, "get_PlayerCode"));
    if (!seed || code.empty()) return {};
    return std::filesystem::path(gameDir()) / L"leet-injuries" / (inv::safeName("world-" + std::to_string(seed)) + "-" + inv::safeName(code) + ".txt");
}

static int minuteNow() {
    Object* time = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    return time ? il::value(il::call(time, "GetTotalMinSum"), -1) : -1;
}

static void keep() {
    if (s.file.empty() || s.minute < 0) return;
    std::string text = write(s.body, s.minute);
    s.sinceSave = 0;
    if (text == s.written) return;
    std::error_code e;
    if (!s.body.any() && s.body.pills <= 0) {
        std::filesystem::remove(s.file, e);
        s.written = text;
        return;
    }
    std::filesystem::create_directories(s.file.parent_path(), e);
    auto fresh = s.file;
    fresh += L".new";
    {
        std::ofstream f(fresh, std::ios::trunc);
        f << text;
        f.flush();
        if (!f) return told("saving", false);
    }
    std::filesystem::rename(fresh, s.file, e);
    told("saving", !e);
    if (!e) s.written = text;
}

static void open(Object* player) {
    if (!s.file.empty() || minuteNow() < 0) return;
    s.file = worldFile(player);
    if (s.file.empty()) return;
    std::ifstream f(s.file);
    std::ostringstream text;
    text << f.rdbuf();
    int then = 0;
    bool found = f && read(text.str(), s.body, then);
    s.minute = minuteNow();
    if (found) heal(s.body, (float)std::max(0, s.minute - then)), changed();
    logf("injuries: %s for this world", found ? "loaded" : "nothing saved");
}

static void cure(const char* why) {
    if (!s.body.any() && s.body.pills <= 0) return;
    s.body = {}, s.breath = {};
    keep();
    logf("injuries: cleared, %s", why);
}

static void pace(Object* move, float speed) {
    if (std::fabs(speed - did.speed) < 0.01f) return;
    Object* stack = il::get<Object*>(move, "MoveSpeedMultiplierStack", nullptr);
    if (!stack) return told("walking speed", false);
    if (did.speed != 1) il::call(stack, "Remove", {il::str(label)});
    did.speed = 1;
    if (speed > 0.99f) return;
    int mode = 2, order = 8;
    bool ok = false;
    Object* entry = il::create(il::nested(il::cls("ScheduleOne.Tools", "FloatStack"), "StackEntry"));
    if (entry) il::call(entry, ".ctor", {il::str(label), &speed, &mode, &order}, nullptr, &ok);
    if (ok) il::call(stack, "Add", {entry}, nullptr, &ok);
    if (ok) did.speed = speed;
    told("walking speed", ok);
}

static void block(Object* move, bool wanted) {
    if (wanted == did.blocked) return;
    bool ok = false;
    il::call(move, wanted ? "AddSprintBlocker" : "RemoveSprintBlocker", {il::str(label)}, nullptr, &ok);
    if (ok) did.blocked = wanted;
    told("no sprinting", ok);
}

static void stamina(float share) {
    Class* type = il::cls("ScheduleOne.PlayerScripts", "PlayerMovement");
    if (did.stamina <= 0) {
        if (share > 0.99f || !il::getStatic(type, "StaminaReserveMax", &did.stamina)) return;
        if (!(did.stamina > 1)) return void(did.stamina = 0);
    }
    float value = did.stamina * share;
    il::setStatic(type, "StaminaReserveMax", &value);
    told("lower stamina", true);
    if (share > 0.99f) did.stamina = 0;
}

static void clampStamina(Object* move, float share) {
    if (did.stamina <= 0) return;
    float most = did.stamina * share;
    bool notify = false;
    if (il::get<float>(move, "<CurrentStaminaReserve>k__BackingField", 0) > most) il::call(move, "SetStamina", {&most, &notify});
}

static void restoreGun() {
    if (il::alive(gun.object.object) && il::nativePtr(gun.object.object) == gun.native) il::write(gun.object.object, "ReloadIndividalTime", gun.each), il::write(gun.object.object, "ReloadEndTime", gun.end);
    gun.object.set(nullptr);
    gun = {};
}

static void reloading(Object* held, float slower) {
    if (!held || slower < 1.01f) return gun.native ? restoreGun() : void();
    if (il::nativePtr(held) != gun.native) {
        restoreGun();
        bool ok = il::read(held, "ReloadStartTime", gun.start) && il::read(held, "ReloadIndividalTime", gun.each) && il::read(held, "ReloadEndTime", gun.end);
        told("slower reloading", ok);
        if (!ok) return void(gun = {});
        gun.object.set(held), gun.native = il::nativePtr(held);
    }
    if (flag(held, "<IsReloading>k__BackingField")) return;
    il::write(held, "ReloadIndividalTime", gun.each * slower);
    il::write(held, "ReloadEndTime", gun.end + (gun.start + gun.end) * (slower - 1));
}

static bool canTurn(const Frame& f) {
    return !f.covered && !f.paused && flag(f.camera, "<CanLook>k__BackingField") && !flag(f.camera, "<transformOverriden>k__BackingField") && !flag(f.camera, "<FreeCamEnabled>k__BackingField") &&
           !flag(f.camera, "<ViewingAvatar>k__BackingField") && !il::get<Object*>(f.camera, "focusRoutine", nullptr) && il::get<int>(f.camera, "<CameraMode>k__BackingField", 0) == 0;
}

static void turnView(const Frame& f, Swing want) {
    float dy = want.yaw - did.yaw, dp = want.pitch - did.pitch;
    if (std::fabs(dy) + std::fabs(dp) < 0.0002f || !canTurn(f)) return;
    float most = 14 * f.dt;
    dy = std::clamp(dy, -most, most), dp = std::clamp(dp, -most, most);
    Object *eye = il::call(f.camera, "get_transform"), *body = il::call(f.player, "get_transform");
    if (!il::alive(eye) || !il::alive(body)) return;
    V b = vec(body, "get_eulerAngles"), e = vec(eye, "get_localEulerAngles");
    float up = std::remainder(e.x, 360.f);
    if (std::fabs(up) > 80) dp = 0;
    b.y += dy, e.x = up + dp;
    il::call(body, "set_eulerAngles", {&b});
    il::call(eye, "set_localEulerAngles", {&e});
    did.yaw += dy, did.pitch += dp;
}

static float walking(const Frame& f) {
    Object* controller = il::get<Object*>(f.move, "Controller", nullptr);
    if (!il::alive(controller) || !flag(f.player, "<IsGrounded>k__BackingField") || inCar(f)) return 0;
    V speed = vec(controller, "get_velocity");
    return std::hypot(speed.x, speed.z);
}

static void bleeding(const Frame& f, float drain) {
    if (drain <= 0 || (s.bled += f.dt) < 1) return;
    float minutes = s.bled;
    s.bled = 0;
    Object* health = healthOf(f.player);
    float now = health ? il::value(il::call(health, "get_CurrentHealth"), 0.f) : 0;
    if (now <= 0) return;
    il::write(health, "<TimeSinceLastDamage>k__BackingField", 0.f);
    float next = bleed(now, drain, minutes);
    bool ok = true;
    if (next < now) il::call(health, "SetHealth", {&next}, nullptr, &ok);
    told("bleeding", ok);
}

static void apply(const Frame& f) {
    Effects e = effectsOf(s.body);
    float speed = walking(f);
    if (speed > 0.3f) s.stride = std::fmod(s.stride + f.dt * (3.2f + speed * 1.1f), 6.2831853f);
    s.clock = std::fmod(s.clock + f.dt, 6283.1853f);
    bool tired = s.breath.step(flag(f.move, "<IsSprinting>k__BackingField") && speed > 3, e.winded, f.dt);
    pace(f.move, e.speed * (speed > 0.3f ? limpPace(s.stride, e.limp) : 1));
    block(f.move, e.noSprint || tired);
    stamina(e.stamina);
    clampStamina(f.move, e.stamina);
    reloading(f.gun, e.reload);
    Swing swing;
    if (f.gun) swing = shakeAt(s.clock, e.shake, flag(f.gun, "aimStarted"));
    if (speed > 0.3f) {
        Swing step = limpAt(s.stride, e.limp);
        swing = {swing.yaw + step.yaw, swing.pitch + step.pitch};
    }
    turnView(f, swing);
    bleeding(f, e.drain);
}

static void undo(Object* move) {
    if (il::alive(move)) pace(move, 1), block(move, false);
    stamina(1);
    restoreGun();
}

static float roll() {
    static std::mt19937 dice{std::random_device{}()};
    return std::uniform_real_distribution<float>(0, 1)(dice);
}

static bool damage(Object* player, const Strike& hit, float amount) {
    Object* impact = il::create(il::cls("ScheduleOne.Combat", "Impact"));
    bool ok = false;
    V at = hit.at, way = hit.way;
    float force = std::min(60 + hit.speed * 12, 400.f);
    int metal = 1, id = (int)(roll() * 2000000000);
    il::call(impact, ".ctor", {&at, &way, &force, &amount, &metal, nullptr, &id}, nullptr, &ok);
    if (ok) il::call(player, "SendImpact", {impact}, nullptr, &ok);
    told("car damage", ok);
    return ok;
}

static void throwOver(const Frame& f, const Strike& hit, float severity) {
    if (flag(f.player, "<IsSkating>k__BackingField")) il::call(f.player, "DismountSkateboard");
    s.fell = severity > 0.05f && moves::fall::start(hit.way, 0.25f + 0.75f * severity, 1.4f + 2.8f * severity);
    if (s.fell) return;
    V way = hit.way;
    float force = 3 + 7 * severity, lasts = 0.6f, shake = 0.4f + severity, time = 0.4f;
    bool fade = true;
    il::call(f.move, "SetResidualVelocity", {&way, &force, &lasts});
    il::call(f.camera, "StartCameraShake", {&shake, &time, &fade});
}

static void struck(const Frame& f, const Strike& hit) {
    Object* health = healthOf(f.player);
    float before = health ? il::value(il::call(health, "get_CurrentHealth"), 0.f) : 0, amount = damageOf(hit.speed, strong()), severity = severityOf(hit.speed);
    if (before <= 0 || amount <= 0 || !damage(f.player, hit, amount)) return;
    s.cooldown = 2.5f;
    logf("injuries: hit by a car at %.0f km/h, damage %.0f", hit.speed * 3.6f, amount);
    if (amount >= before) return;
    float rolls[KindCount];
    for (float& r : rolls) r = roll();
    unsigned fresh = hurt(s.body, severity, strong(), rolls);
    for (int k = 0; k < KindCount; k++)
        if (fresh >> k & 1) logf("injuries: %s", courses[k].name);
    throwOver(f, hit, severity);
    changed();
    keep();
}

static bool hospital() {
    Object* bill = il::singleton(il::cls("ScheduleOne.UI", "HospitalBillScreen"));
    return bill && flag(bill, "<isOpen>k__BackingField");
}

static bool safe(const Frame& f) {
    for (const char* state : {"<IsArrested>k__BackingField", "<IsUnconscious>k__BackingField", "<IsSleeping>k__BackingField", "<IsRagdolled>k__BackingField"})
        if (flag(f.player, state)) return true;
    return inCar(f) || f.paused;
}

static void useUp(const std::string& id, Treatment treatment) {
    Object* inventory = il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerInventory"));
    Object* slot = inventory ? il::call(inventory, "get_equippedSlot") : nullptr;
    Object* item = slot ? il::call(slot, "get_ItemInstance") : nullptr;
    if (!item || weapons::idOf(item) != id || !planOf(s.body, treatment).useful) return;
    bool internal = false;
    int gone = -1;
    il::call(slot, "ChangeQuantity", {&gone, &internal});
    il::call(inventory, "Reequip");
    float gives = treat(s.body, treatment);
    Object* me = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "Local", &me);
    Object* health = il::alive(me) ? healthOf(me) : nullptr;
    float now = health ? il::value(il::call(health, "get_CurrentHealth"), 0.f) : 0;
    if (gives > 0 && now > 0) now = std::min(100.f, now + gives), il::call(health, "SetHealth", {&now});
    logf("injuries: used %s", id.c_str());
    changed();
    keep();
}

static bool clicked(const Frame& f) {
    int primary = 0;
    bool now = !f.covered && !f.paused && f.focused && il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "GetButton", {&primary}), false), edge = now && !s.pressed;
    s.pressed = now;
    return edge;
}

static std::string hold(const Frame& f) {
    bool click = clicked(f);
    Object* item = il::call(f.inventory, "get_EquippedItem");
    std::string id = item ? weapons::idOf(item) : "";
    int which = treatmentOf(id);
    if (which < 0) return s.held = nullptr, "";
    if (void* now = il::nativePtr(il::call(f.inventory, "get_Equippable")); now != s.held) s.held = now, s.promptAge = 0;
    s.promptAge += f.dt;
    bool ready = !il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_IsTyping"), true) && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 0) == 0;
    if (!ready || substances::consuming() || moves::fall::running()) return "";
    if (!click || s.promptAge < 0.25f) return "Left click to use";
    Plan plan = planOf(s.body, (Treatment)which);
    if (!plan.useful) return weapons::say(plan.reason), "";
    auto done = [id, which] { useUp(id, (Treatment)which); };
    if (!substances::consume({substances::Kind::Weed, substances::Way::Swallow, 0, plan.limb ? 1.f : 0.5f, id}, done)) told("use animation", false), done();
    return "";
}

static void passTime() {
    int now = minuteNow();
    if (now < 0 || s.minute < 0) return;
    int minutes = now - s.minute;
    if (!minutes) return;
    bool was = s.body.any();
    heal(s.body, (float)std::max(0, minutes));
    s.minute = now;
    if (was && !s.body.any()) logf("injuries: healed"), changed();
}

static bool hudShown(const Frame& f) {
    if (f.paused || f.covered || !alive(f.player)) return false;
    Object* hud = il::singleton(il::cls("ScheduleOne.UI", "HUD"));
    Object* canvas = hud ? il::get<Object*>(hud, "canvas", nullptr) : nullptr;
    return !il::alive(canvas) || il::value(il::call(canvas, "get_enabled"), true);
}

static void menu() {
    static DWORD last;
    if (GetTickCount() - last < 200) return;
    last = GetTickCount();
    registerItems();
}

static void enter(const Frame&) {
    s = {};
    did = {};
    forgetCars();
}

static void tick(const Frame& f) {
    if (!il::alive(f.player) || !il::alive(f.move) || !il::alive(f.camera) || !il::alive(f.inventory)) return;
    open(f.player);
    passTime();
    s.cooldown = std::max(0.f, s.cooldown - f.dt), s.grace = std::max(0.f, s.grace - f.dt);
    if (!alive(f.player)) cure("you died"), s.grace = 5;
    else if (hospital()) cure("the hospital treated you");
    if (!on) cure("switched off");
    if (safe(f) || moves::fall::running()) s.grace = std::max(s.grace, 1.f);
    Strike hit;
    bool contact = on && watch(f, hit);
    if (contact && s.cooldown <= 0 && s.grace <= 0 && !flag(f.camera, "<FreeCamEnabled>k__BackingField")) struck(f, hit);
    apply(f);
    View v;
    v.prompt = hold(f), v.promptAge = s.promptAge;
    v.shown = hudShown(f);
    if (display) v.body = s.body;
    show(std::move(v));
    s.sinceItems += f.dt, s.sinceSave += f.dt;
    if (s.sinceSave > 10) keep();
    if (s.sinceItems < 0.5f) return;
    s.sinceItems = 0;
    registerItems();
    stockShops(weapons::contentOpen());
}

static void leave() {
    keep();
    undo(nullptr);
    forgetCars();
    forgetShops();
    s = {};
    did = {};
    show({});
}

static void settings() {
    static bool moved;
    bool value = on;
    if (ui::gameTick("Injuries from cars", value)) on = value, save();
    ui::hintText("Cars that hit you hurt you and can break bones. Turning it off heals everything.");
    ui::hintText("In multiplayer this only counts for you.");
    moved |= ui::gameSlider("Injury strength", strength, 25, 200, "%.0f%%");
    if (moved && !ImGui::IsMouseDown(0)) moved = false, save();
    value = display;
    if (ui::gameTick("Show injuries on screen", value)) display = value, save();
    ui::hintText("The gas marts sell bandages, splints, painkillers and first aid kits. Hold one and left click.");
}

static void demo() {
    char text[16] = "";
    GetEnvironmentVariableA("LEET_INJURIES", text, sizeof text);
    if (!*text) return;
    int scene = atoi(text);
    View v;
    v.shown = true, v.prompt = "Left click to use", v.promptAge = 1;
    float all[KindCount] = {};
    hurt(v.body, 1, 1, all);
    if (scene == 2) v.body.wounds[Bleeding] = {}, v.body.wounds[Leg].treated = true, v.body.pills = 200, v.body.wounds[Arm] = {};
    if (scene == 3) v.body = {}, v.body.wounds[Bruise].left = 90;
    static bool once;
    if (!once) once = true, changed();
    show(std::move(v));
}
}

extern const Module injuriesModule;
const Module injuriesModule{.name = "injuries", .load = injuries::load, .save = injuries::save, .menu = injuries::menu, .enter = injuries::enter, .tick = injuries::tick, .leave = injuries::leave, .draw = injuries::drawStatus, .settings = injuries::settings, .demo = injuries::demo};
