#include "guests_core.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace guests {
static constexpr float moodSpeed = 0.35f, doze = 0.69f;
static constexpr int guestsMost[] = {4, 9, 13};

static uint64_t roll(Evening& e) {
    e.luck ^= e.luck << 13, e.luck ^= e.luck >> 7, e.luck ^= e.luck << 17;
    return e.luck;
}
static float dice(Evening& e) { return (float)(roll(e) >> 40) / (float)(1 << 24); }
static float between(Evening& e, float a, float b) { return a + (b - a) * dice(e); }
static float flat(const Guest& a, const Guest& b) { return std::hypot(a.x - b.x, a.z - b.z); }

float lengthOf(Act act) {
    static constexpr float all[] = {0, 1.1f, 1.5f, 0.9f, 1.9f, 1.8f, 1.2f, 1.5f, 2.2f, 2.8f, 1.8f, 1.4f, 0.9f, 1.1f};
    static_assert(std::size(all) == (size_t)Act::Count);
    return all[(int)act];
}

Mood moodOf(const Guest& g) {
    return g.mood < -0.62f ? Mood::Angry : g.mood < -0.28f ? Mood::Annoyed : g.mood < 0.28f ? Mood::Calm : g.mood < 0.68f ? Mood::Pleased : Mood::Thrilled;
}
bool there(const Guest& g) { return g.stage == Stage::Busy || g.stage == Stage::Dozing || g.stage == Stage::Rowing || g.stage == Stage::Fighting; }
static bool about(const Guest& g) { return g.stage != Stage::Leaving && g.stage != Stage::Gone && g.stage != Stage::Down; }

Guest* find(Evening& e, int id) {
    for (auto& g : e.guests)
        if (g.id == id) return &g;
    return nullptr;
}

static int minutesInto(int clock) {
    int m = clock / 100 * 60 + clock % 100;
    return m >= 960 ? m - 960 : m + 480;
}
int eveningOf(int day, int clock) { return clock < 1600 ? day - 1 : day; }

int wantedAt(int clock, Amount amount) {
    static constexpr float at[] = {0, 90, 240, 360, 600, 690, 720, 765, 780}, share[] = {0.3f, 0.45f, 0.7f, 1, 1, 0.6f, 0.4f, 0.4f, 0};
    if (!roulette::openAt(clock)) return 0;
    float m = (float)minutesInto(clock), part = 0;
    for (size_t i = 1; i < std::size(at); i++)
        if (m <= at[i]) {
            part = share[i - 1] + (share[i] - share[i - 1]) * (m - at[i - 1]) / (at[i] - at[i - 1]);
            break;
        }
    return (int)std::lround(part * (float)guestsMost[(int)amount]);
}

static void feel(Guest& g, float by) { g.aim = std::clamp(g.aim + by, -1.f, 1.f); }
static void act(Guest& g, Act what) {
    if (g.act == Act::None || what == Act::Slam || what == Act::ThrowHands || what == Act::Cheer || what == Act::Shove || what == Act::Stagger) g.act = what, g.actTime = 0;
}

static bool speak(Evening& e, const Now& now, int id, Line line, bool pressing = false) {
    if (!now.heard || e.lineLeft > 0 || (!pressing && e.hush > 0) || id == now.talking) return false;
    Guest* g = find(e, id);
    if (g && !pressing && g->quiet > 0) return false;
    auto& all = linesOf(line);
    e.line = {id, slurred(all[roll(e) % all.size()], g ? g->drunk : 0, e.luck), 3.2f};
    e.lineLeft = e.line.seconds + 0.3f, e.hush = between(e, 9, 18), e.counts.lines++;
    if (g) g->quiet = 28;
    return true;
}

static bool taken(const Evening& e, int place) {
    return std::any_of(e.guests.begin(), e.guests.end(), [&](const Guest& g) { return about(g) && g.place == place; });
}
static int freePlace(Evening& e, Post post, int but = -1) {
    std::vector<int> open;
    int slots = 0;
    for (int i = 0; i < placeCount; i++) {
        if (places[i].post != post || (e.lane && yields(i))) continue;
        bool used = taken(e, i);
        slots += used;
        if (!used && i != but) open.push_back(i);
    }
    if (open.empty() || (post == Post::Slots && slots >= 2)) return -1;
    return open[roll(e) % open.size()];
}

