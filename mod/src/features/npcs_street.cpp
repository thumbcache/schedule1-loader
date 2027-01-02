#include "npcs_internal.hpp"
#include <algorithm>

namespace npcs {
static std::vector<Door> doorList;
static std::vector<Bench> benchList;
static bool looked;

float roll() {
    static uint32_t state = GetTickCount() | 1;
    state ^= state << 13, state ^= state >> 17, state ^= state << 5;
    return (state & 0xffffff) / 16777216.f;
}
static float between(float lo, float hi) { return lo + (hi - lo) * roll(); }

bool taken(const Bench& b) { return il::value(il::call(b.seat.object, "get_IsOccupied"), true); }

static std::vector<Object*> placed(const char* space, const char* name) {
    int unsorted = 0;
    return il::array(il::callStatic(il::cls("UnityEngine", "Object"), "FindObjectsByType", {il::typeOf(il::cls(space, name)), &unsorted}, "Type"));
}

static int regionAt(Vec3 at) {
    Object* map = il::singleton(il::cls("ScheduleOne.Map", "Map"));
    return map ? il::value(il::call(map, "GetRegionFromPosition", {&at}), 0) : 0;
}

static void readDoor(Object* o) {
    Object *building = il::get<Object*>(o, "Building", nullptr), *access = il::get<Object*>(o, "AccessPoint", nullptr);
    if (!il::alive(building) || !il::alive(access) || !il::get<bool>(o, "Usable", false)) return;
    auto siblings = il::array(il::get<Object*>(building, "Doors", nullptr));
    auto at = std::find(siblings.begin(), siblings.end(), o);
    if (il::text(il::call(building, "get_name")).rfind("Goblin", 0) == 0) return;
    std::string guid = il::text(il::get<Object*>(building, "BakedGUID", nullptr));
    if (at == siblings.end() || guid.empty()) return;
    Door d;
    d.at = il::value(il::call(access, "get_position"), Vec3{});
    if (d.at.y < -6) return;
    d.guid = guid, d.index = int(at - siblings.begin()), d.region = regionAt(d.at);
    doorList.push_back(d);
    doorList.back().door.set(o), doorList.back().building.set(building);
}

static void readBench(Object* o) {
    Object *parent = il::call(il::call(o, "get_transform"), "get_parent"), *access = il::get<Object*>(o, "AccessPoint", nullptr);
    if (!il::alive(parent) || !il::alive(access)) return;
    if (il::text(il::call(parent, "get_name")).rfind("OutdoorBench", 0) != 0) return;
    benchList.push_back({{}, il::value(il::call(access, "get_position"), Vec3{})});
    benchList.back().seat.set(o);
}

static void look() {
    if (looked) return;
    looked = true;
    for (Object* o : placed("ScheduleOne.Doors", "StaticDoor")) readDoor(o);
    for (Object* o : placed("ScheduleOne.AvatarFramework.Animation", "AvatarSeat")) readBench(o);
    logf("npcs: %d doors and %d bench seats for people to use", (int)doorList.size(), (int)benchList.size());
}
const std::vector<Door>& doors() { return look(), doorList; }
const std::vector<Bench>& benches() { return look(), benchList; }

void forgetPlaces() {
    for (auto& d : doorList) d.door.set(nullptr), d.building.set(nullptr);
    for (auto& b : benchList) b.seat.set(nullptr);
    doorList.clear(), benchList.clear();
    looked = false;
}

int doorNear(Vec3 at, float least, float most) {
    std::vector<int> fit;
    for (int i = 0; i < (int)doors().size(); i++)
        if (float d = flat(doorList[i].at, at); d >= least && d <= most) fit.push_back(i);
    return fit.empty() ? -1 : fit[size_t(roll() * fit.size())];
}

int benchNear(Vec3 at, float most) {
    int best = -1;
    for (int i = 0; i < (int)benches().size(); i++)
        if (float d = flat(benchList[i].at, at); d < most && !taken(benchList[i])) best = i, most = d;
    return best;
}

int clockNow() {
    Object* time = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    int t = time ? il::value(il::call(time, "get_CurrentTime"), 1200) : 1200;
    return t / 100 * 60 + t % 100;
}

static float busy(int minutes) {
    static const float byHour[24] = {0.25f, 0.15f, 0.1f, 0.1f, 0.12f, 0.2f, 0.4f, 0.65f, 0.85f, 0.85f, 0.9f, 1, 1, 1, 0.95f, 0.95f, 1, 1, 1, 0.9f, 0.75f, 0.6f, 0.45f, 0.35f};
    int hour = minutes / 60 % 24;
    float into = (minutes % 60) / 60.f;
    return byHour[hour] * (1 - into) + byHour[(hour + 1) % 24] * into;
}

float wetness() {
    for (auto& p : everybody()) {
        Object* sky = p->ready && il::alive(p->npc.object) ? il::get<Object*>(p->npc.object, "_currentWeatherConditionsForEntity", nullptr) : nullptr;
        if (sky) return std::clamp(il::get(sky, "Rainy", 0.f) + il::get(sky, "Stormy", 0.f) + il::get(sky, "Snowy", 0.f) * 0.5f, 0.f, 1.f);
    }
    return 0;
}

static bool curfew() {
    Object* law = il::singleton(il::cls("ScheduleOne.Law", "CurfewManager"));
    return law && il::value(il::call(law, "get_IsCurrentlyActive"), false);
}

static float regionShare(int region) {
    static const float share[] = {0.8f, 0.85f, 1.15f, 0.7f, 0.75f, 1};
    return region >= 0 && region < 6 ? share[region] : 0.8f;
}

int wantedNow(float setting) {
    if (setting < 1) return 0;
    float count = setting * busy(clockNow()) * (1 - 0.55f * wetness()) * regionShare(regionAt(watcher));
    if (curfew()) count *= 0.25f;
    return std::clamp((int)std::lround(count), 0, 60);
}

static Look lookFor(int region) {
    static const Look mixes[6][5] = {
        {Look::Casual, Look::Casual, Look::Worker, Look::Street, Look::Casual},
        {Look::Casual, Look::Street, Look::Street, Look::Tough, Look::Worker},
        {Look::Office, Look::Office, Look::Casual, Look::Casual, Look::Street},
        {Look::Worker, Look::Worker, Look::Worker, Look::Casual, Look::Tough},
        {Look::Casual, Look::Casual, Look::Casual, Look::Office, Look::Worker},
        {Look::Office, Look::Office, Look::Casual, Look::Casual, Look::Party}};
    int hour = clockNow() / 60;
    if ((hour >= 19 || hour < 3) && roll() < 0.3f) return Look::Party;
    return mixes[std::clamp(region, 0, 5)][size_t(roll() * 5)];
}

static const char* greeting(uint32_t seed) {
    static const char* lines[] = {
        "Afternoon. Or morning. I lost track.", "Can't stop, I'm late as it is.", "Do I know you? You have one of those faces.", "Nice day to be anywhere but work.",
        "If you're selling, I'm broke. If you're buying, I'm still broke.", "Bus was late again. Third time this week.", "Mind the road. People drive like maniacs here.", "I only came out for milk. That was two hours ago.",
        "My landlord says the heating is a luxury. Can you believe that?", "Keep your voice down, I have a headache.", "You hear that racket last night? Slept through none of it.", "Don't mind me, just stretching my legs.",
        "Somebody parked across my drive again.", "I had a good joke for this. It's gone.", "The coffee here tastes like the cup.", "Twenty years in this town and I still get lost."};
    return lines[seed % std::size(lines)];
}

static Id arriveAt(int door, Id mate) {
    Spec spec;
    Person* friendly = find(mate);
    spec.place = doorList[door].at, spec.look = friendly ? friendly->spec.look : lookFor(doorList[door].region);
    Person& p = add(spec, true);
    p.life.door = door, p.life.mate = mate;
    talk(p.id, greeting(p.spec.seed));
    return p.id;
}

static std::vector<int> opening(Vec3 around) {
    std::vector<int> open;
    for (int i = 0; i < (int)doors().size(); i++) {
        float away = 0, mine = flat(doorList[i].at, around);
        if (mine < 30 || mine > 95) continue;
        nearestPlayer(doorList[i].at, &away);
        if (away >= 28) open.push_back(i);
    }
    return open;
}

static void arrive(int room) {
    std::vector<Object*> who = players();
    if (who.empty() || doors().empty()) return;
    std::vector<int> open = opening(spot(who[size_t(roll() * who.size())]));
    if (open.empty()) return;
    auto full = crowds();
    std::map<Chunk, float> order;
    for (int i : open) order.try_emplace(chunkOf(doorList[i].at), roll() * 0.9f);
    auto quietest = std::min_element(order.begin(), order.end(), [&](auto& a, auto& b) { return full[a.first] + a.second < full[b.first] + b.second; });
    std::erase_if(open, [&](int i) { return chunkOf(doorList[i].at) != quietest->first; });
    for (int left = std::min(room, 3); left > 0 && !open.empty(); left--) {
        size_t pick = size_t(roll() * open.size());
        Id first = arriveAt(open[pick], 0);
        if (left > 1 && roll() < 0.35f) arriveAt(open[pick], first), left--;
        open.erase(open.begin() + pick);
    }
}

static void thin(int extra) {
    for (auto& p : everybody()) {
        if (extra <= 0) return;
        if (!p->street || p->dropped || p->over || !p->ready) continue;
        float away = 0;
        nearestPlayer(spot(p->npc.object), &away);
        if (p->life.stage == Stage::Inside || away > 70) drop(*p), extra--;
    }
}

void streetTick(int wanted) {
    static float next;
    if (now < next && next - now < 5) return;
    next = now + 0.7f;
    int out = 0;
    for (auto& p : everybody()) out += p->street && !p->dropped && !p->over;
    std::vector<Vec3> around;
    for (Object* p : players()) around.push_back(spot(p));
    wanted = std::max(0, wanted - missing(around));
    if (out < wanted) arrive(wanted - out);
    else if (out > wanted) thin(out - wanted);
}

void plan(Person& p, float pause) { p.life.stage = Stage::Plan, p.life.until = now + pause, p.next = p.life.until; }

static bool alongside(Person& p, Vec3 at) {
    Person* mate = find(p.life.mate);
    if (!mate || !mate->ready || mate->over || mate->dropped || mate->life.stage != Stage::Walking || mate->life.sit || inside(*mate) || flat(spot(mate->npc.object), at) > 25) return false;
    Street& s = p.life;
    s.tries = 0, s.sit = false, s.bench = -1, s.enter = mate->life.enter, s.door = mate->life.door;
    p.goal = s.enter ? mate->goal : mate->goal + Vec3{0.9f, 0, 0.5f};
    goTo(p, p.goal);
    s.stage = Stage::Walking, s.until = now + 180;
    return true;
}

static void setOff(Person& p) {
    Vec3 at = spot(p.npc.object);
    if (alongside(p, at)) return;
    Street& s = p.life;
    s.tries = 0, s.sit = false, s.bench = -1, s.enter = roll() < 0.5f;
    if (roll() < 0.22f)
        for (int i = 0; i < (int)benches().size(); i++)
            if (flat(benchList[i].at, at) < 60 && !taken(benchList[i]) && roll() < 0.3f) s.bench = i;
    s.sit = s.bench >= 0;
    s.door = s.sit ? -1 : doorNear(at, 15, 110);
    if (!s.sit && s.door < 0) return plan(p, 10);
    Vec3 aside{between(-1.5f, 1.5f), 0, between(-1.5f, 1.5f)};
    p.goal = s.sit ? benchList[s.bench].at : s.enter ? doorList[s.door].at : doorList[s.door].at + aside;
    goTo(p, p.goal);
    s.stage = Stage::Walking, s.until = now + 180;
}

static Vec3 toward(Vec3 from, Vec3 to) {
    Vec3 d = to - from;
    float length = std::max(0.01f, std::sqrt(d.x * d.x + d.z * d.z));
    return {d.x / length, 0, d.z / length};
}

static bool chat(Person& p, Vec3 at) {
    for (auto& other : everybody()) {
        Person& o = *other;
        if (&o == &p || !(o.street || (o.stop && o.stop->what == Do::Stroll)) || !o.ready || o.dropped || o.over || o.life.partner || (o.life.stage != Stage::Walking && o.life.stage != Stage::Plan)) continue;
        Vec3 there = spot(o.npc.object);
        if (flat(there, at) > 14 || std::fabs(there.y - at.y) > 2 || reacting(o) || inside(o)) continue;
        Vec3 way = toward(at, there), stand = at + way * 1.3f;
        if (!startAct(p, "Conversation", at, way, -1) || !startAct(o, "Conversation", stand, way * -1, -1)) return stopAct(p), stopAct(o), false;
        float end = now + between(20, 50);
        p.life.stage = o.life.stage = Stage::Acting, p.life.until = o.life.until = end;
        p.life.partner = o.id, o.life.partner = p.id;
        return true;
    }
    return false;
}

static void act(Person& p) {
    struct Kind { const char* name; int item, items; float odds; };
    static const Kind kinds[] = {{"Phone", 0, 1, 0.4f}, {"Smoking", 0, 1, 0.25f}, {"Idle", -1, 1, 0.35f}};
    Vec3 at = spot(p.npc.object);
    if (roll() < 0.4f && chat(p, at)) return;
    float pick = roll(), turn = between(0, 6.28f);
    for (auto& k : kinds) {
        if ((pick -= k.odds) > 0) continue;
        if (!startAct(p, k.name, at, {std::sin(turn), 0, std::cos(turn)}, k.item)) break;
        p.life.stage = Stage::Acting, p.life.until = now + between(12, 45);
        return;
    }
    plan(p, between(2, 6));
}

static void reached(Person& p) {
    Street& s = p.life;
    if (s.sit) {
        if (taken(benchList[s.bench])) return plan(p, 1);
        sitOn(p, benchList[s.bench]);
        s.stage = Stage::Sitting, s.until = now + between(30, 110);
    } else if (s.enter && enterDoor(p, doorList[s.door])) {
        s.stage = Stage::Inside, s.until = now + between(15, 70);
    } else if (roll() < 0.6f) act(p);
    else plan(p, between(1, 5));
}

static void walking(Person& p) {
    Vec3 at = spot(p.npc.object);
    if (flat(at, p.goal) < 1.8f) return reached(p);
    if (moving(p)) return;
    if (++p.life.tries > 4 || now > p.life.until) return plan(p, 2);
    goTo(p, p.goal);
}

void stopActing(Person& p) {
    Person* other = find(p.life.partner);
    p.life.partner = 0;
    stopAct(p);
    plan(p, between(0.5f, 3));
    if (other && other->life.partner == p.id) stopActing(*other);
}

static bool tooFar(Person& p) {
    float away = 0;
    nearestPlayer(p.life.stage == Stage::Inside ? doorList[p.life.door].at : spot(p.npc.object), &away);
    return away > 130;
}

void liveStreet(Person& p) {
    Street& s = p.life;
    if (tooFar(p)) return drop(p);
    if (s.stage == Stage::Plan && s.until == 0) {
        s.stage = enterDoor(p, doorList[s.door]) ? Stage::Inside : Stage::Plan;
        s.until = now + between(1, 8);
        return;
    }
    if (reacting(p)) {
        if (s.stage == Stage::Acting) stopActing(p);
        if (s.stage == Stage::Sitting) standUp(p);
        return plan(p, between(2, 6));
    }
    if (s.stage == Stage::Walking) return walking(p);
    if (now < s.until) return;
    if (s.stage == Stage::Inside) return exitDoor(p), plan(p, 0.6f);
    if (s.stage == Stage::Acting) return stopActing(p);
    if (s.stage == Stage::Sitting) return standUp(p), plan(p, 1);
    setOff(p);
}

static Person* whoIs(Object* npc) {
    for (auto& p : everybody())
        if (p->npc.object == npc) return p.get();
    return nullptr;
}
Kind kindOf(Object* npc) {
    Person* p = whoIs(npc);
    return !p ? Kind::Game : p->ready && p->street && p->order == Order::Free && p->life.stage == Stage::Walking ? Kind::Passer : Kind::Busy;
}
bool holdUp(Object* npc, float seconds) {
    Person* p = whoIs(npc);
    if (!p || !p->street || p->order != Order::Free) return false;
    halt(*p), plan(*p, seconds);
    return true;
}
bool sendOff(Object* npc, Vec3 to) {
    Person* p = whoIs(npc);
    if (!p || !p->street || p->order != Order::Free) return false;
    Street& s = p->life;
    s.stage = Stage::Walking, s.enter = s.sit = false, s.bench = -1, s.tries = 0, s.until = now + 40;
    p->goal = to, p->next = now + 0.5f;
    return goTo(*p, to);
}
std::vector<Object*> wearing(Look look) {
    std::vector<Object*> out;
    for (auto& p : everybody())
        if (p->ready && !p->over && p->spec.look == look && il::alive(p->npc.object)) out.push_back(p->npc.object);
    return out;
}
bool doorway(Vec3 around, float least, float most, Vec3& at) {
    int door = doorNear(around, least, most);
    return door >= 0 && (at = doorList[door].at, true);
}
}
