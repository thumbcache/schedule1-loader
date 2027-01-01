#include "game.hpp"
#include "il2cpp.hpp"
#include "moves.hpp"
#include "toll_game.hpp"
#include <deque>
#include <random>

namespace toll::wake {
static std::deque<V> trail;
static float since;

static bool outdoors(V feet) { return !camera::ray(feet + V{0, 1.2f, 0}, {0, 1, 0}, 60, camera::SolidView).any; }
static bool standable(V feet) { return camera::ray(feet + V{0, 0.6f, 0}, {0, -1, 0}, 1.1f, camera::SolidBody).any && camera::roomFor(feet + V{0, 0.45f, 0}, feet + V{0, 1.5f, 0}, 0.3f); }
static bool inOwnPlace(Object* player) {
    Object* place = il::call(player, "get_CurrentProperty");
    return il::alive(place) && il::get<bool>(place, "<IsOwned>k__BackingField", false);
}

void remember(const Frame& f) {
    if ((since += f.dt) < 2.5f || f.paused || !moves::free() || !il::get<bool>(f.player, "<IsGrounded>k__BackingField", false)) return;
    since = 0;
    V feet = moves::feetNow();
    if (!trail.empty() && use::length(trail.back() - feet) < 5) return;
    if (il::alive(il::call(f.player, "get_CurrentProperty")) || il::alive(il::call(f.player, "get_CurrentBusiness")) || !outdoors(feet)) return;
    trail.push_back(feet);
    if (trail.size() > 24) trail.pop_front();
}

static bool home(V& out) {
    Object* point = nullptr;
    Object* found = il::callStatic(il::cls("ScheduleOne.PlayerScripts", "PlayerManager"), "TryGetPropertyRespawnPoint", {&point});
    if (!il::value(found, false) || !il::alive(point)) return false;
    return out = camera::vec(point, "get_position"), true;
}

static void move(const Frame& f) {
    if (inOwnPlace(f.player)) return logf("toll: woke up at home");
    V feet = moves::feetNow();
    std::vector<V> spots;
    for (V spot : trail)
        if (float away = use::length(spot - feet); away > 6 && away < 70 && standable(spot)) spots.push_back(spot);
    static std::mt19937 dice{std::random_device{}()};
    V to;
    if (!spots.empty()) to = spots[dice() % spots.size()] + V{0, 0.1f, 0};
    else if (outdoors(feet) && standable(feet)) return logf("toll: woke up on the spot");
    else if (!home(to)) return logf("toll: no better place to wake up");
    game::teleport({to.x, to.y, to.z});
    logf("toll: woke up %s", spots.empty() ? "at an owned property" : "a little further on");
}

void rouse(const Frame& f, bool alone) {
    Object* time = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    int then = f.host && alone && time ? wakeTime(il::value(il::call(time, "get_CurrentTime"), -1), 4) : -1;
    bool ok = false;
    if (then >= 0) il::call(time, "SkipToTimeAndSync", {&then}, nullptr, &ok);
    logf("toll: the clock %s", ok ? "moved on" : "stays");
    move(f);
}

void forget() { trail.clear(), since = 0; }
}