static float stayAt(Evening& e, Post post) {
    switch (post) {
    case Post::Wheel: return between(e, 80, 200);
    case Post::Slots: return between(e, 40, 90);
    case Post::Cards: return between(e, 55, 120);
    case Post::Bar: return between(e, 16, 34);
    case Post::Wall: return between(e, 20, 48);
    default: return 1e9f;
    }
}

static void settleIn(Evening& e, Guest& g) {
    const Place& p = places[g.place];
    g.stage = Stage::Busy, g.since = 0, g.x = p.x, g.z = p.z, g.tries = 0, g.crowded = 0;
    g.stay = stayAt(e, p.post), g.next = between(e, 1.5f, 5);
    if (p.post == Post::Wall && g.stuff != Stuff::None && g.high + g.rising < 0.2f && g.habit > 0) g.puffs = 3;
}

static void walkTo(Guest& g, int place) {
    const Place& p = places[place];
    g.trip = std::hypot(p.x - g.x, p.z - g.z) / 1.1f + 2;
    g.place = place, g.stage = Stage::Walking, g.since = 0, g.joint = false, g.puffs = 0, g.act = Act::None;
}

static void refund(Guest& g) {
    for (auto& c : g.slip) g.purse += c.amount, g.staked -= c.amount;
    g.slip.clear(), g.plan.clear();
}

static void goOut(const Now& now, Guest& g) {
    if (!about(g)) return;
    refund(g);
    if (now.away) now.away(g.rich, g.id);
    g.stage = Stage::Leaving, g.since = 0, g.place = -1, g.joint = g.glass = false;
}

static int wheelOf(const Guest& g) { return g.rich ? 1 : 0; }

static void choose(Evening& e, const Now& now, Guest& g, const Wheel& hall) {
    int but = g.place;
    if (g.left <= 0 || g.purse < 10 || g.wantsOut || !now.open) return goOut(now, g);
    if (g.drunk > doze || (g.stuff != Stuff::None && g.high + g.rising < 0.15f && dice(e) < g.habit))
        if (int p = freePlace(e, Post::Wall, but); p >= 0) return walkTo(g, p);
    if (!g.glass && g.drunk < doze && dice(e) < g.thirst)
        if (int p = freePlace(e, Post::Bar, but); p >= 0) return walkTo(g, p);
    float want[] = {hall.live || !now.bodies ? 0.5f : 0.f, 0.2f, 0.2f, 0.f, 0.1f};
    if (but >= 0 && (int)places[but].post < 5) want[(int)places[but].post] *= 0.3f;
    for (int turn = 0; turn < 4; turn++) {
        float all = 0, pick;
        for (float w : want) all += w;
        if (all <= 0) break;
        pick = dice(e) * all;
        int post = 0;
        while (post < 4 && pick >= want[post]) pick -= want[post++];
        if (int p = freePlace(e, (Post)post, but); p >= 0) return walkTo(g, p);
        want[post] = 0;
    }
    if (++g.tries > 3) return goOut(now, g);
    if (but >= 0) g.stay = 20, g.since = 0;
}

static Guest& welcome(Evening& e, bool rich) {
    Guest g;
    g.id = ++e.lastId, g.seed = (unsigned)roll(e), g.rich = rich;
    g.thirst = between(e, 0.15f, 0.8f), g.temper = dice(e);
    float kind = dice(e);
    if (kind < 0.3f) g.stuff = kind < 0.14f ? Stuff::Mellow : kind < 0.22f ? Stuff::Wired : Stuff::Dreamy, g.habit = between(e, 0.4f, 0.95f);
    g.purse = rich ? (int)between(e, 80, 260) * 100 : (int)(20 + 180 * dice(e) * dice(e) + 20 * dice(e)) * 10;
    g.brought = g.purse, g.left = rich ? 1e9f : between(e, 240, 620);
    if (dice(e) < 0.2f) g.drunk = between(e, 0.08f, 0.35f);
    g.sip = between(e, 8, 20), g.quiet = between(e, 4, 20), g.x = 23.5f, g.z = 88.5f;
    e.guests.push_back(std::move(g)), e.counts.arrived++;
    return e.guests.back();
}

