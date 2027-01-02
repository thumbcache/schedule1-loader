#include "camera.hpp"
#include "camera_cabin.hpp"
#include "camera_cast.hpp"
#include "camera_options.hpp"
#include "module.hpp"
#include "substances.hpp"

namespace camera {
struct State {
    il::Held camera, lens, hands, neck, player, settings, inventory;
    Mode mode = Mode::First;
    Shoulder shoulder;
    FreeLook look;
    Lens width;
    Q rest, given;
    V move, turn;
    float ownFov = 0, wroteFov = 0, ownBoost = 0, scale = 1;
    bool placed = false, avatarShown = false, avatarWas = false, handsHidden = false, scaled = false, usedWheel = false, heldFirst = false, ownBody = false, headless = false;
    V neckSize{1, 1, 1};
    void* item = nullptr;
};
static State s;
static Aim current;
static bool keyWas, swapWas;
static float wheel;
static int latePasses;
static void (*dressing)();
static void (*checking)();

Mode mode() { return s.mode; }
const Aim& aim() { return current; }
void lean(Vec3 move, Vec3 turn) { s.move = {move.x, move.y, move.z}, s.turn = {turn.x, turn.y, turn.z}; }
void holdFirst(bool on) { s.heldFirst = on; }
void ownBody(bool on) { s.ownBody = on; }
void beforeDraw(void (*dress)(), void (*drawn)()) { dressing = dress, checking = drawn; }

static bool flag(Object* o, const char* name) { return il::get<bool>(o, name, false); }
static bool down(int vk) { return vk && GetAsyncKeyState(vk) & 0x8000; }

using ScrollFn = float (*)(Method*);
static ScrollFn originalScroll;
static float onScroll(Method* m) {
    float amount = originalScroll(m);
    if (!keyWas || !s.shoulder.blend) return amount;
    if (amount != 0) wheel = amount, s.usedWheel = true;
    return 0;
}

static bool alive(Object* player) {
    Object* health = il::get<Object*>(player, "Health", nullptr);
    return !il::alive(health) || il::value(il::call(health, "get_IsAlive"), true);
}

static bool free(const Frame& f) {
    if (flag(f.camera, "<ViewingAvatar>k__BackingField") || flag(f.camera, "<FreeCamEnabled>k__BackingField")) return false;
    return alive(f.player) && !flag(f.player, "<IsArrested>k__BackingField") && !substances::consuming();
}

static bool canOutside(const Frame& f) {
    if (!free(f) || s.heldFirst || flag(f.camera, "<transformOverriden>k__BackingField") || il::get<int>(f.camera, "<CameraMode>k__BackingField", 0) != 0) return false;
    return f.paused || f.covered || il::value(il::call(f.camera, "get_ActiveUIElementCount"), 0) == 0;
}

static bool typing() { return il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_IsTyping"), false); }

static void keys(const Frame& f, bool driving) {
    bool ready = f.focused && !f.covered && !f.paused && !typing() && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 0) == 0;
    bool key = ready && down(opt.key), swap = ready && down(opt.swap);
    if (key && !keyWas) s.usedWheel = false, wheel = 0;
    if (wheel != 0) opt.distance = std::clamp(opt.distance - (wheel > 0 ? 0.25f : -0.25f), 1.2f, 4.5f), wheel = 0, dirty = true;
    if (!key && keyWas && ready && !s.usedWheel) {
        std::atomic<bool>& on = driving ? opt.inCar : opt.outside;
        on = !on, dirty = true;
        logf("camera: %s view %s", driving ? "driver's" : "third person", on ? "on" : "off");
    }
    if (swap && !swapWas && s.mode == Mode::Shoulder) opt.leftSide = !opt.leftSide, dirty = true;
    keyWas = key, swapWas = swap;
}

static void hideSelfColliders() {
    Object* avatar = il::get<Object*>(s.player.object, "Avatar", nullptr);
    int layer = il::value(il::callStatic(il::cls("UnityEngine", "LayerMask"), "NameToLayer", {il::str("Invisible")}), -1);
    if (!il::alive(avatar) || layer < 0) return;
    for (Object* collider : il::array(il::get<Object*>(avatar, "_avatarColliders", nullptr)))
        if (Object* o = il::alive(collider) ? il::call(collider, "get_gameObject") : nullptr; il::alive(o)) il::call(o, "set_layer", {&layer});
}

static void showSelf(bool on) {
    Object* player = s.player.object;
    if (!il::alive(player)) return;
    Object* avatar = il::get<Object*>(player, "Avatar", nullptr);
    void* item = il::alive(avatar) ? il::nativePtr(il::get<Object*>(avatar, "<CurrentEquippable>k__BackingField", nullptr)) : nullptr;
    if (on == s.avatarShown && (!on || item == s.item)) return;
    if (on && !s.avatarShown) s.avatarWas = flag(player, "<ThirdPersonMeshesVisibleToLocalPlayer>k__BackingField");
    bool show = on || s.avatarWas || flag(s.camera.object, "<ViewingAvatar>k__BackingField") || il::get<int>(s.camera.object, "<CameraMode>k__BackingField", 0) == 2;
    il::call(player, "SetThirdPersonMeshesVisibility", {&show});
    if (on) hideSelfColliders();
    s.avatarShown = on, s.item = item;
}

static void showHands(bool on) {
    if (on != s.handsHidden || !il::alive(s.inventory.object)) return;
    il::call(s.inventory.object, "SetViewmodelVisible", {&on});
    s.handsHidden = !on;
}

static float castFree(V from, V way, float length) {
    Hit hit = sphere(from, way, Shoulder::radius, length, SolidView);
    return hit.any ? std::max(0.f, hit.distance - 0.02f) : length;
}

static void place(use::Place at) {
    Object* t = s.lens.object;
    if (s.mode == Mode::First) at.at = at.at + s.move;
    at.facing = at.facing * use::euler(s.turn);
    put(t, "set_position", at.at), put(t, "set_rotation", at.facing);
    s.given = quat(t, "get_localRotation"), s.placed = true;
}

static void unplace() {
    if (s.placed && il::alive(s.lens.object)) {
        Q now = quat(s.lens.object, "get_localRotation");
        if (std::abs(use::dot(now, s.given)) > 0.9999f) put(s.lens.object, "set_localRotation", s.rest);
        else s.rest = now;
    } else if (il::alive(s.lens.object)) s.rest = quat(s.lens.object, "get_localRotation");
    s.placed = false;
}

static void readAim(use::Place eye, use::Place seen) {
    V forward = ahead(seen.facing);
    float skip = std::max(0.f, use::dot(eye.at - seen.at, forward) + 0.3f);
    Hit hit = ray(seen.at + forward * skip, forward, 200, SolidAim);
    V point = hit.any ? hit.point : seen.at + forward * (skip + 200), way = point - eye.at;
    float length = use::length(way);
    way = use::unit(way, forward);
    Hit between = ray(eye.at, way, length - 0.25f, SolidAim);
    current = {true, between.any, {eye.at.x, eye.at.y, eye.at.z}, {way.x, way.y, way.z}, {point.x, point.y, point.z}};
}

static void shoulderView(const Frame& f, bool on) {
    Object* t = transformOf(f.camera);
    use::Place eye{vec(t, "get_position"), quat(t, "get_rotation")};
    Hit hit = ray(eye.at, ahead(eye.facing), Shoulder::farthest, SolidAim);
    float distance = opt.distance * (flag(f.camera, "<fovOverriden>k__BackingField") ? 0.6f : 1);
    use::Place at = s.shoulder.step(eye, opt.leftSide ? -1 : 1, distance, hit.any ? hit.distance : Shoulder::farthest, on, f.dt, castFree);
    float away = use::length(at.at - eye.at);
    showHands(s.shoulder.blend < 0.15f);
    showSelf(away > (s.avatarShown ? 0.45f : 0.6f));
    place(at);
    if (on && s.shoulder.blend >= 1) readAim(eye, at);
}

static void seatView(const Frame& f) {
    Vec2 axis = il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_CameraAxis"), Vec2{});
    float sense = il::alive(s.settings.object) ? il::value(il::call(s.settings.object, "get_LookSensitivity"), 1.f) : 1;
    bool ready = f.focused && !f.covered && !f.paused && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 0) == 0;
    if (!ready) axis = {};
    s.look.step(axis.x * sense * opt.look, axis.y * sense * opt.look, std::abs(cabin::speed()) > 8, opt.returns, f.dt);
    cabin::follow(f.dt);
}

