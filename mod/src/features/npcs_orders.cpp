#include "npcs_internal.hpp"

namespace npcs {
static Object* movement(Person& p) { return part(p, "get_Movement"); }

static void hurry(Person& p, bool run) {
    Object* control = il::call(movement(p), "get_SpeedController");
    il::Held id;
    id.set(il::str("leet_run"));
    float speed = 0.6f;
    int priority = 5, share = 0;
    if (run) il::call(control, "AddSpeedControl", {id.object, &speed, &priority, &share});
    else if (il::value(il::call(control, "DoesSpeedControlExist", {id.object}), false)) il::call(control, "RemoveSpeedControl", {id.object});
    id.set(nullptr);
}

bool goTo(Person& p, Vec3 to, bool run) {
    Object* m = movement(p);
    if (!m) return false;
    hurry(p, run);
    bool ok = false;
    il::call(m, "SetDestination", {&to}, "Vector3", &ok);
    return ok;
}
void halt(Person& p) { il::call(movement(p), "Stop"); }
bool moving(Person& p) { return il::value(il::call(movement(p), "get_IsMoving"), false); }

bool reacting(Person& p) {
    Object* all = behaviours(p);
    if (!all) return true;
    for (const char* name : {"CombatBehaviour", "FleeBehaviour", "CoweringBehaviour", "CallPoliceBehaviour", "RagdollBehaviour", "HeavyFlinchBehaviour", "GenericDialogueBehaviour", "FaceTargetBehaviour", "UnconsciousBehaviour", "DeadBehaviour", "SummonBehaviour"}) {
        Object* one = il::get<Object*>(all, name, nullptr);
        if (il::alive(one) && il::get<bool>(one, "<Enabled>k__BackingField", false)) return true;
    }
    return false;
}

static Object* actNamed(Person& p, const std::string& name) { return il::call(behaviours(p), "GetBehaviour", {il::str(name)}, "String"); }

bool startAct(Person& p, const char* name, Vec3 at, Vec3 facing, int item) {
    stopAct(p);
    Object* act = actNamed(p, name);
    if (!il::alive(act)) return false;
    bool ok = false;
    il::call(act, "Set_Client", {nullptr, &at, &facing, &item}, nullptr, &ok);
    if (!ok) return false;
    il::call(act, "Enable_Server", {}, nullptr, &ok);
    if (ok) p.life.act = name;
    return ok;
}

void stopAct(Person& p) {
    if (p.life.act.empty()) return;
    Object* act = actNamed(p, p.life.act);
    if (il::alive(act)) il::call(act, "Disable_Server");
    p.life.act.clear();
}

bool enterDoor(Person& p, const Door& d) {
    bool ok = false;
    int index = d.index;
    il::call(p.npc.object, "EnterBuilding", {nullptr, il::str(d.guid), &index}, nullptr, &ok);
    return ok;
}
void exitDoor(Person& p) { il::call(p.npc.object, "ExitBuilding", {il::str("")}, "String"); }
bool inside(Person& p) { return il::value(il::call(p.npc.object, "get_isInBuilding"), false); }

static void useSeat(Person& p, Object* seat) {
    float time = 0.6f;
    il::call(movement(p), "SetSeat", {seat, il::str(""), &time});
}
void sitOn(Person& p, const Bench& b) { useSeat(p, b.seat.object); }
void standUp(Person& p) {
    Object* animation = il::get<Object*>(part(p, "get_Avatar"), "Animation", nullptr);
    if (il::alive(animation) && il::value(il::call(animation, "get_IsSeated"), false)) useSeat(p, nullptr);
}

static bool runAway(Person& p) {
    Object* behaviour = il::get<Object*>(behaviours(p), "FleeBehaviour", nullptr);
    Object* from = nearestPlayer(spot(p.npc.object));
    if (!il::alive(behaviour) || !from) return false;
    il::call(behaviour, "SetEntityToFlee", {il::call(from, "get_NetworkObject")});
    il::call(behaviour, "Enable_Server");
    return true;
}

static bool attack(Person& p) {
    Object* behaviour = il::get<Object*>(behaviours(p), "CombatBehaviour", nullptr);
    Object* who = il::alive(p.target.object) ? p.target.object : p.chosen ? nullptr : nearestPlayer(spot(p.npc.object));
    if (!il::alive(behaviour) || !who) return false;
    il::call(behaviour, "SetTargetAndEnable_Server", {il::call(who, "get_NetworkObject")});
    return true;
}

static void keepWalking(Person& p) {
    Vec3 at = spot(p.npc.object);
    if (flat(at, p.goal) < 1.6f) {
        if (!p.arrived) halt(p);
        p.arrived = true;
        return;
    }
    if (p.arrived || moving(p)) return;
    if (!p.sent || p.stuck++ < 20) goTo(p, p.goal, p.running), p.sent = true;
}

static void keepFollowing(Person& p) {
    Vec3 at = spot(p.npc.object);
    Object* who = il::alive(p.target.object) ? p.target.object : nearestPlayer(at);
    if (!who) return;
    Vec3 to = spot(who);
    float away = flat(at, to);
    p.arrived = away < 3;
    if (away > 3) goTo(p, to, away > 7);
    else if (moving(p)) halt(p);
}

static void walkOff(Person& p) {
    Vec3 at = spot(p.npc.object);
    if (!p.sent) {
        p.sent = true, p.fallen = now;
        p.life.door = doorNear(at, 12, 80);
        if (p.life.door >= 0) p.goal = doors()[p.life.door].at;
    }
    float away = 0;
    nearestPlayer(at, &away);
    if (p.life.door < 0 || now - p.fallen > 90) return away > 30 ? drop(p) : void();
    if (inside(p)) return drop(p);
    if (flat(at, p.goal) < 2) return void(enterDoor(p, doors()[p.life.door]));
    if (!moving(p)) goTo(p, p.goal);
}

void obey(Person& p) {
    if (p.order == Order::Flee && !p.sent) return void(p.sent = runAway(p));
    if (p.order == Order::Fight && !p.sent) return void(p.sent = attack(p) || p.chosen);
    if (reacting(p)) return;
    if (p.order == Order::Walk) keepWalking(p);
    if (p.order == Order::Follow) keepFollowing(p);
    if (p.order == Order::Leave) walkOff(p);
    if (p.order == Order::Wait && !p.sent) halt(p), p.sent = true;
}
}