static void arrivals(Evening& e, const Now& now, const Wheel& hall, float dt) {
    int in = 0, highs = 0;
    for (auto& g : e.guests)
        if (about(g)) (g.rich ? highs : in)++;
    if (now.highUp && !now.highSeen)
        for (int i = highFirst; i < placeCount && highs < 3; i++)
            if (!taken(e, i)) {
                Guest& g = welcome(e, true);
                g.place = i, highs++, settleIn(e, g);
            }
    int wanted = wantedAt(now.clock, now.amount);
    if (in > wanted + 1) {
        Guest* longest = nullptr;
        for (auto& g : e.guests)
            if (about(g) && !g.rich && (!longest || g.left < longest->left)) longest = &g;
        if (longest && e.arrival <= 0) longest->left = std::min(longest->left, 5.f), longest->stay = std::min(longest->stay, 5.f), e.arrival = between(e, 6, 14);
    }
    if ((e.arrival -= dt) > 0 || in >= wanted) return;
    e.arrival = between(e, 5, 14);
    Guest& g = welcome(e, false);
    choose(e, now, g, hall);
    if (g.stage == Stage::Leaving || g.place < 0) e.guests.pop_back(), e.counts.arrived--;
}

static void body(Guest& g, float dt) {
    float in = std::min(g.belly, 0.02f * dt), up = std::min(g.rising, 0.015f * dt);
    g.belly -= in, g.rising -= up;
    g.drunk = std::clamp(g.drunk + in - 0.0003f * dt, 0.f, 1.f);
    g.high = std::clamp(g.high + up - 0.0011f * dt, 0.f, 1.f);
    float rest = (g.aim > 0 ? 0.0055f : 0.0011f) * (g.stuff == Stuff::Mellow ? 1 + 2 * g.high : 1) * dt;
    g.aim = g.aim > 0 ? std::max(0.f, g.aim - rest) : std::min(0.f, g.aim + rest);
    g.mood += std::clamp(g.aim - g.mood, -moodSpeed * dt, moodSpeed * dt);
    for (float* t : {&g.quiet, &g.outburst, &g.ask, &g.looking}) *t = std::max(0.f, *t - dt);
    if (g.looking <= 0) g.lookAt = 0;
    if (g.act != Act::None && (g.actTime += dt) > lengthOf(g.act)) g.act = Act::None, g.actTime = 0;
}

static void lookThere(Evening& e, const Guest& from, float reach) {
    for (auto& o : e.guests)
        if (o.id != from.id && o.stage == Stage::Busy && o.rich == from.rich && flat(o, from) < reach) o.lookAt = from.id, o.looking = 3.2f;
}

static void won(Evening& e, const Now& now, Guest& g, int staked, int paid) {
    int net = paid - staked;
    g.purse += paid, g.paidOut += paid, g.best = std::max(g.best, net);
    if (net > 0) {
        float joy = 0.16f + 0.75f * std::min(1.f, (float)net / (float)std::max(60, g.brought) * 2);
        feel(g, joy - std::min(0.f, g.aim) * 0.7f);
        bool big = joy > 0.6f;
        if (big || (joy > 0.35f && dice(e) < 0.4f)) act(g, Act::Cheer);
        if (big) lookThere(e, g, 4);
        if (big || dice(e) < 0.25f) speak(e, now, g.id, big ? Line::WonBig : Line::Won);
        return;
    }
    if (!net) return;
    float hurt = (0.085f + 0.95f * (float)-net / (float)std::max(60, g.brought)) * (0.5f + 1.1f * g.temper) * (1 + 0.5f * g.drunk);
    if (g.stuff == Stuff::Mellow) hurt *= 1 - 0.6f * g.high;
    if (g.stuff == Stuff::Wired) hurt *= 1 + 0.5f * g.high;
    feel(g, -std::min(hurt, 0.5f));
    if (g.aim < -0.25f && dice(e) < 0.3f) act(g, Act::ShakeHead);
    if (dice(e) < 0.16f) speak(e, now, g.id, Line::Lost);
}

