#include "gangs.hpp"
#include "il2cpp.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

namespace gangs {
struct Member {
    npcs::Id id = 0;
    bool out = false, gone = false, armed = false;
    float asked = 0;
};
struct Group {
    uint64_t id = 0;
    int gang = 0, street = -1, incident = 0, strength = 1, price = 0;
    Fight fight;
    Vec3 to, last;
    std::vector<Member> people;
    float age = 0, walked = 0;
    bool done = false, reported = false;
};

static constexpr int mostPeople = 8, mostRaiders = 6;
static constexpr float seeFrom = 70, forgetAt = 105, raidLasts = 900;
static std::vector<std::unique_ptr<Group>> groups;
static std::map<int, float> resting;
static std::vector<std::pair<int, int>> asked;
static uint64_t lastGroup;
static bool allowed;
static float clockNow;

static Group* find(uint64_t id) {
    for (auto& g : groups)
        if (g->id == id && !g->done) return g.get();
    return nullptr;
}
static int standingIn(const Group& g) { return (int)std::count_if(g.people.begin(), g.people.end(), [](const Member& m) { return !m.out && !m.gone; }); }
static int downIn(const Group& g) { return (int)std::count_if(g.people.begin(), g.people.end(), [](const Member& m) { return m.out; }); }
static int peopleNow() {
    int sum = 0;
    for (auto& g : groups) sum += standingIn(*g);
    return sum;
}
int peopleOut() { return peopleNow(); }
static Vec3 vec(Point p) { return {p.x, p.y, p.z}; }

static void watch(uint64_t group, npcs::Id id) {
    npcs::whenOver(id, [group, id](npcs::End how) {
        Group* g = find(group);
        if (!g) return;
        for (auto& m : g->people)
            if (m.id == id) (how == npcs::End::Removed ? m.gone : m.out) = true;
    });
}

static Group* gather(int gang, Vec3 at, int count, int strength, bool masked = false) {
    if (!allowed || !npcs::ready()) return nullptr;
    count = std::min(count, mostPeople - peopleNow());
    if (count < 1) return nullptr;
    auto g = std::make_unique<Group>();
    g->id = ++lastGroup, g->gang = gang, g->strength = strength, g->last = at, g->to = at;
    for (int i = 0; i < count; i++) {
        npcs::Spec s;
        float turn = i * 6.2832f / count;
        s.place = {at.x + std::cos(turn) * 1.1f, at.y, at.z + std::sin(turn) * 1.1f}, s.yaw = 270 - turn * 57.2958f;
        s.look = npcs::Look((int)(masked ? npcs::Look::Masked1 : npcs::Look::Crew1) + gang), s.health = 100;
        if (npcs::Id id = npcs::spawn(s)) g->people.push_back({.id = id});
    }
    if (g->people.empty()) return nullptr;
    groups.push_back(std::move(g));
    for (auto& m : groups.back()->people) watch(groups.back()->id, m.id);
    return groups.back().get();
}

static void sendOff(Group& g) {
    for (auto& m : g.people)
        if (!m.out && !m.gone) npcs::leave(m.id);
    g.done = true;
}
static void take(Group& g) {
    g.done = true;
    for (auto& m : g.people)
        if (!m.out && !m.gone) npcs::remove(m.id);
}

static void offerPeace(Group& g, const Board& b) {
    g.price = priceOfPeace(b, g.gang);
    std::string pay = "Here is $" + std::to_string(g.price) + ". Leave me alone.";
    for (auto& m : g.people) npcs::talk(m.id, crewList[g.gang].warn, {{pay, [gang = g.gang, price = g.price] { asked.push_back({gang, price}); }}, {"I was just leaving.", {}}});
}

static Vec3 bestSpot(int street, float& away) {
    Vec3 best = vec(streets[street].spots[0]);
    away = -1;
    for (auto& p : streets[street].spots)
        if (float d = distanceTo(vec(p)); d > away && d < 1e8f) away = d, best = vec(p);
    return best;
}
static float distanceToStreet(int street) {
    float least = 1e9f;
    for (auto& p : streets[street].spots) least = std::min(least, distanceTo(vec(p)));
    return least;
}
static bool taken(int street) {
    return std::any_of(groups.begin(), groups.end(), [&](auto& g) { return !g->done && g->street == street; });
}

static bool join(Incident& i) {
    for (auto& g : groups) {
        if (i.kind != Kind::Takeover || g->done || g->street != i.street || g->incident || g->gang != i.gang || g->fight.stage == Stage::Fighting || standingIn(*g) < 2) continue;
        g->incident = i.id, i.busy = true;
        g->fight = {}, g->fight.scene = Scene::Robbers;
        for (auto& m : g->people) npcs::silence(m.id);
        return true;
    }
    return false;
}

static void startIncidents(Board& b, const World& w) {
    for (auto& i : b.incidents) {
        if (!i.busy && join(i)) continue;
        if (i.busy || taken(i.street) || distanceToStreet(i.street) > seeFrom) continue;
        float away = 0;
        Vec3 at = bestSpot(i.street, away);
        if (away < 18) continue;
        Vec3 from = at;
        bool walk = !unseen(at);
        if (walk && !unseenNear(at, 20, 60, from)) continue;
        Group* g = gather(i.gang, from, i.people, w.rank >= 5 ? 2 : w.rank >= 3 ? 1 : 0);
        if (!g) continue;
        g->street = i.street, g->incident = i.id, i.busy = true;
        if (walk)
            for (auto& m : g->people) npcs::walk(m.id, at, true);
        g->fight.scene = i.kind == Kind::Challenge ? Scene::Challenge : Scene::Robbers;
        logf("gangs: %d people for incident %d at %s", (int)g->people.size(), i.id, streets[i.street].name);
    }
}

static void startCorner(const Board& b, const World& w) {
    for (auto& g : groups)
        if (!g->done && g->street >= 0) return;
    int best = -1;
    float least = seeFrom;
    for (int s = 0; s < (int)streets.size(); s++) {
        if (ownerOf(b, s) < 1 || !w.open[streets[s].region] || taken(s) || resting[s] > clockNow) continue;
        if (float d = distanceToStreet(s); d < least) least = d, best = s;
    }
    if (best < 0) return;
    float away = 0;
    Vec3 at = bestSpot(best, away);
    int gang = ownerOf(b, best) - 1;
    if (away < 25 || !unseen(at)) return;
    Group* g = gather(gang, at, b.gangs[gang].heat > 50 ? 3 : 2, w.rank >= 4 && b.gangs[gang].heat > 60 ? 1 : 0);
    if (!g) return void(resting[best] = clockNow + 20);
    g->street = best;
    if (!peaceful(b, gang)) offerPeace(*g, b);
}

static void sayOne(Group& g, const char* line) {
    for (auto& m : g.people)
        if (!m.out && !m.gone) return void(npcs::say(m.id, line, 4));
}

static void goAt(Group& g) {
    for (auto& m : g.people) {
        if (m.out || m.gone || clockNow - m.asked < 3) continue;
        const Soul* who = nullptr;
        if (Object* body = npcs::object(m.id); !body || fighting(body)) continue;
        distanceTo(npcs::placeOf(m.id), &who);
        if (!who) continue;
        m.asked = clockNow;
        npcs::silence(m.id);
        npcs::fight(m.id, who->player);
    }
}

static void prepare(Group& g) {
    bool raid = g.fight.scene == Scene::Raid;
    for (size_t i = 0; i < g.people.size(); i++) {
        Member& m = g.people[i];
        if (Object* body = m.armed || m.out || m.gone ? nullptr : npcs::object(m.id)) arm(body, raid && g.strength == 2 && i == 0 ? 3 : g.strength), m.armed = true;
    }
}

static Eye look(Group& g, const World& w) {
    Eye e;
    e.busy = !w.free || !w.awake;
    int alive = 0;
    for (auto& m : g.people) {
        if (m.gone) continue;
        e.total++;
        if (m.out) continue;
        alive++;
        Vec3 at = npcs::placeOf(m.id);
        if (alive == 1) g.last = at;
        e.closest = std::min(e.closest, distanceTo(at));
        if (Object* body = npcs::object(m.id)) e.hurt |= fighting(body);
    }
    e.standing = alive;
    if (alive < e.total) e.hurt |= distanceTo(g.last) < 40;
    for (auto& s : souls()) e.down |= s.down && std::hypot(s.at.x - g.last.x, s.at.z - g.last.z) < 40;
    e.down &= e.closest > 40;
    return e;
}

static void finish(Group& g, Board& b, Result r) {
    if (g.street >= 0) {
        Loss back = settle(b, g.gang, g.street, g.incident, r, downIn(g));
        giveBack(back);
        resting[g.street] = clockNow + 600;
        logf("gangs: fight at %s over, %s, %d down", streets[g.street].name, r == Result::Won ? "won" : r == Result::Lost ? "lost" : "left", downIn(g));
    }
    sendOff(g);
}

static void begin(Group& g, Board& b) {
    const Crew& c = crewList[g.gang];
    sayOne(g, g.fight.scene == Scene::Challenge ? c.raid : c.angry);
    if (g.fight.scene == Scene::Corner) provoke(b, g.gang, 10);
    const Soul* culprit = nullptr;
    distanceTo(g.last, &culprit);
    if (!g.reported) crime::report({crime::Kind::GangFight, g.last, 1, 12, false, culprit ? culprit->who : 0});
    g.reported = true;
}

static void approach(Group& g, const Eye& e) {
    if (g.fight.scene != Scene::Challenge || g.fight.stage != Stage::Standing || e.closest < meetAt || clockNow - g.walked < 5) return;
    const Soul* who = nullptr;
    distanceTo(g.last, &who);
    if (!who) return;
    g.walked = clockNow;
    for (auto& m : g.people)
        if (!m.out && !m.gone) npcs::walk(m.id, who->at);
}

static bool grabbing(Board& b, const Group& g) {
    Incident* i = incidentOf(b, g.incident);
    return i && i->kind == Kind::Takeover;
}

static void street(Group& g, Board& b, const World& w, float dt) {
    Eye e = look(g, w);
    bool started = g.fight.stage == Stage::Fighting;
    if (!e.total || (!started && (e.closest > forgetAt || (g.incident && !incidentOf(b, g.incident))))) {
        if (Incident* i = incidentOf(b, g.incident)) i->busy = false;
        return take(g);
    }
    if (peaceful(b, g.gang) && !g.incident && !started && !e.hurt) return;
    approach(g, e);
    switch (step(g.fight, e, b.gangs[g.gang].heat, dt)) {
        case Act::Warn: sayOne(g, g.fight.scene == Scene::Robbers ? (grabbing(b, g) ? crewList[g.gang].angry : crewList[g.gang].thief) : g.fight.scene == Scene::Challenge ? crewList[g.gang].raid : crewList[g.gang].warn); break;
        case Act::Angry: sayOne(g, "Go on. Nothing for you here."); break;
        case Act::Attack: begin(g, b); break;
        case Act::Won: return finish(g, b, Result::Won);
        case Act::Lost: return finish(g, b, Result::Lost);
        case Act::Left: return finish(g, b, Result::Left);
        default: break;
    }
    if (g.fight.stage == Stage::Fighting) goAt(g);
}

static void raid(Group& g, const World& w) {
    if (!standingIn(g) || g.age > raidLasts) return sendOff(g);
    if (!w.awake) return;
    float close = 1e9f;
    for (auto& m : g.people)
        if (!m.out && !m.gone) close = std::min(close, distanceTo(npcs::placeOf(m.id)));
    if (close < 18) return goAt(g);
    if (clockNow - g.walked < 6) return;
    g.walked = clockNow;
    for (auto& m : g.people) {
        Object* body = m.out || m.gone ? nullptr : npcs::object(m.id);
        Vec3 at = npcs::placeOf(m.id);
        if (body && !fighting(body) && std::hypot(at.x - g.to.x, at.z - g.to.z) > 3) npcs::walk(m.id, g.to, true);
    }
}

void peopleTick(const Frame& f, Board& b, const World& w) {
    static float wait;
    clockNow = f.seconds;
    allowed = ready(w) && f.host;
    if (!allowed) {
        for (auto& i : b.incidents) i.busy = false;
        return clearPeople();
    }
    if ((wait += f.dt) < 0.25f) return;
    float dt = std::min(std::exchange(wait, 0.f), 0.5f);
    for (size_t i = 0; i < groups.size(); i++) {
        Group& g = *groups[i];
        if (g.done) continue;
        g.age += dt;
        prepare(g);
        if (g.street < 0) raid(g, w);
        else street(g, b, w, dt);
    }
    std::erase_if(groups, [](auto& g) { return g->done; });
    if (!w.free || !w.awake || defence::raided()) return;
    startIncidents(b, w);
    startCorner(b, w);
}

void hush(int gang) {
    for (auto& g : groups)
        if (!g->done && g->gang == gang)
            for (auto& m : g->people) npcs::silence(m.id);
}

void clearPeople() {
    resting.clear(), asked.clear();
    if (groups.empty()) return;
    auto gone = std::move(groups);
    groups.clear();
    for (auto& g : gone)
        if (!g->done) take(*g);
}

Battle battleNow() {
    for (auto& g : groups)
        if (!g->done && g->street >= 0 && g->fight.stage == Stage::Fighting) return {true, g->gang, g->street, standingIn(*g), standingIn(*g) + downIn(*g)};
    return {};
}

std::vector<std::pair<int, int>> peaceAsked() { return std::exchange(asked, {}); }

uint64_t attack(const Attack& what) {
    int gang = rand() % crews, people = std::clamp(what.people, 1, mostRaiders);
    Group* g = gather(gang, what.from, people, std::clamp(what.strength, 0, 3), true);
    if (!g) return logf("gangs: no people for an attack right now"), 0;
    g->fight.scene = Scene::Raid, g->to = what.to;
    logf("gangs: attack %llu with %d of %s", (unsigned long long)g->id, (int)g->people.size(), crewList[gang].name);
    return g->id;
}
int alive(uint64_t id) {
    Group* g = find(id);
    return g ? standingIn(*g) : 0;
}
bool member(uint64_t id, Object* npc) {
    Group* g = find(id);
    return g && npc && std::any_of(g->people.begin(), g->people.end(), [&](const Member& m) { return !m.out && !m.gone && npcs::object(m.id) == npc; });
}
void callOff(uint64_t id) {
    if (Group* g = find(id)) sendOff(*g);
}
}
