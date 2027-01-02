#include "revs.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include "revs_core.hpp"

namespace revs {
static il::Held car;
static Hold hold;
static float share, steer;
static bool ours;

static bool mine(Object* v) { return v && car.object == v; }
bool held(Object* v) { return mine(v) && hold.parked; }
float foot(Object* v) { return mine(v) ? hold.foot : 0; }
void turning(Object* v, float now) { if (mine(v)) share = now; }
float rubber(Object* v) { return mine(v) ? rubberOf(hold) : 0; }

static void letGo() {
    if (ours && il::alive(car.object)) {
        float none = 0;
        bool off = false;
        il::write(car.object, "throttleOverride", none), il::write(car.object, "steerOverride", none);
        il::write(car.object, "handbrakeOverride", off), il::write(car.object, "overrideControls", off);
    }
    ours = false;
}

static void leave() { letGo(), car.set(nullptr), hold = {}, share = steer = 0; }

static void tick(const Frame& f) {
    Object* now = f.move ? il::get<Object*>(f.move, "<CurrentVehicle>k__BackingField", nullptr) : nullptr;
    if (!il::alive(now) || !il::get<bool>(now, "<LocalPlayerIsDriver>k__BackingField", false)) now = nullptr;
    if (now != car.object) leave(), car.set(now);
    if (!now || (!ours && il::get<bool>(now, "overrideControls", false))) return void(hold = {});
    bool free = f.focused && !f.covered && !f.paused && !il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_IsTyping"), false);
    auto down = [&](int a, int b) { return free && ((GetAsyncKeyState(a) & 0x8000) || (GetAsyncKeyState(b) & 0x8000)); };
    step(hold, {down('W', VK_UP), down('S', VK_DOWN), il::value(il::call(now, "get_Speed_Kmh"), 0.f), share, f.dt});
    if (!hold.held) return letGo();
    float want = (float)down('D', VK_RIGHT) - (float)down('A', VK_LEFT);
    if (!ours) steer = 0, logf("revs: on the brake");
    steer += std::clamp(want - steer, -4 * f.dt, 4 * f.dt), ours = true;
    il::write(now, "throttleOverride", hold.throttle), il::write(now, "steerOverride", steer);
    il::write(now, "handbrakeOverride", hold.parked), il::write(now, "overrideControls", true);
}
}

extern const Module revsModule;
const Module revsModule{.name = "Revving", .tick = revs::tick, .leave = revs::leave};