static void plan(Evening& e, Guest& g, const roulette::Limits& l) {
    using roulette::Kind;
    float bold = 1 + 1.6f * g.drunk + (moodOf(g) <= Mood::Annoyed ? 0.8f : 0) + (g.stuff == Stuff::Wired ? g.high : 0);
    int unit = l.chips[0], times = 1 + (dice(e) < 0.4f) + (dice(e) < g.drunk * 0.7f), room = std::min(g.purse, l.most);
    auto& all = roulette::spots();
    g.plan.clear();
    for (int i = 0; i < times && room >= std::max(unit, l.least); i++) {
        int amount = (int)std::lround((float)g.brought / 26 * bold * between(e, 0.5f, 1.4f) / (float)unit) * unit;
        amount = std::clamp(amount, l.least, room / unit * unit);
        bool wild = dice(e) < 0.18f + 0.55f * g.drunk;
        int spot = -1;
        for (int go = 0; go < 60 && spot < 0; go++) {
            int s = (int)(roll(e) % all.size());
            bool outside = (int)all[(size_t)s].kind >= (int)Kind::Column;
            if (outside != wild) spot = s;
        }
        if (spot < 0 || std::any_of(g.plan.begin(), g.plan.end(), [&](auto& c) { return c.spot == spot; })) continue;
        if (wild) amount = std::max(l.least, amount / 2 / unit * unit);
        g.plan.push_back({spot, amount}), room -= amount;
    }
}

static void playWheel(Evening& e, const Now& now, Guest& g, const Wheel& w) {
    int desk = wheelOf(g);
    if (!w.live || w.phase != Phase::Open) return g.plan.clear();
    if (g.round != w.round) {
        if (g.next > 0 || (w.left > 0 && w.left < 4)) return;
        g.round = w.round, plan(e, g, roulette::limits[desk]);
        g.next = 0.4f;
        return;
    }
    if (g.plan.empty() || g.next > 0) return;
    if (w.left > 0 && w.left < 1.2f) return g.plan.clear();
    roulette::Chip c = g.plan.back();
    g.plan.pop_back(), g.next = 1.4f;
    if (c.amount > g.purse) return;
    if (now.bodies && now.bet && !now.bet(desk, g.id, g.place, c.spot, c.amount)) return void(e.counts.refused++);
    g.purse -= c.amount, g.staked += c.amount, g.slip.push_back(c), e.counts.bets++;
    act(g, Act::Bet);
}

static void settle(Evening& e, const Now& now, Guest& g, const Wheel& w) {
    if (g.slip.empty()) return;
    if (!w.live || w.round != g.round) return refund(g);
    if (w.phase != Phase::Settled || w.number < 0) return;
    int staked = roulette::sum(g.slip), paid = roulette::payOf(g.slip, w.number);
    g.slip.clear();
    g.next = between(e, 2, 6);
    won(e, now, g, staked, paid);
}

static void playSlots(Evening& e, const Now& now, Guest& g) {
    if (g.next > 0) return;
    int bet = std::min(g.purse, g.drunk > 0.5f || g.mood < -0.4f ? 25 : dice(e) < 0.5f ? 5 : 10);
    if (bet < 5) return void(g.stay = 0);
    g.next = between(e, 7, 12), act(g, Act::Pull);
    float luck = dice(e);
    int times = luck < 0.0008f ? 100 : luck < 0.0108f ? 20 : luck < 0.056f ? 6 : luck < 0.226f ? 2 : 0;
    g.purse -= bet, g.staked += bet;
    won(e, now, g, bet, bet * times);
}

static void playCards(Evening& e, const Now& now, Guest& g) {
    if (g.next > 0) return;
    int unit = g.rich ? 100 : 10, bet = std::min(g.purse / unit, std::max(1, (int)((float)g.brought / 24 / (float)unit * (1 + g.drunk)))) * unit;
    if (!bet) return void(g.stay = g.rich ? g.stay : 0);
    g.next = between(e, 14, 23), act(g, Act::Tap);
    float luck = dice(e);
    g.purse -= bet, g.staked += bet;
    won(e, now, g, bet, luck < 0.44f ? bet * 2 : luck < 0.5f ? bet : 0);
}

static void drink(Evening& e, const Now& now, Guest& g, bool atBar) {
    if (g.glass) {
        if (g.sip > 0 || g.act != Act::None) return;
        g.sip = between(e, 11, 20), act(g, Act::Sip);
        g.belly += 0.038f;
        if (--g.sips <= 0) {
            g.glass = false, g.sip = between(e, 20, 60);
            if (!g.rich && dice(e) < g.thirst) g.stay = std::min(g.stay, g.since + 6);
        }
        return;
    }
    if (g.rich && g.sip <= 0 && g.drinks < 4) g.glass = true, g.sips = 5, g.drinks++, g.sip = between(e, 10, 40);
    if (!atBar || g.since < 5 || g.purse < 10) return;
    g.purse -= 10, g.spent += 10, g.glass = true, g.sips = 5, g.drinks++, g.sip = between(e, 2, 5);
    if (dice(e) < 0.35f) speak(e, now, g.id, Line::Order);
}

