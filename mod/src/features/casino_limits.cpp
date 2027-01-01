#include "casino_limits_core.hpp"
#include "gangs.hpp"
#include "module.hpp"
#include "il2cpp.hpp"
#include "party.hpp"
#include <algorithm>
#include <cmath>

namespace casino {
using LimitFn = void (*)(Object*, float*, float*, Method*);
using OpenFn = void (*)(Object*, Object*, Method*);
using SlideFn = void (*)(Object*, float, Method*);
using PlainFn = void (*)(Object*, Method*);
static LimitFn originalLimits;
static OpenFn originalOpen;
static SlideFn originalSlide;
static PlainFn originalShow;
static auto& steps = *new std::vector<int>;
static bool setting, hooked, slotsDone;

static Object* sliderOf(Object* panel) {
    Object* s = il::get<Object*>(panel, "_betSlider", nullptr);
    return il::alive(s) ? s : nullptr;
}

static void onLimits(Object*, float* least, float* most, Method*) { *least = 10, *most = (float)stepsFor(gangs::cashNow()).back(); }

static void place(Object* panel) {
    Object *slider = sliderOf(panel), *game = il::get<Object*>(panel, "_gameController", nullptr);
    if (!slider || !il::alive(game) || steps.empty()) return;
    float at = (float)nearest(steps, il::get<float>(game, "<LocalPlayerBet>k__BackingField", 10.f));
    il::call(slider, "SetValueWithoutNotify", {&at});
}

static void onShow(Object* panel, Method* m) {
    originalShow(panel, m);
    if (!setting) place(panel);
}

static void onOpen(Object* panel, Object* game, Method* m) {
    steps = stepsFor(gangs::cashNow());
    setting = true;
    originalOpen(panel, game, m);
    if (Object* slider = sliderOf(panel)) {
        float least = 0, most = (float)std::max(1, (int)steps.size() - 1);
        bool whole = true;
        il::call(slider, "set_wholeNumbers", {&whole}), il::call(slider, "set_minValue", {&least}), il::call(slider, "set_maxValue", {&most});
    }
    setting = false;
    if (il::alive(game)) {
        float bet = (float)steps[(size_t)nearest(steps, il::get<float>(game, "<LocalPlayerBet>k__BackingField", 10.f))];
        il::call(game, "SetLocalPlayerBet", {&bet});
    }
    place(panel);
    static bool told;
    if (!told) told = true, logf("casino: bets up to %d, %d steps", steps.back(), (int)steps.size());
}

static void onSlide(Object* panel, float value, Method* m) {
    if (setting || steps.empty()) return;
    int at = std::isfinite(value) ? std::clamp((int)std::lround(value), 0, (int)steps.size() - 1) : 0;
    originalSlide(panel, (float)steps[(size_t)at], m);
}

static void hook() {
    if (hooked) return;
    hooked = true;
    Class *panel = il::cls("ScheduleOne.Casino.UI", "CasinoGameBetPanel"), *cards = il::cls("ScheduleOne.Casino", "BlackjackGameController");
    bool ok = il::detour(il::code(il::method(panel, "RefreshDisplayedBet", 0)), (void*)onShow, (void**)&originalShow) &&
              il::detour(il::code(il::method(panel, "BetSliderChanged", 1)), (void*)onSlide, (void**)&originalSlide) &&
              il::detour(il::code(il::method(panel, "Open", 1)), (void*)onOpen, (void**)&originalOpen);
    ok = ok && il::detour(il::code(il::method(cards, "GetBetLimits", 2)), (void*)onLimits, (void**)&originalLimits);
    logf("casino: table limits %s", ok ? "lifted" : "could not be lifted");
}

static void slots() {
    Class* c = il::cls("ScheduleOne.Casino", "SlotMachine");
    Object* now = nullptr;
    if (!il::getStatic(c, "BetAmounts", &now) || !now) return;
    size_t count = *(size_t*)((char*)now + 0x18);
    if (!count || count > 32) return;
    int* from = (int*)((char*)now + 0x20);
    std::vector<int> all = slotBets({from, from + count});
    slotsDone = true;
    if (all.size() == count) return;
    Object* fresh = il::newArray(il::cls("System", "Int32"), all.size());
    if (!fresh) return;
    std::copy(all.begin(), all.end(), (int*)((char*)fresh + 0x20));
    bool ok = il::setStatic(c, "BetAmounts", fresh);
    logf("casino: slot machines take %d bets, up to %d, %s", (int)all.size(), all.back(), ok ? "ok" : "failed");
}

static void tick(const Frame& f) {
    static float wait;
    hook();
    if (slotsDone || (wait -= f.dt) > 0) return;
    wait = 2;
    if (party::everyoneHasMod()) slots();
}
}

extern const Module casinoLimitsModule;
const Module casinoLimitsModule = {.name = "Casino limits", .tick = casino::tick};