static void placeSeat() {
    use::Place eye;
    if (!cabin::eye(eye)) return;
    place(eye * use::Place{s.look.move(), s.look.turn()});
}

static void lensWidth(const Frame& f, bool driving) {
    Object* settings = s.settings.object;
    float now = il::alive(settings) ? il::get<float>(settings, "CameraFOV", 0.f) : 0;
    if (now < 5) return;
    if (std::abs(now - s.wroteFov) > 0.01f) {
        if (std::abs(now - s.ownFov) > 0.01f && (s.ownFov > 0 || opt.foot <= 0)) opt.foot = std::clamp(now, 50.f, 110.f), dirty = true;
        s.ownFov = now;
        for (auto* v : {&opt.car, &opt.held})
            if (*v <= 0) *v = opt.foot.load();
        if (opt.seat <= 0) opt.seat = std::clamp(opt.foot + 4, 50.f, 90.f);
    }
    float wanted = s.width.step(s.mode == Mode::Seat ? opt.seat : driving ? opt.car : opt.foot, f.dt);
    if (il::write(settings, "CameraFOV", wanted)) s.wroteFov = wanted;
    if (s.ownBoost <= 0) s.ownBoost = il::get<float>(f.camera, "SprintFoVBoost", 0.f);
    if (s.ownBoost > 0) il::write(f.camera, "SprintFoVBoost", 1 + opt.sprint / 100);
}