static void smoke(Evening& e, Guest& g) {
    if (g.puffs <= 0 || g.act != Act::None || g.next > 0) return;
    g.joint = g.stuff == Stuff::Mellow, act(g, g.joint ? Act::Smoke : Act::Sip);
    g.rising += between(e, 0.12f, 0.22f), g.next = between(e, 5, 8);
    if (--g.puffs <= 0) g.stay = std::max(g.stay, g.since + 14);
}

static void idle(Evening& e, const Now& now, Guest& g) {
    if (g.joint && !g.puffs && g.act == Act::None) g.joint = false;
    if (g.quiet > 0 || g.act != Act::None) return;
    float luck = dice(e);
    if (g.high > 0.35f && luck < 0.02f) {
        if (g.stuff != Stuff::Wired) act(g, Act::Giggle);
        speak(e, now, g.id, g.stuff == Stuff::Mellow ? Line::Mellow : g.stuff == Stuff::Wired ? Line::Wired : Line::Dreamy);
    } else if (g.drunk > 0.5f && luck < 0.012f) speak(e, now, g.id, Line::Drunk);
}

static bool startRow(Evening& e, const Now& now, Guest& g) {
    if (!now.bodies || g.rich || e.row.turn != Turn::Over || e.row.a) return false;
    Guest* other = nullptr;
    for (auto& o : e.guests)
        if (o.id != g.id && !o.rich && o.stage == Stage::Busy && o.id != now.talking && o.slip.empty() && flat(o, g) < 2.4f && (!other || flat(o, g) < flat(*other, g))) other = &o;
    if (!other || dice(e) > 0.3f + 0.4f * g.drunk) return false;
    e.row = {g.id, other->id, Turn::Words, 0, 0, 0, 1 + (int)(roll(e) % 3) / 2}, e.counts.rows++;
    for (Guest* p : {&g, other}) p->stage = Stage::Rowing, p->act = Act::None, p->looking = 30, p->plan.clear();
    g.lookAt = other->id, other->lookAt = g.id;
    lookThere(e, g, 6);
    g.lookAt = other->id, other->lookAt = g.id;
    if (e.guard.here) e.guard.target = g.id, e.guard.time = 0, e.guard.close = false;
    return true;
}

static void temper(Evening& e, const Now& now, Guest& g, const Wheel& hall) {
    if (moodOf(g) != Mood::Angry || g.outburst > 0 || !g.slip.empty() || g.id == now.talking) return;
    Post post = places[g.place].post;
    g.outburst = between(e, 14, 26);
    if (startRow(e, now, g)) return;
    act(g, post != Post::Wall && dice(e) < 0.55f ? Act::Slam : Act::ThrowHands);
    if (g.rich) return void(speak(e, now, g.id, Line::Lost));
    if (dice(e) < 0.3f + 0.3f * g.temper) {
        speak(e, now, g.id, Line::Storm, true);
        g.wantsOut = true, g.stay = 2.2f, g.since = 0, e.counts.stormed++;
        return;
    }
    speak(e, now, g.id, Line::Angry, dice(e) < 0.5f);
    if (dice(e) < 0.3f && g.id != now.talking) choose(e, now, g, hall);
}

static bool inTheWay(const Now& now, Guest& g, float dt) {
    if (!now.bodies || g.rich || g.id == now.talking) return g.crowded = 0, false;
    float away = std::hypot(now.x - g.x, now.z - g.z);
    bool looks = now.facing == g.id, lane = yields(g.place) && inLane(now.x, now.z) && away < 2.2f;
    float most = lane ? (looks ? 2.4f : 0.5f) : away < 0.95f ? (looks ? 7.f : 0.6f) : 0;
    g.crowded = most > 0 ? g.crowded + dt : 0;
    return most > 0 && g.crowded > most;
}

