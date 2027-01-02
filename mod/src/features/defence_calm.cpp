#include "defence.hpp"
#include "il2cpp.hpp"
#include "npcs.hpp"
#include <algorithm>
#include <memory>
#include <utility>

namespace defence {
struct Steady { il::Held npc, responses; float said = 0; };
static std::vector<std::unique_ptr<Steady>>& steady = *new std::vector<std::unique_ptr<Steady>>;
using ImpactFn = void (*)(Object*, Object*, Method*);
static ImpactFn original;
static bool complaint;

static void onImpact(Object* responses, Object* impact, Method* m) {
    for (auto& s : steady)
        if (s->responses.object == responses) return void(complaint = s->said <= 0 ? (s->said = 6, true) : complaint);
    original(responses, impact, m);
}

static void hook() {
    static bool tried;
    if (std::exchange(tried, true)) return;
    Method* m = il::method(il::cls("ScheduleOne.NPCs.Responses", "NPCResponses"), "ImpactReceived", 1);
    logf("defence: guards take a hit %s", m && il::detour(il::code(m), (void*)onImpact, (void**)&original) ? "calmly" : "badly, the hook failed");
}

static Object* behaviourOf(Object* npc, const char* name) {
    Object* all = il::call(npc, "get_Behaviour");
    Object* one = il::alive(all) ? il::get<Object*>(all, name, nullptr) : nullptr;
    return il::alive(one) && il::get<bool>(one, "<Enabled>k__BackingField", false) ? one : nullptr;
}

static bool onPlayer(Object* fight) {
    Object* target = il::call(fight, "get_Target");
    return il::alive(target) && il::isA(target, il::cls("ScheduleOne.PlayerScripts", "Player"));
}

static void settle(Object* npc, bool host) {
    if (!host) return;
    for (const char* name : {"FleeBehaviour", "CoweringBehaviour", "CallPoliceBehaviour"})
        if (Object* one = behaviourOf(npc, name)) il::call(one, "Disable_Server");
    if (Object* fight = behaviourOf(npc, "CombatBehaviour"); fight && onPlayer(fight)) il::call(fight, "Disable_Server");
}

static void take(Object* npc) {
    Object* own = il::call(npc, "get_Responses");
    if (!il::alive(own)) return;
    auto s = std::make_unique<Steady>();
    s->npc.set(npc), s->responses.set(own);
    if (il::isA(own, il::cls("ScheduleOne.NPCs.Responses", "NPCResponses_Civilian"))) il::write(own, "OverrideThreatResponses", true), il::write(own, "ThreatResponseOverride", 0);
    steady.push_back(std::move(s));
}

void calmTick(bool host, float dt) {
    static float wait;
    for (auto& s : steady) s->said = std::max(0.f, s->said - dt);
    if (std::exchange(complaint, false)) {
        for (auto& s : steady) {
            Object* talk = s->said > 5 && il::alive(s->npc.object) ? il::call(s->npc.object, "get_DialogueHandler") : nullptr;
            float seconds = 3;
            if (il::alive(talk)) il::call(talk, "ShowRawWorldspaceText", {il::str("Easy. I am on your side."), &seconds});
        }
    }
    if ((wait -= dt) > 0) return;
    wait = 0.25f;
    hook();
    std::erase_if(steady, [](auto& s) { return !il::alive(s->npc.object); });
    for (auto look : {npcs::Look::Guard1, npcs::Look::Guard2, npcs::Look::Guard3})
        for (Object* npc : npcs::wearing(look)) {
            if (!il::alive(npc)) continue;
            if (std::none_of(steady.begin(), steady.end(), [&](auto& s) { return s->npc.object == npc; })) take(npc);
            settle(npc, host);
        }
}

void calmClear() { steady.clear(), complaint = false; }
}
