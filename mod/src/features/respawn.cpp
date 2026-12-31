#include "arrest_core.hpp"
#include "game.hpp"
#include "hook.hpp"
#include "il2cpp.hpp"
#include "inventory.hpp"
#include "module.hpp"
#include "style.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>

namespace respawn {
enum Choice { Usual, Home };
static std::atomic<bool> offered{false}, demo{false};
static std::atomic<int> choice{Usual};
static il::Held& screen = *new il::Held;
static Vec3 home;
static float waiting, settled;

using ScreenFn = void (*)(Object*, Method*);
static ScreenFn originalOpen, originalRespawn;

static Object* localPlayer() {
    Object* me = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "Local", &me);
    return il::alive(me) ? me : nullptr;
}

static bool alive() {
    Object* me = localPlayer();
    Object* health = me ? il::get<Object*>(me, "Health", nullptr) : nullptr;
    return il::alive(health) && il::value(il::call(health, "get_IsAlive"), false);
}

static bool findHome(Vec3& out) {
    Object* point = nullptr;
    Object* found = il::callStatic(il::cls("ScheduleOne.PlayerScripts", "PlayerManager"), "TryGetPropertyRespawnPoint", {&point});
    if (!il::value(found, false) || !il::alive(point)) return false;
    out = il::value(il::call(point, "get_position"), Vec3{});
    return true;
}

struct Area { float x, y, width, height; };

static void apart(Object* button, Object* other) {
    if (!il::alive(button) || !il::alive(other)) return;
    Object *mine = il::call(button, "get_transform"), *theirs = il::call(other, "get_transform");
    if (!mine || !theirs) return;
    Object* parent = il::call(mine, "get_parent");
    if (!il::alive(parent) || parent != il::call(theirs, "get_parent")) return;
    Class* layout = il::cls("UnityEngine.UI", "LayoutGroup");
    if (layout && il::alive(il::call(parent, "GetComponent", {il::typeOf(layout)}, "Type"))) return;
    Vec3 a = il::value(il::call(mine, "get_localPosition"), Vec3{}), b = il::value(il::call(theirs, "get_localPosition"), Vec3{});
    Area size = il::value(il::call(theirs, "get_rect"), Area{});
    if (size.height <= 0 || std::fabs(a.x - b.x) >= size.width || std::fabs(a.y - b.y) >= size.height) return;
    a.y = b.y + size.height + 12;
    il::call(mine, "set_localPosition", {&a});
    logf("respawn: button moved above the load button");
}

static void showButton(Object* self) {
    Object* button = il::get<Object*>(self, "respawnButton", nullptr);
    Object* object = il::alive(button) ? il::call(button, "get_gameObject") : nullptr;
    bool yes = true;
    if (object) il::call(object, "SetActive", {&yes});
    apart(button, il::get<Object*>(self, "loadSaveButton", nullptr));
    logf("respawn: button %s", object ? "shown" : "missing");
}

static void onOpen(Object* self, Method* m) {
    originalOpen(self, m);
    if (!arrest::mayRespawn(rules::now().death)) return;
    screen.set(self);
    showButton(self);
    choice = Usual;
    offered = !il::get<bool>(self, "arrested", false) && !game::status().wanted && findHome(home);
}

static void onRespawn(Object* self, Method* m) {
    bool real = il::get<bool>(self, "isOpen", false) && !alive();
    bool arrested = il::get<bool>(self, "arrested", false);
    bool loses = real && arrest::losesCarried(rules::now().death, arrested);
    if (loses && inv::saving()) return;
    if (loses) inv::loseCarried();
    if (real && offered && choice == Home) waiting = 20, settled = 0;
    offered = false;
    originalRespawn(self, m);
}

static void hooks() {
    static bool tried;
    if (tried) return;
    tried = true;
    Class* type = il::cls("ScheduleOne.UI", "DeathScreen");
    bool open = il::detour(il::code(il::method(type, "Open", 0)), (void*)onOpen, (void**)&originalOpen);
    bool click = il::detour(il::code(il::method(type, "RespawnClicked", 0)), (void*)onRespawn, (void**)&originalRespawn);
    logf("respawn hook open: %s, click: %s", open ? "ok" : "failed", click ? "ok" : "failed");
}

static void enter(const Frame&) {
    hooks();
    offered = false;
    waiting = 0;
}

static void tick(const Frame& frame) {
    if (offered && (!il::alive(screen.object) || !il::get<bool>(screen.object, "isOpen", false))) offered = false;
    if (waiting <= 0) return;
    waiting -= frame.dt;
    if (!alive() || (settled += frame.dt) < 0.5f) return;
    waiting = 0;
    game::teleport(home);
    logf("respawn: moved to the owned property");
}

static void leave() {
    offered = false;
    waiting = 0;
    screen.set(nullptr);
}

static bool clicked() {
    static bool down;
    bool now = hook::focused() && (GetAsyncKeyState(VK_LBUTTON) & 0x8000), edge = now && !down;
    down = now;
    return edge;
}

static ImVec2 pointer() {
    POINT at{};
    if (!GetCursorPos(&at) || !ScreenToClient(hook::handle(), &at)) return {-1, -1};
    return {(float)at.x, (float)at.y};
}

static void option(int which, const char* label, ImVec2 at, ImVec2 size, bool pressed) {
    ImDrawList* d = ImGui::GetForegroundDrawList();
    ImVec2 m = pointer(), end{at.x + size.x, at.y + size.y};
    bool over = m.x >= at.x && m.x < end.x && m.y >= at.y && m.y < end.y, on = choice == which;
    d->AddRectFilled(at, end, ui::tone(on ? 0x278218 : over ? 0x4D4D4D : 0x707070), 6 * ui::G);
    ImVec2 text = ui::measure(label, 16);
    ui::write({at.x + (size.x - text.x) / 2, at.y + size.y / 2}, label, 16, ui::tone(0xFFFFFF));
    if (over && pressed) choice = which;
}

static void draw() {
    bool pressed = clicked();
    if (!offered && !demo) return;
    ImVec2 display = ImGui::GetIO().DisplaySize;
    ui::G = std::max(display.y / 1080, 0.6f);
    ImVec2 size{210 * ui::G, 36 * ui::G};
    float y = std::floor(display.y * 0.86f), middle = std::floor(display.x / 2), gap = 6 * ui::G;
    ImVec2 title = ui::measure("Wake up at", 14);
    ui::write({middle - title.x / 2, y - 18 * ui::G}, "Wake up at", 14, ui::tone(0xFFFFFF));
    option(Usual, "As usual", {middle - size.x - gap, y}, size, pressed);
    option(Home, "Your property", {middle + gap, y}, size, pressed);
}

static void startDemo() { demo = GetEnvironmentVariableA("LEET_RESPAWN", nullptr, 0) > 0; }
}

extern const Module respawnModule;
const Module respawnModule = {
    .name = "Respawn",
    .enter = respawn::enter,
    .tick = respawn::tick,
    .leave = respawn::leave,
    .draw = respawn::draw,
    .demo = respawn::startDemo,
};