static void sleepy(Evening& e, const Now& now, Guest& g) {
    if (g.since < 25 || g.id == now.talking) return;
    if (e.guard.here && !e.guard.target && e.row.turn == Turn::Over) e.guard.target = g.id, e.guard.time = 0, e.guard.close = false;
    if (e.guard.here && now.bodies && g.since < 90) return;
    e.counts.sent++, goOut(now, g);
}

static void busy(Evening& e, const Now& now, Guest& g, const Wheel* wheels, float dt) {
    const Place& p = places[g.place];
    g.since += dt, g.left -= dt, g.next -= dt, g.sip -= dt;
    if (g.id == now.talking) return;
    if (inTheWay(now, g, dt)) return choose(e, now, g, wheels[0]);
    const Wheel& w = wheels[wheelOf(g)];
    if (p.post == Post::Wheel || (p.post == Post::High && g.place < highFirst + highWheel)) playWheel(e, now, g, w);
    else if (p.post == Post::Slots) playSlots(e, now, g);
    else if (p.post == Post::Cards || p.post == Post::High) playCards(e, now, g);
    else if (p.post == Post::Wall) smoke(e, g);
    drink(e, now, g, p.post == Post::Bar);
    idle(e, now, g);
    if (p.lean && g.drunk > doze && !g.puffs && g.since > 6) {
        g.stage = Stage::Dozing, g.since = 0, g.glass = false, g.act = Act::None;
        return;
    }
    temper(e, now, g, wheels[0]);
    if (g.stage != Stage::Busy || g.rich) return;
    bool idleTable = p.post == Post::Wheel && !w.live && g.since > 12, done = g.since > g.stay || g.purse < 10 || g.left <= 0 || idleTable || (g.drunk > doze && !p.lean);
    if (done && g.slip.empty() && (g.act == Act::None || g.since > g.stay + 5)) choose(e, now, g, wheels[0]);
}

static void walking(Evening& e, const Now& now, Guest& g, const Wheel& hall, float dt) {
    g.since += dt, g.left -= dt;
    if (!now.bodies && g.since > g.trip) return settleIn(e, g);
    if (!now.bodies || g.since < g.trip * 3 + 25) return;
    if (++g.tries > 2) return goOut(now, g);
    int tries = g.tries;
    choose(e, now, g, hall);
    g.tries = tries;
}

void arrived(Evening& e, int id) {
    Guest* g = find(e, id);
    if (g && g->stage == Stage::Walking && g->place >= 0) settleIn(e, *g);
}

static void part(Evening& e, const Now& now, bool fought) {
    Guest *a = find(e, e.row.a), *b = find(e, e.row.b);
    for (Guest* g : {a, b})
        if (g && about(*g)) {
            if (fought) walkTo(*g, g->place);
            g->stage = fought ? Stage::Walking : Stage::Busy, g->since = 0, g->stay = between(e, 10, 25), g->looking = 0, g->outburst = 40;
            feel(*g, 0.3f);
        }
    if (a && about(*a) && (fought || e.guard.close || dice(e) < 0.4f)) a->thrown = true, goOut(now, *a);
    e.row = {}, e.guard.target = 0;
}

static void quarrel(Evening& e, const Now& now, float dt) {
    Row& r = e.row;
    if (!r.a) return;
    Guest *a = find(e, r.a), *b = find(e, r.b);
    if (!a || !b || !about(*a) || !about(*b) || !now.bodies) return part(e, now, false);
    r.time += dt, r.words -= dt;
    bool guarded = e.guard.here && e.guard.close;
    if (r.turn == Turn::Words) {
        if (guarded && speak(e, now, guardId, Line::Guard, true)) return part(e, now, false);
        if (r.words > 0) return;
        r.words = 3.7f;
        if (r.said < r.until) {
            Guest& who = r.said % 2 ? *b : *a;
            speak(e, now, who.id, r.said % 2 ? Line::RowBack : Line::RowFirst, true), act(who, Act::Point), r.said++;
            return;
        }
        float heat = 0.22f + 0.45f * std::max(a->drunk, b->drunk) + 0.15f * a->temper;
        if (dice(e) > heat) return part(e, now, false);
        r.turn = Turn::Shoved, r.time = 0, e.counts.shoves++;
        act(*a, Act::Shove), act(*b, Act::Stagger);
        speak(e, now, a->id, Line::Shoved, true);
        return;
    }
    if (r.turn == Turn::Shoved) {
        if (r.time < 2.4f) return;
        float heat = 0.35f + 0.5f * b->drunk + 0.2f * b->temper;
        if (!now.canFight || dice(e) > heat) return part(e, now, false);
        r.turn = Turn::Fight, r.time = 0, a->stage = b->stage = Stage::Fighting, e.counts.fights++;
        lookThere(e, *a, 9);
        return;
    }
    if ((guarded && r.time > 2.5f) || r.time > 8) {
        if (e.guard.here) speak(e, now, guardId, Line::GuardFight, true);
        part(e, now, true);
    }
}