static void scaleHands(float scale) {
    if (!il::alive(s.hands.object) || (scale == 1 && !s.scaled)) return;
    put(s.hands.object, "set_localScale", V{scale, scale, 1});
    s.scaled = scale != 1;
}

static void handsWidth() {
    Object* lens = il::alive(s.camera.object) ? il::get<Object*>(s.camera.object, "Camera", nullptr) : nullptr;
    if (!il::alive(lens) || s.mode != Mode::First || s.handsHidden || opt.held <= 0) return;
    float fov = il::value(il::call(lens, "get_fieldOfView"), 0.f), scale = heldScale(fov, opt.foot, opt.held);
    static bool told;
    if (!told) told = true, logf("camera: view %.0f, held items %.0f, scale %.3f", fov, opt.held.load(), scale);
    if (std::abs(scale - 1) > 0.002f) scaleHands(scale);
}

static Object* findNeck() {
    Object* avatar = il::alive(s.player.object) ? il::get<Object*>(s.player.object, "Avatar", nullptr) : nullptr;
    Object* hips = il::alive(avatar) ? il::get<Object*>(avatar, "HipBone", nullptr) : nullptr;
    return il::alive(hips) ? il::call(hips, "Find", {il::str("mixamorig:Spine/mixamorig:Spine1/mixamorig:Spine2/mixamorig:Neck")}) : nullptr;
}

static void hideHead(bool on) {
    if (on == s.headless) return;
    if (on && !il::alive(s.neck.object)) s.neck.set(findNeck());
    if (!il::alive(s.neck.object)) return void(s.headless = false);
    if (on) s.neckSize = vec(s.neck.object, "get_localScale");
    put(s.neck.object, "set_localScale", on ? V{0.001f, 0.001f, 0.001f} : s.neckSize);
    s.headless = on;
}

using CanvasFn = void (*)(Method*);
static CanvasFn originalCanvas;
static void onCanvas(Method* m) {
    if (il::alive(s.camera.object) && il::alive(s.lens.object)) {
        if (!latePasses++) logf("camera: late hook runs");
        if (s.mode == Mode::Seat) placeSeat();
        if (dressing) dressing();
        hideHead(s.ownBody && s.mode == Mode::First && s.avatarShown);
        handsWidth();
    }
    originalCanvas(m);
}

using LoopFn = void (*)(Object*, void*, Object*, Method*);
static LoopFn originalLoop;
static void onLoop(Object* pipeline, void* loop, Object* request, Method* m) {
    if (!request && checking && il::alive(s.camera.object)) checking();
    originalLoop(pipeline, loop, request, m);
    if (!request) scaleHands(1), hideHead(false);
}

