#include "fights.hpp"
#include "brawl.hpp"
#include "npcs.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace fights {
struct Person {
    npcs::Id id = 0;
    il::Held body;
    Vec3 post;
    float yaw = 0, waited = 0;
    bool placed = false, down = false, killed = false, gone = false, changed = false;
};
static constexpr int watchers = 8;
static constexpr float usualPunch = 22, spots[watchers] = {8, 42, 75, 108, 142, 222, 256, 318};
static constexpr const char* cheers[] = {"Come on!", "Hit him! Or her!", "My rent is on this!", "Hands up!", "That had to hurt!", "Finish it!"};
static constexpr const char* gasps[] = {"Oh!", "Did you see that?", "I can't look.", "Somebody get a chair!"};

static Person crowd[watchers], marv, fighters[2];
static bool here, asked;
static float now, struckAt, lastHealth[2];

static Vec3 around(float degrees, float distance) {
    float a = degrees * 0.01745329f;
    return {ringX + std::cos(a) * distance, ringY, ringZ + std::sin(a) * distance};
}
static float yawTo(Vec3 from, Vec3 to) { return std::atan2(to.x - from.x, to.z - from.z) * 57.29578f; }
static float flat(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
static constexpr Vec3 middle{ringX, ringY, ringZ};

static void aware(Object* npc, bool on) {
    Object* senses = il::alive(npc) ? il::call(npc, "get_Awareness") : nullptr;
    if (il::alive(senses)) il::call(senses, "SetAwarenessActive", {&on});
}
static Object* healthPart(Object* npc) {
    Object* h = il::alive(npc) ? il::call(npc, "get_Health") : nullptr;
    return il::alive(h) ? h : nullptr;
}
static Object* combat(Object* npc) {
    Object* all = il::alive(npc) ? il::call(npc, "get_Behaviour") : nullptr;
    Object* c = il::alive(all) ? il::get<Object*>(all, "CombatBehaviour", nullptr) : nullptr;
    return il::alive(c) ? c : nullptr;
}
static bool busy(Object* npc) {
    Object* c = combat(npc);
    return c && il::get<bool>(c, "<Enabled>k__BackingField", false);
}

static bool punches(Object* npc, float damage) {
    Object* c = combat(npc);
    Object* fist = c ? il::get<Object*>(c, "VirtualPunchWeapon", nullptr) : nullptr;
    return il::alive(fist) && il::write(fist, "Damage", damage);
}
static void stubborn(Object* npc) {
    Object* c = combat(npc);
    if (!c) return;
    il::write(c, "GiveUpRange", 30.f);
    il::write(c, "GiveUpAfterSuccessfulHits", 0);
    il::write(c, "DefaultSearchTime", 25.f);
}

static void restore(Person& p) {
    Object* npc = p.body.object;
    if (p.changed && il::alive(npc)) {
        aware(npc, true);
        punches(npc, usualPunch);
        if (Object* h = healthPart(npc)) il::write(h, "_invincible", false);
    }
    p.changed = false;
}

static void forget(Person& p) {
    restore(p);
    p.body.set(nullptr);
    p = {};
}
static void dismiss(Person& p, bool walks) {
    npcs::Id id = p.id;
    if (!id) return;
    if (walks && !p.down && !p.gone && npcs::exists(id)) restore(p), npcs::silence(id), npcs::leave(id);
    else restore(p), npcs::remove(id);
    forget(p);
}

static void watch(Person& p) {
    npcs::whenOver(p.id, [&p, id = p.id](npcs::End how) {
        if (p.id != id) return;
        if (how == npcs::End::Removed) p.gone = true;
        else p.down = true, p.killed = how == npcs::End::Killed;
    });
}

static bool call(Person& p, const npcs::Spec& spec, Vec3 post, float yaw) {
    p = {};
    p.id = npcs::spawn(spec), p.post = post, p.yaw = yaw;
    if (p.id) watch(p);
    return p.id != 0;
}

static bool wake(Person& p) {
    Object* npc = p.id && !p.gone ? npcs::object(p.id) : nullptr;
    if (!npc || p.changed) return p.changed;
    p.body.set(npc);
    aware(npc, false);
    return p.changed = true;
}

static void gather() {
    static const npcs::Look looks[] = {npcs::Look::Worker, npcs::Look::Street, npcs::Look::Casual, npcs::Look::Party};
    for (int i = 0; i < watchers; i++) {
        npcs::Spec s;
        s.place = around(spots[i], 4.9f), s.yaw = yawTo(s.place, middle);
        s.look = looks[i % 4], s.seed = 9200u + (unsigned)i;
        call(crowd[i], s, s.place, s.yaw);
    }
    npcs::Spec s;
    s.name = "Marv", s.place = {-66.6f, ringY, 130.4f}, s.yaw = 120, s.look = npcs::Look::Tough, s.sex = npcs::Sex::Male, s.seed = 9107;
    here = call(marv, s, s.place, s.yaw);
    logf("fights: people at the court %s", here ? "ok" : "failed");
}

static void sendHome(bool walk) {
    for (auto& p : crowd) dismiss(p, walk);
    dismiss(marv, walk);
    here = false;
}

static void stand(Person& p) {
    if (!wake(p) || p.down || p.gone) return;
    if (p.placed && now - p.waited < 40) return;
    if (busy(p.body.object) || flat(npcs::placeOf(p.id), p.post) > 1.5f) {
        if (now - p.waited < 6) return;
        p.waited = now, p.placed = false;
        npcs::walk(p.id, p.post);
        return;
    }
    p.placed = true, p.waited = now;
    npcs::act(p.id, "Idle", p.post, p.yaw);
}

void crowdTick(const Frame& f, bool wanted, const std::string& greeting) {
    static float wait;
    static std::string said;
    now = f.seconds;
    if ((wait += f.dt) < 0.3f) return;
    wait = 0;
    if (!wanted || (here && marv.gone)) {
        if (here) sendHome(marv.gone ? false : true);
        return;
    }
    if (!here) said.clear(), gather();
    if (!here) return;
    for (auto& p : crowd) stand(p);
    if (!wake(marv) || marv.down) return;
    if (greeting == said) return;
    said = greeting;
    npcs::talk(marv.id, greeting, {{"Show me the card.", [] { asked = true; }}, {"Not tonight.", {}}});
}

bool crowdHere() { return here && !marv.down && !marv.gone; }
bool cardAsked() { return std::exchange(asked, false); }

void cheer(bool loud) {
    static float last;
    static unsigned turn;
    if (now - last < (loud ? 0.4f : 3.5f)) return;
    last = now;
    Person& p = crowd[(turn * 5 + 1) % watchers];
    if (p.id && p.placed && !p.down) npcs::say(p.id, loud ? gasps[turn % std::size(gasps)] : cheers[turn % std::size(cheers)], 2.5f);
    turn++;
}

static bool bringOne(Person& p, int who, float side) {
    const Fighter& f = ladder[(size_t)who];
    npcs::Spec s;
    s.name = f.name, s.place = {-66.4f, ringY, 140.4f + side}, s.yaw = 180;
    s.look = npcs::Look::Tough, s.sex = f.man ? npcs::Sex::Male : npcs::Sex::Female, s.seed = f.seed, s.health = f.health;
    Vec3 corner{ringX, ringY, ringZ + 2.2f * side};
    return call(p, s, corner, side > 0 ? 180.f : 0.f);
}

bool bringOut(const Bout& b) {
    clearFighters(false);
    bool ok = bringOne(fighters[0], b.a, 1) && (b.kind == Kind::Mine || bringOne(fighters[1], b.b, -1));
    logf("fights: fighters for bout %d %s", b.id, ok ? "ok" : "failed");
    if (!ok) clearFighters(false);
    return ok;
}

static void prepare(Person& p, const Bout& b, int index) {
    if (!wake(p) || p.placed) return;
    if (!p.waited) {
        p.waited = now;
        const Fighter& me = ladder[(size_t)(index ? b.b : b.a)];
        float damage = me.punch;
        if (b.kind == Kind::Theirs) damage = ladder[(size_t)(index ? b.a : b.b)].health / 14;
        bool strong = punches(p.body.object, damage);
        stubborn(p.body.object);
        if (Object* temper = il::call(p.body.object, "get_AggressionController")) il::write(temper, "<Value>k__BackingField", 5.f);
        if (b.kind == Kind::Theirs && (index == 0) == b.firstWins)
            if (Object* h = healthPart(p.body.object)) il::write(h, "_invincible", true);
        static bool told;
        if (!told) told = true, logf("fights: punch strength %s", strong ? "ok" : "failed");
        npcs::walk(p.id, p.post, true);
        return;
    }
    if (flat(npcs::placeOf(p.id), p.post) < 1.7f) p.placed = true, npcs::act(p.id, "Idle", p.post, p.yaw);
}

void look(const Bout& b, Eye& e) {
    int needed = b.kind == Kind::Mine ? 1 : 2, ready = 0;
    for (int i = 0; i < needed; i++) {
        Person& p = fighters[i];
        if (!p.down && !p.gone) prepare(p, b, i);
        ready += p.placed;
        e.broken |= p.gone || !p.id;
    }
    e.ready = ready == needed;
    e.aDown = fighters[0].down, e.bDown = fighters[1].down, e.killed = fighters[0].killed;
}

static float healthNow(Person& p) {
    Object* h = healthPart(p.body.object);
    return h ? std::max(0.f, il::value(il::call(h, "get_Health"), 0.f)) : 0;
}

void healthOf(const Bout& b, float& first, float& second) {
    first = fighters[0].down ? 0 : healthNow(fighters[0]) / ladder[(size_t)b.a].health;
    second = b.kind != Kind::Theirs || fighters[1].down ? 0 : healthNow(fighters[1]) / ladder[(size_t)b.b].health;
}

static void squareUp(const Bout& b) {
    for (int i = 0; i < (b.kind == Kind::Mine ? 1 : 2); i++) {
        Person& p = fighters[i];
        if (p.down || p.gone || !il::alive(p.body.object)) {
            brawl::drop(i);
            continue;
        }
        if (brawl::taken(i)) continue;
        int who = i ? b.b : b.a;
        const Fighter& me = ladder[(size_t)who];
        float rank = float(who) / float(ladder.size() - 1);
        npcs::wait(p.id);
        brawl::take(i, p.body.object, {0.2f + 0.7f * rank, 0.95f + 0.17f * rank, b.kind == Kind::Mine ? me.punch : ladder[(size_t)(i ? b.a : b.b)].health / 14, me.seed + (unsigned)b.id});
    }
}

void startFight(const Bout& b, Object* player) {
    struckAt = now;
    for (int i = 0; i < 2; i++) fighters[i].waited = 0, lastHealth[i] = healthNow(fighters[i]);
    keepFighting(b, player, 0);
}

static void hurry(const Bout& b) {
    Person& loser = fighters[b.firstWins ? 1 : 0];
    Object* h = healthPart(loser.body.object);
    if (!h || loser.down || now - struckAt < 6) return;
    float damage = ladder[(size_t)(b.firstWins ? b.b : b.a)].health / 10;
    bool lethal = false;
    il::call(h, "TakeDamage", {&damage, &lethal});
    static bool told;
    if (!told) told = true, logf("fights: the two do not reach each other, the bout is hurried along");
}

void keepFighting(const Bout& b, Object* player, float dt) {
    bool mine = b.kind == Kind::Mine;
    squareUp(b);
    brawl::round(mine ? player : nullptr, dt, [&](int, brawl::Verdict how) {
        if (how == brawl::Verdict::Clean) cheer(true);
    });
    for (int i = 0; i < (mine ? 1 : 2); i++) {
        float h = healthNow(fighters[i]);
        if (h < lastHealth[i] - 0.5f) {
            cheer(true);
            if (mine || (i == 0) != b.firstWins) struckAt = now;
        }
        lastHealth[i] = h;
    }
    cheer(false);
    if (!mine) hurry(b);
}

void readyStance(const Bout& b, float dt) {
    squareUp(b);
    brawl::rest(dt);
}

void stopFight(bool lostToThem) {
    for (int i = 0; i < 2; i++) {
        Person& p = fighters[i];
        if (!p.id || p.down || p.gone) {
            brawl::drop(i);
            continue;
        }
        npcs::wait(p.id);
        const Person& other = fighters[1 - i];
        if (lostToThem || (other.id && other.down)) brawl::winner(i);
    }
}
void afterFight(float dt) {
    for (int i = 0; i < 2; i++)
        if (fighters[i].down || fighters[i].gone) brawl::drop(i);
    brawl::rest(dt);
}

void clearFighters(bool walks) {
    brawl::dropAll();
    for (auto& p : fighters) dismiss(p, walks);
}

void clearPeople() {
    clearFighters(false);
    if (here) sendHome(false);
    asked = false;
}
}