static void guard(Evening& e, const Now& now, float dt) {
    Guard& g = e.guard;
    if (!g.here || !now.bodies) {
        g.target = 0, g.close = false;
        return;
    }
    if (!g.target) return void(g.close = false);
    g.time += dt;
    Guest* t = find(e, g.target);
    if (!t || !about(*t) || g.time > 40) return void(g.target = 0);
    if (!g.close || t->stage != Stage::Dozing) return;
    if (!speak(e, now, guardId, Line::GuardDoze, true) && now.heard && g.time < 30) return;
    e.counts.sent++, goOut(now, *t), g.target = 0;
}

static const Wheel& spinOwn(Evening& e, float dt) {
    Wheel& w = e.own;
    if (!w.live) w = {true, Phase::Open, -1, -1, 20};
    if ((w.left -= dt) > 0) return w;
    if (w.phase == Phase::Open) w.phase = Phase::Spinning, w.left = 8;
    else if (w.phase == Phase::Spinning) w.phase = Phase::Settled, w.number = (int)(roll(e) % roulette::pockets), w.left = 4;
    else w.phase = Phase::Open, w.round--, w.number = -1, w.left = 20;
    return w;
}

void step(Evening& e, const Now& now, float dt) {
    if (!now.open) return finish(e, now);
    dt = std::clamp(dt, 0.f, 0.5f);
    e.on = true, e.clock += dt, e.hush = std::max(0.f, e.hush - dt), e.lineLeft = std::max(0.f, e.lineLeft - dt);
    e.lane = now.bodies && inLane(now.x, now.z);
    Wheel wheels[2]{now.wheel[0], now.wheel[1]};
    if (!now.bodies) wheels[0] = spinOwn(e, dt);
    if (now.clock >= 445 && now.clock < 500)
        for (auto& g : e.guests)
            if (about(g) && !g.rich && g.stage != Stage::Leaving && g.left > 0) g.left = std::min(g.left, 4.f), g.stay = std::min(g.stay, g.since + 4);
    e.guests.reserve(24);
    arrivals(e, now, wheels[0], dt);
    for (auto& g : e.guests) {
        body(g, dt);
        settle(e, now, g, wheels[wheelOf(g)]);
        if (g.stage == Stage::Walking) walking(e, now, g, wheels[0], dt);
        else if (g.stage == Stage::Busy) busy(e, now, g, wheels, dt);
        else if (g.stage == Stage::Dozing) g.since += dt, sleepy(e, now, g);
        else if (g.stage == Stage::Leaving && (g.since += dt) > 3) g.stage = Stage::Gone;
    }
    if (!now.highUp && !now.highSeen)
        for (auto& g : e.guests)
            if (g.rich) refund(g), g.stage = Stage::Gone;
    quarrel(e, now, dt);
    guard(e, now, dt);
    std::erase_if(e.guests, [](const Guest& g) { return g.stage == Stage::Gone || g.stage == Stage::Down; });
}

void begin(Evening& e, int day, uint64_t seed, const Now& now) {
    e = {};
    e.day = day, e.luck = seed * 0x9E3779B97F4A7C15ull | 1;
    for (int i = 0; i < 8; i++) roll(e);
    Now before = now;
    before.bodies = before.heard = before.highUp = before.highSeen = false, before.talking = before.facing = 0;
    int into = std::min(minutesInto(now.clock), 420);
    for (int m = minutesInto(now.clock) - into; into > 0; into--, m++) {
        int day2 = (m + 960) % 1440;
        before.clock = day2 / 60 * 100 + day2 % 60;
        for (int i = 0; i < 4; i++) step(e, before, 0.25f);
    }
    for (auto& g : e.guests)
        if (g.stage == Stage::Walking) settleIn(e, g);
    e.counts = {}, e.line = {};
}