static void install() {
    static bool tried;
    if (tried) return;
    tried = true;
    originalCanvas = (CanvasFn)il::swapMethod(il::method(il::cls("UnityEngine", "Canvas"), "SendWillRenderCanvases", 0), (void*)onCanvas);
    originalLoop = originalCanvas ? (LoopFn)il::swapMethod(il::method(il::cls("UnityEngine.Rendering", "RenderPipelineManager"), "DoRenderLoop_Internal", 3), (void*)onLoop) : nullptr;
    if (!il::detour(il::code(il::method(il::cls("ScheduleOne", "GameInput"), "get_MouseScrollDelta", 0)), (void*)onScroll, (void**)&originalScroll)) originalScroll = nullptr;
    logf("camera: late hook %s, frame hook %s, wheel hook %s", originalCanvas ? "ok" : "failed", originalLoop ? "ok" : "failed", originalScroll ? "ok" : "failed");
}

static void take(const Frame& f) {
    s.camera.set(f.camera), s.player.set(f.player), s.inventory.set(f.inventory);
    s.lens.set(transformOf(il::get<Object*>(f.camera, "Camera", nullptr)));
    if (!il::alive(s.hands.object) && il::alive(s.lens.object)) s.hands.set(il::call(s.lens.object, "Find", {il::str("ViewmodelContainer")}));
    s.settings.set(il::singleton(il::cls("ScheduleOne.DevUtilities", "Settings")));
}

static void enterMode(Mode next) {
    if (next == s.mode) return;
    if (s.mode == Mode::Seat) cabin::leave();
    if (next == Mode::Seat) showSelf(false), s.look = {};
    s.mode = next;
}

static void tick(const Frame& f) {
    install();
    take(f);
    current = {};
    if (!il::alive(s.lens.object)) return;
    unplace();
    Object* vehicle = il::get<Object*>(f.move, "<CurrentVehicle>k__BackingField", nullptr);
    bool driving = il::alive(vehicle);
    if (!f.paused) keys(f, driving);
    bool seat = driving && opt.inCar && free(f) && cabin::enter(f.player, vehicle);
    bool outside = !driving && opt.outside && canOutside(f);
    enterMode(seat ? Mode::Seat : outside ? Mode::Shoulder : Mode::First);
    lensWidth(f, driving);
    if (seat) {
        s.shoulder.rest(), showHands(true);
        seatView(f), placeSeat();
    } else if (outside || s.shoulder.blend > 0) {
        if (driving || !free(f)) s.shoulder.rest(), showSelf(false), showHands(true);
        else shoulderView(f, outside);
    } else {
        bool body = s.ownBody && !driving;
        showSelf(body), showHands(!body);
        if (!driving && (use::length(s.turn) > 0.01f || use::length(s.move) > 0.0005f)) {
            Object* t = transformOf(f.camera);
            place({vec(s.lens.object, "get_position"), quat(t, "get_rotation") * s.rest});
        }
    }
    if (dirty && !keyWas) saveOptions();
}

static void enter(const Frame& f) {
    s.shoulder.rest();
    take(f);
    logf("camera: lens %s, hands %s, settings %s", il::alive(s.lens.object) ? "found" : "missing", il::alive(s.hands.object) ? "found" : "missing", il::alive(s.settings.object) ? "found" : "missing");
}

static void leave() {
    unplace(), scaleHands(1), hideHead(false);
    showSelf(false), showHands(true);
    cabin::leave();
    if (il::alive(s.settings.object) && s.ownFov > 0) il::write(s.settings.object, "CameraFOV", s.ownFov);
    if (il::alive(s.camera.object) && s.ownBoost > 0) il::write(s.camera.object, "SprintFoVBoost", s.ownBoost);
    for (auto* h : {&s.camera, &s.lens, &s.hands, &s.neck, &s.player, &s.settings, &s.inventory}) h->set(nullptr);
    s = {};
    current = {};
    if (originalCanvas) logf("camera: late hook ran %d times", latePasses);
    latePasses = 0;
}

static void demo() {
    if (opt.foot <= 0) opt.foot = 75, opt.car = 75, opt.seat = 79, opt.held = 70;
}
}

extern const Module cameraModule;
const Module cameraModule = {.name = "Camera", .load = camera::loadOptions, .save = camera::saveOptions, .enter = camera::enter, .tick = camera::tick, .leave = camera::leave, .settings = camera::drawSettings, .demo = camera::demo};
