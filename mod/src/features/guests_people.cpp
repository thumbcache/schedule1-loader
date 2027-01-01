#include "brawl.hpp"
#include "club_door.hpp"
#include "fights_vault.hpp"
#include "gangs.hpp"
#include "guests.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

namespace guests {
namespace {
struct Body {
    npcs::Id id = 0;
    Rig rig;
    Face face;
    Vec3 at;
    float yaw = 0, waited = 0, health = 0, snore = 0;
    int place = -1, key = -1;
    bool woken = false, set = false, close = false, down = false, gone = false, fights = false, drawn = false;
    Act act = Act::None;
};
struct Gone { npcs::Id id = 0; float time = 0; };
}
static std::map<int, std::unique_ptr<Body>>& bodies = *new std::map<int, std::unique_ptr<Body>>;
static std::vector<Gone>& leaving = *new std::vector<Gone>;
static Body& watch = *new Body;
static Evening* current;
static bool here, fresh, striking, allIn;
static float now, guardAsked, since, cleared = -99;
static constexpr int mostDrawn = 6;
static constexpr float drawnWithin = 15;
static constexpr Vec3 ways[] = {{27.5f, 0.1f, 81}, {29.5f, 0.06f, 99.9f}, {12.6f, 0.06f, 78}, {28.6f, 0.06f, 98.9f}, {38, 0.06f, 96}, {40, 0.12f, 88}, {16, 0, 81.5f}};

static float flat(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
static Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }

bool peopleHere() { return here; }

static void letGo(Body& b, bool walks, bool runs = false) {
    if (b.fights) brawl::drop(0), brawl::drop(1), b.fights = false;
    npcs::Id id = std::exchange(b.id, 0);
    if (b.woken && il::alive(b.rig.npc.object)) {
        express(b.rig, b.face, {});
        aware(b.rig.npc.object, true);
        b.rig.hold(false);
    }
    b.rig.forget();
    if (!id) return;
    npcs::silence(id);
    if (!walks || b.down) return b.down ? void() : npcs::remove(id);
    leaving.push_back({id, 0});
    runs ? npcs::flee(id) : npcs::leave(id);
}

static bool wake(Body& b) {
    if (b.woken) return il::alive(b.rig.npc.object) && il::alive(b.rig.root.object);
    Object* npc = npcs::object(b.id);
    if (!il::alive(npc) || !b.rig.take(npc)) return false;
    aware(npc, false);
    b.health = healthOf(npc);
    return b.woken = true;
}

static void watchOver(Body& b) {
    npcs::whenOver(b.id, [id = b.id](npcs::End how) {
        Body* over = watch.id == id ? &watch : nullptr;
        for (auto& [key, other] : bodies)
            if (other->id == id) over = other.get();
        if (over) over->gone = how == npcs::End::Removed, over->down = !over->gone;
    });
}

static Vec3 wayIn(Vec3 me) {
    Vec3 best = ways[0];
    float most = -1;
    for (Vec3 w : ways) {
        float away = std::min(flat(w, me), 40.f) + (gangs::unseen(w) ? 30.f : 0.f);
        if (away > most) most = away, best = w;
    }
    return best;
}

static void call(const Guest& g, Vec3 me) {
    auto b = std::make_unique<Body>();
    wheelPlace(g.place, b->at, b->yaw);
    bool placed = g.rich || (fresh && (allIn || flat(b->at, me) > 14 || !within(me.x, me.z)));
    static constexpr npcs::Look looks[] = {npcs::Look::Party, npcs::Look::Casual, npcs::Look::Office, npcs::Look::Party, npcs::Look::Street, npcs::Look::Casual, npcs::Look::Worker};
    npcs::Spec s;
    s.place = placed ? b->at : wayIn(me), s.yaw = b->yaw, s.seed = 5200 + g.seed % 40000;
    s.look = g.rich ? npcs::Look::Office : looks[g.seed / 7 % std::size(looks)];
    b->id = npcs::spawn(s);
    if (!b->id) return;
    b->place = -1, b->set = placed;
    if (placed) b->place = g.place;
    Body& made = *(bodies[g.id] = std::move(b));
    watchOver(made);
}

static void goThere(Body& b, bool rich) {
    b.set = rich, b.close = false, b.waited = 0;
    if (rich) return;
    b.rig.hold(false);
    npcs::walk(b.id, b.at);
}

static void lastSteps(Body& b, float dt) {
    if (!npcs::arrived(b.id)) return;
    Object* legs = il::call(b.rig.npc.object, "get_Movement");
    if (!b.close) b.close = true, b.waited = 0, il::call(legs, "SetDestination", {&b.at}, "Vector3");
    b.waited += dt;
    float off = flat(npcs::placeOf(b.id), b.at);
    if (off > 0.4f && (b.waited < 4 || off > 1.7f)) return;
    il::call(legs, "Stop");
    b.set = true;
}

static void steer(Evening& e, Guest& g, Body& b, float dt) {
    if (b.fights) return;
    if (b.place != g.place) {
        b.place = g.place;
        wheelPlace(g.place, b.at, b.yaw);
        goThere(b, g.rich);
    }
    if (!b.set) lastSteps(b, dt);
    if (b.set && g.stage == Stage::Walking) arrived(e, g.id);
}

static std::string feelingOf(const Guest& g) {
    if (g.stage == Stage::Dozing) return "Sleeping";
    Mood m = moodOf(g);
    if (m == Mood::Angry || g.stage == Stage::Fighting) return "Angry";
    if (m == Mood::Annoyed || g.stage == Stage::Rowing) return "Annoyed";
    if (g.high > 0.35f && g.stuff == Stuff::Wired) return "Cocaine";
    if (g.high > 0.35f && g.stuff == Stuff::Dreamy) return "Shroom";
    return m == Mood::Thrilled ? "Cheery" : m == Mood::Pleased ? "Happy" : "";
}

static Face faceOf(const Guest& g) { return {feelingOf(g), g.glass && !g.joint, g.joint, g.high > 0.35f ? (int)g.stuff : 0}; }

static void answer(int guest, const std::string& text) {
    auto it = bodies.find(guest);
    if (it != bodies.end() && !text.empty()) npcs::talk(it->second->id, text), it->second->key = -2;
}

static void buyDrink(int id) {
    Guest* g = current ? find(*current, id) : nullptr;
    if (!g || nights::saving() || !thirsty(*g)) return answer(id, "Later, maybe.");
    if (gangs::cashNow() < drinkPrice) return answer(id, "With what money, friend?");
    std::string text = treat(*current, id);
    if (text.empty()) return;
    game::addCash(-(float)drinkPrice);
    answer(id, text);
}
static void giveTip(int id) {
    if (!current || nights::saving() || gangs::cashNow() < tipSize) return answer(id, "Keep it. You need it more.");
    std::string text = tipped(*current, id);
    if (text.empty()) return;
    game::addCash(-(float)tipSize);
    answer(id, text);
}
static void sell(int id, const npcs::Sale& sale) {
    Guest* g = current ? find(*current, id) : nullptr;
    if (!g || nights::saving() || !buys(*current, *g) || sale.price > g->purse || !npcs::sellOne(sale, 1)) return answer(id, "Hm. No. Something changed. Forget it.");
    answer(id, sold(*current, id, sale.price));
    logf("guests: sold one for %d", sale.price);
}
static void takeGift(int id) {
    if (!current || nights::saving()) return;
    int gift = thank(*current, id);
    if (gift) game::addCash((float)gift), logf("guests: a guest gave %d", gift);
    answer(id, gift ? "Go on, put it on something." : "Where did I put it...");
}

static void words(Evening& e, const Guest& g, Body& b) {
    if (g.stage != Stage::Busy) {
        if (b.key != -3) b.key = -3, npcs::silence(b.id);
        return;
    }
    bool gives = generous(e, g), dry = thirsty(g), wants = buys(e, g);
    npcs::Sale sale = wants ? npcs::saleFor(1) : npcs::Sale{};
    wants &= sale.price > 0 && sale.price <= g.purse;
    Post post = places[g.place].post;
    bool stands = !g.rich && (post == Post::Slots || post == Post::Wheel);
    int key = (int)moodOf(g) + 8 * gives + 16 * dry + 32 * g.tipped + 64 * (g.drunk > 0.5f) + 128 * (g.high > 0.35f) + 256 * stands + 512 * (wants ? sale.price : 0);
    if (key == b.key) return;
    b.key = key;
    int id = g.id;
    std::vector<npcs::Choice> choices;
    if (gives) {
        auto& lines = linesOf(Line::Give);
        uint64_t luck = g.seed | 1;
        return void(npcs::talk(b.id, slurred(lines[g.seed % lines.size()], g.drunk, luck), {{"Thank you.", [id] { takeGift(id); }}, {"Keep it.", {}}}));
    }
    if (dry && !g.rich) choices.push_back({"Have a drink on me, $" + std::to_string(drinkPrice), [id] { buyDrink(id); }});
    else if (!g.tipped && !g.rich) choices.push_back({"For your next bet, $" + std::to_string(tipSize), [id] { giveTip(id); }});
    if (wants) choices.push_back({"One " + sale.name + ", $" + std::to_string(sale.price), [id, sale] { sell(id, sale); }});
    else if (stands) choices.push_back({"Mind if I take this place?", [id] {
        if (current) makeWay(*current, id);
        answer(id, "Go ahead. It is all yours.");
    }});
    npcs::talk(b.id, greeting(e, g), choices);
}

static void hurtOnes(Evening& e) {
    for (auto& [id, b] : bodies) {
        if (!b->woken || b->fights || b->down || b->gone) continue;
        float health = healthOf(b->rig.npc.object);
        bool hit = health < b->health - 0.5f;
        b->health = health;
        if (!hit) continue;
        Guest* g = find(e, id);
        bool strikes = g && g->temper > 0.55f && !g->rich;
        logf("guests: the player hit one, the others leave");
        violence(e);
        if (strikes) {
            aware(b->rig.npc.object, true), b->rig.hold(false);
            npcs::silence(b->id), npcs::fight(b->id);
            leaving.push_back({std::exchange(b->id, 0), 0});
            b->rig.forget(), b->woken = false;
        }
        return;
    }
}

static void fell(Evening& e) {
    std::vector<int> down, gone;
    for (auto& [id, b] : bodies)
        if (b->down) down.push_back(id);
        else if (b->gone || !npcs::exists(b->id)) gone.push_back(id);
    for (int id : gone) letGo(*bodies[id], false), bodies.erase(id), lost(e, id, false);
    for (int id : down) {
        logf("guests: one went down");
        letGo(*bodies[id], false), bodies.erase(id), lost(e, id, true);
    }
}

static void partings(Evening& e) {
    std::vector<int> out;
    for (auto& [id, b] : bodies) {
        Guest* g = find(e, id);
        if (!g || g->stage == Stage::Leaving || g->stage == Stage::Gone) out.push_back(id);
    }
    for (int id : out) {
        Guest* g = find(e, id);
        letGo(*bodies[id], bodies[id]->place < highFirst, g && g->scared);
        bodies.erase(id);
    }
    for (auto& l : leaving) l.time += 0.1f;
    std::erase_if(leaving, [](const Gone& l) {
        if (npcs::exists(l.id) && l.time < 110) return false;
        if (npcs::exists(l.id)) npcs::remove(l.id);
        return true;
    });
}

static void fists(Evening& e) {
    bool on = e.row.turn == Turn::Fight;
    auto a = bodies.find(e.row.a), b = bodies.find(e.row.b);
    bool both = on && a != bodies.end() && b != bodies.end() && a->second->woken && b->second->woken;
    if (both && !striking) {
        int i = 0;
        for (Body* p : {a->second.get(), b->second.get()}) {
            p->rig.hold(false), npcs::wait(p->id);
            p->fights = brawl::take(i++, p->rig.npc.object, {0.3f, 1.05f, 1.2f, 77u + (unsigned)p->id});
        }
        striking = true;
        voice(a->second->rig.npc.object, Sound::Angry);
        logf("guests: two are fighting");
    }
    if (both || !striking) return;
    striking = false, brawl::drop(0), brawl::drop(1);
    for (auto& [id, p] : bodies)
        if (std::exchange(p->fights, false)) p->place = -1, p->health = healthOf(p->rig.npc.object);
}

static void tidy(Evening& e, const Now& n) {
    Guard& g = e.guard;
    if (!n.open) return;
    if (!watch.id) {
        if (now - guardAsked < 20 && guardAsked > 0) return void(g.here = false);
        guardAsked = now;
        npcs::Spec s;
        s.name = "Bouncer", s.place = {guardX, floorHigh, guardZ}, s.yaw = guardYaw, s.look = npcs::Look::Tough, s.sex = npcs::Sex::Male, s.seed = 9407;
        watch.id = npcs::spawn(s), watch.at = s.place, watch.yaw = guardYaw, watch.set = true, watch.down = watch.gone = false;
        if (watch.id) watchOver(watch);
        return;
    }
    if (watch.down || watch.gone || !npcs::exists(watch.id)) {
        bool down = watch.down;
        letGo(watch, false);
        watch.woken = false, watch.id = 0, g.here = false, guardAsked = now + 100;
        if (down) violence(e);
        return;
    }
    g.here = wake(watch);
    if (!g.here) return;
    auto it = g.target ? bodies.find(g.target) : bodies.end();
    if (it == bodies.end()) {
        if (watch.place == 1) watch.place = 0, watch.at = {guardX, floorHigh, guardZ}, watch.yaw = guardYaw, goThere(watch, false);
        if (!watch.set) lastSteps(watch, 0.1f);
        return;
    }
    Vec3 to = npcs::placeOf(it->second->id), me = npcs::placeOf(watch.id);
    float away = flat(to, me);
    g.close = away < 2.1f;
    if (watch.place != 1) watch.place = 1, watch.set = watch.close = false, watch.waited = 9, watch.rig.hold(false);
    if ((watch.waited += 0.1f) > 1 && away > 1.9f) watch.waited = 0, npcs::walk(watch.id, to, e.row.turn == Turn::Fight);
}

static void hear(Evening& e) {
    if (!e.line.guest) return;
    Say s = std::exchange(e.line, {});
    Body* b = s.guest == guardId ? &watch : nullptr;
    if (auto it = bodies.find(s.guest); it != bodies.end()) b = it->second.get();
    if (!b || !b->id) return;
    npcs::say(b->id, s.text, s.seconds);
}

static void noises(const Guest& g, Body& b) {
    Act was = std::exchange(b.act, g.act);
    if (g.stage == Stage::Dozing && b.drawn && now > b.snore) b.snore = now + 11, voice(b.rig.npc.object, Sound::Snore);
    if (g.act == was || !b.drawn) return;
    if (g.act == Act::Slam || g.act == Act::Shove) voice(b.rig.npc.object, Sound::Angry);
    if (g.act == Act::ThrowHands) voice(b.rig.npc.object, Sound::Annoyed);
    if (g.act == Act::Stagger) voice(b.rig.npc.object, Sound::Hurt);
}

static void nearest(Vec3 me) {
    std::vector<std::pair<float, Body*>> all;
    for (auto& [id, b] : bodies)
        if (b->woken) all.push_back({flat(placeOf(b->rig.root.object), me), b.get()});
    std::sort(all.begin(), all.end());
    int drawn = 0;
    for (auto& [away, b] : all) b->drawn = away < drawnWithin && drawn < mostDrawn, drawn += b->drawn;
}

void look(const Frame& f, const Evening&, Vec3 me, Now& n) {
    Object* eye = transformOf(f.camera);
    if (!eye) return;
    Vec3 way = il::value(il::call(eye, "get_forward"), Vec3{0, 0, 1});
    float best = 0.92f;
    for (auto& [id, b] : bodies) {
        if (!b->woken || !il::alive(b->rig.root.object)) continue;
        Vec3 to = placeOf(b->rig.root.object) - me;
        float off = std::hypot(to.x, to.z), flatWay = std::hypot(way.x, way.z);
        if (off > 3 || off < 0.05f || flatWay < 0.1f) continue;
        float dot = (to.x * way.x + to.z * way.z) / off / flatWay;
        if (dot > best) best = dot, n.facing = id;
    }
    if (nights::talking(f)) n.talking = n.facing;
    n.canFight = !brawl::taken(0) && !brawl::taken(1);
    if (striking) n.canFight = true;
}

void peopleTick(const Frame& f, Evening& e, const Now& n, Vec3 me) {
    now = f.seconds, current = &e;
    if (!here) here = fresh = true, allIn = now - cleared < 20, since = now, guardAsked = 0, logf("guests: %d guests in the casino", (int)e.guests.size());
    fell(e);
    hurtOnes(e);
    partings(e);
    int asked = 0;
    for (auto& g : e.guests)
        if (g.place >= 0 && g.stage != Stage::Leaving && !bodies.count(g.id) && asked++ < 1) call(g, me);
    if (now - since > 4) fresh = false;
    fists(e);
    nearest(me);
    bool talks = nights::talking(f);
    for (auto& g : e.guests) {
        auto it = bodies.find(g.id);
        if (it == bodies.end() || !wake(*it->second)) continue;
        Body& b = *it->second;
        steer(e, g, b, 0.1f);
        Vec3 at = placeOf(b.rig.root.object);
        g.x = at.x, g.z = at.z;
        express(b.rig, b.face, faceOf(g));
        noises(g, b);
        if (!talks && flat(at, me) < 5) words(e, g, b);
    }
    tidy(e, n);
    hear(e);
}

static bool lookTarget(const Evening& e, const Guest& g, Vec3 me, Vec3& at) {
    if (!g.lookAt) return false;
    if (g.lookAt == playerId) return at = me, true;
    auto it = bodies.find(g.lookAt);
    if (it == bodies.end() || !it->second->woken) return false;
    (void)e;
    at = placeOf(it->second->rig.root.object);
    return true;
}

static Bearing bearingOf(const Evening& e, const Guest& g, const Body& b, Vec3 me) {
    const Place& p = places[g.place];
    Bearing s;
    s.time = now, s.sole = b.rig.sole, s.drunk = g.drunk, s.high = g.high, s.stuff = g.stuff, s.seed = g.seed, s.glass = g.glass || g.joint;
    s.lean = p.lean && g.stage != Stage::Rowing, s.doze = g.stage == Stage::Dozing, s.act = g.act, s.actTime = g.actTime;
    s.wall = p.x > 20 && p.z < 90 ? 0.28f : 0.35f;
    s.atTable = (p.post == Post::Wheel || p.post == Post::Cards || p.post == Post::High) && g.stage == Stage::Busy;
    Vec3 to;
    if (!s.doze && lookTarget(e, g, me, to)) {
        Vec3 at = placeOf(b.rig.root.object), way = to - at;
        s.looking = true, s.turn = std::remainder(std::atan2(way.x, way.z) * 57.29578f - b.yaw, 360.f), s.nod = 2;
    }
    return s;
}

static float facingOf(const Evening& e, const Guest& g, const Body& b) {
    if (g.stage != Stage::Rowing) return b.yaw;
    auto it = bodies.find(e.row.a == g.id ? e.row.b : e.row.a);
    if (it == bodies.end() || !it->second->woken) return b.yaw;
    Vec3 way = placeOf(it->second->rig.root.object) - placeOf(b.rig.root.object);
    return std::atan2(way.x, way.z) * 57.29578f;
}

void peopleFrame(const Frame& f, Evening& e) {
    if (!here) return;
    now = f.seconds;
    float dt = std::min(f.dt, 0.05f);
    if (striking) {
        if (!brawl::taken(0) || !brawl::taken(1)) e.row.time = 99;
        else brawl::round(nullptr, dt, [](int, brawl::Verdict) {});
    }
    Vec3 me = nights::feet(f);
    for (auto& g : e.guests) {
        auto it = bodies.find(g.id);
        if (it == bodies.end() || g.place < 0) continue;
        Body& b = *it->second;
        if (!b.woken || b.fights || b.down || b.gone || !il::alive(b.rig.root.object)) continue;
        if (b.set) b.rig.hold(true), b.rig.stand(b.at, facingOf(e, g, b), dt);
        if (!b.drawn) {
            b.rig.weight = 0;
            continue;
        }
        Bearing s = bearingOf(e, g, b, me);
        if (!b.set || g.stage == Stage::Walking || !b.rig.measured(dt)) b.rig.wear(b.rig.shown, false, dt), b.rig.swing(walkOf(s));
        else b.rig.wear(stanceOf(s), true, dt);
    }
    if (watch.woken && watch.set && watch.place != 1 && !watch.down && il::alive(watch.rig.root.object)) watch.rig.hold(true), watch.rig.stand(watch.at, watch.yaw, dt);
}

void clearPeople() {
    if (striking) brawl::drop(0), brawl::drop(1), striking = false;
    for (auto& [id, b] : bodies) b->fights = false, letGo(*b, false);
    bodies.clear();
    for (auto& l : std::exchange(leaving, {}))
        if (npcs::exists(l.id)) npcs::remove(l.id);
    letGo(watch, false);
    watch.woken = watch.set = watch.down = watch.gone = false, watch.place = -1, watch.id = 0;
    if (here) cleared = now;
    here = false, current = nullptr;
}
}