void finish(Evening& e, const Now& now) {
    for (auto& g : e.guests) goOut(now, g);
    e.guests.clear(), e.row = {}, e.guard.target = 0, e.guard.close = false, e.own = {}, e.on = false, e.line = {}, e.lineLeft = 0, e.arrival = 0;
}

void lost(Evening& e, int id, bool down) {
    Guest* g = find(e, id);
    if (!g) return;
    refund(*g), g->stage = down ? Stage::Down : Stage::Gone;
    if (down) violence(e);
}

void violence(Evening& e) {
    for (auto& g : e.guests)
        if (about(g) && !g.rich) refund(g), g.scared = true, g.stage = Stage::Leaving, g.since = 0, g.place = -1, g.glass = g.joint = false;
    e.row = {}, e.guard.target = 0, e.arrival = 150;
}

void makeWay(Evening& e, int id) {
    Guest* g = find(e, id);
    if (g && !g->rich && g->stage == Stage::Busy) g->stay = 0;
}

void playerWon(Evening& e, bool won, float x, float z) {
    e.streak = won ? e.streak + 1 : 0;
    if (e.streak < 3) return;
    for (auto& g : e.guests) {
        if (g.stage != Stage::Busy || g.mood > -0.2f || g.ask > 0 || e.lineLeft > 0 || std::hypot(g.x - x, g.z - z) > 4) continue;
        auto& all = linesOf(Line::Luck);
        e.line = {g.id, slurred(all[roll(e) % all.size()], g.drunk, e.luck), 3.4f};
        e.lineLeft = 3.7f, e.hush = 14, e.counts.lines++;
        g.ask = 120, g.quiet = 28, g.lookAt = playerId, g.looking = 4, act(g, Act::Point);
        return;
    }
}

bool thirsty(const Guest& g) { return !g.treated && g.drunk < doze && !g.glass; }
bool buys(const Evening& e, const Guest& g) { return e.sold < mostSold && g.stuff != Stuff::None && g.high + g.rising < 0.5f && !g.told && g.purse >= 50; }
bool generous(const Evening& e, const Guest& g) { return g.drunk > 0.4f && g.best >= 100 && g.purse > g.brought && g.mood > 0.1f && !g.given && e.tips < mostTips; }

static std::string reply(Evening& e, const Guest& g, Line line) {
    auto& all = linesOf(line);
    return slurred(all[roll(e) % all.size()], g.drunk, e.luck);
}
std::string treat(Evening& e, int id) {
    Guest* g = find(e, id);
    if (!g || !thirsty(*g)) return {};
    g->treated = true, g->glass = true, g->sips = 5, g->drinks++, g->sip = 3;
    feel(*g, 0.35f);
    return reply(e, *g, Line::Thanks);
}
std::string tipped(Evening& e, int id) {
    Guest* g = find(e, id);
    if (!g || g->tipped) return {};
    g->tipped = true, g->purse += tipSize, g->brought += tipSize;
    feel(*g, 0.3f);
    return reply(e, *g, Line::ThanksTip);
}
std::string sold(Evening& e, int id, int price) {
    Guest* g = find(e, id);
    if (!g || price <= 0) return {};
    price = std::min(price, g->purse);
    g->purse -= price, g->spent += price, g->told = true, g->rising += 0.3f, e.sold++;
    feel(*g, 0.25f);
    return reply(e, *g, Line::Bought);
}
int thank(Evening& e, int id) {
    Guest* g = find(e, id);
    if (!g || !generous(e, *g)) return 0;
    int gift = std::clamp(g->best / 5 / 10 * 10, 20, std::min(60, mostTips - e.tips));
    if (gift > g->purse) return 0;
    g->purse -= gift, g->given = gift, e.tips += gift;
    return gift;
}
std::string greeting(Evening& e, const Guest& g) {
    Mood m = moodOf(g);
    if (m <= Mood::Annoyed) return reply(e, g, Line::HelloCross);
    if (g.drunk > 0.5f) return reply(e, g, Line::HelloDrunk);
    if (g.high > 0.35f) return reply(e, g, g.stuff == Stuff::Mellow ? Line::HelloMellow : g.stuff == Stuff::Wired ? Line::HelloWired : Line::HelloDreamy);
    if (g.rich) return reply(e, g, Line::HelloRich);
    return reply(e, g, m >= Mood::Pleased ? Line::HelloHappy : Line::Hello);
}
}
