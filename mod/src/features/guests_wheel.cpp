#include "gangs.hpp"
#include "guests.hpp"
#include "roulette.hpp"
#include <cmath>

namespace guests {
static std::vector<roulette::GuestPlace> stands[2];
static int seenRound[2] = {-1, -1};
static float before = -1;

static Wheel wheelAt(int desk) {
    Wheel w;
    if (!roulette::guestPlaces(desk, stands[desk])) return w;
    roulette::GuestRound r = roulette::guestRound(desk);
    w.live = true, w.round = r.round, w.number = r.number, w.left = r.left;
    w.phase = r.phase == roulette::Phase::Open ? Phase::Open : r.phase == roulette::Phase::Spinning ? Phase::Spinning : r.phase == roulette::Phase::Settled ? Phase::Settled : Phase::Closed;
    return w;
}

void wheelNow(Now& now) {
    for (int i = 0; i < 2; i++) now.wheel[i] = wheelAt(i);
    now.bet = [](int desk, int guest, int place, int spot, int amount) {
        if (!roulette::guestTakes(spot)) return false;
        Vec3 from;
        float yaw = 0;
        wheelPlace(place, from, yaw);
        return roulette::guestBet(desk, guest, spot, amount, &from);
    };
    now.away = [](int desk, int guest) { roulette::guestAway(desk, guest); };
}

void wheelPlace(int place, Vec3& at, float& yaw) {
    const Place& p = places[place];
    at = {p.x, floorHigh, p.z}, yaw = p.yaw;
    bool high = p.post == Post::High;
    size_t i = (size_t)(high ? place - highFirst : place);
    if ((p.post != Post::Wheel && !high) || i >= stands[high].size()) return;
    at.x = stands[high][i].at.x, at.z = stands[high][i].at.z, yaw = stands[high][i].yaw;
}

void wheelWatch(Evening& e, const Frame&, Vec3 me) {
    roulette::GuestRound r = roulette::guestRound(0);
    if (std::hypot(me.x - 23.15f, me.z - 94) > 3.5f) return void(before = -1);
    if (r.phase == roulette::Phase::Open) return void(before = gangs::cashNow());
    if (r.phase != roulette::Phase::Settled || r.round == seenRound[0]) return;
    static float wait;
    if (before < 0 || (wait += 0.1f) < 1.2f) return;
    float after = gangs::cashNow();
    seenRound[0] = r.round, wait = 0;
    if (std::fabs(after - before) > 1) playerWon(e, after > before, me.x, me.z);
    before = -1;
}
void wheelLeave(const Evening& e) {
    for (auto& g : e.guests) roulette::guestAway(g.rich, g.id);
}
void wheelReset() { seenRound[0] = seenRound[1] = -1, before = -1; }
}
