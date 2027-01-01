#include "npcs_internal.hpp"
#include <algorithm>

namespace npcs {
struct Body { il::Held npc; bool used = false; };
static std::vector<std::unique_ptr<Body>> bodies;
static bool failed;
bool bodiesWork() { return !failed; }

static Class* cObject() { return il::cls("UnityEngine", "Object"); }
static Object* manager() { return il::singleton(il::cls("ScheduleOne.SpecialCustomers", "SpecialCustomerManager")); }

static void show(Object* npc, bool on) { il::call(il::call(npc, "get_gameObject"), "SetActive", {&on}); }

static Object* build() {
    Object* owner = manager();
    Object* prefab = owner ? il::get<Object*>(owner, "_standardPrefab", nullptr) : nullptr;
    Object* room = owner ? il::get<Object*>(owner, "_npcContainer", nullptr) : nullptr;
    if (!il::alive(prefab) || !il::alive(room)) return nullptr;
    Object* npc = il::callStatic(cObject(), "Instantiate", {prefab, room}, "Object,Transform");
    if (!il::alive(npc)) return nullptr;
    Object* fresh = il::callStatic(il::cls("", "GUIDManager"), "GenerateUniqueGUID");
    if (fresh) il::call(npc, "SetGUID", {il::unbox(fresh)});
    int scene = 0;
    bool sent = false;
    il::call(owner, "Spawn", {il::call(npc, "get_gameObject"), nullptr, &scene}, "GameObject", &sent);
    if (sent && il::value(il::call(npc, "get_IsSpawned"), false)) return npc;
    il::callStatic(cObject(), "Destroy", {il::call(npc, "get_gameObject")}, "Object");
    return nullptr;
}

bool prepareBodies(int wanted) {
    if (failed || (int)bodies.size() >= wanted) return !failed;
    Object* npc = build();
    if (!npc) {
        failed = manager() != nullptr;
        if (failed) logf("npcs: a person could not be made, the town stays as it was");
        return false;
    }
    show(npc, false);
    bodies.push_back(std::make_unique<Body>());
    bodies.back()->npc.set(npc);
    if (bodies.size() == 1) logf("npcs: first person made and shared by the game, network number %d", il::value(il::call(npc, "get_ObjectId"), -1));
    return true;
}

static Body* spare() {
    for (auto& b : bodies)
        if (!b->used && il::alive(b->npc.object)) return b.get();
    return nullptr;
}

static void nameIt(Person& p) {
    il::setRef(p.npc.object, "<FirstName>k__BackingField", il::str(p.spec.name));
    il::setRef(p.npc.object, "<LastName>k__BackingField", il::str(""));
}

static bool dressIt(Person& p) {
    Object* data = dressed(p);
    bool ok = false;
    if (data) il::call(p.npc.object, "InitializeNPC", {data}, nullptr, &ok);
    if (ok) nameIt(p);
    return ok;
}

bool embody(Person& p) {
    static int bad;
    Body* body = failed ? nullptr : spare();
    if (!body) return false;
    p.npc.set(body->npc.object);
    show(p.npc.object, true);
    Quat turn{0, std::sin(p.spec.yaw * 0.00872665f), 0, std::cos(p.spec.yaw * 0.00872665f)};
    il::call(part(p, "get_Movement"), "Warp", {&p.spec.place, &turn}, "Vector3");
    body->used = true, p.born = now;
    if (dressIt(p)) return p.ready = true, bad = 0, true;
    if (++bad >= 5) bad = 0, failed = true, logf("npcs: people could not be dressed, no more are added");
    release(p);
    return false;
}

static void clearBody(Object* npc) {
    bool ok = false;
    il::call(npc, "DeinitializeNPC", {}, nullptr, &ok);
    show(npc, false);
}

static void dropLooks(Person& p) {
    for (il::Held* made : {&p.appearance, &p.outfit}) {
        if (il::alive(made->object)) il::callStatic(cObject(), "Destroy", {made->object}, "Object");
        made->set(nullptr);
    }
}

void release(Person& p) {
    Object* npc = p.npc.object;
    if (il::alive(npc)) {
        if (il::value(il::call(npc, "get_IsInVehicle"), false)) il::call(npc, "ExitVehicle");
        if (p.ready) stopAct(p), standUp(p), fullDetail(p);
        clearBody(npc);
    }
    for (auto& b : bodies)
        if (b->npc.object == npc) b->used = false;
    p.npc.set(nullptr), p.target.set(nullptr);
    p.ready = false;
    dropLooks(p);
}

void dropBodies(bool alive) {
    Object* owner = alive ? manager() : nullptr;
    for (auto& b : bodies) {
        int64_t usual[2] = {};
        if (owner && il::alive(b->npc.object)) il::call(owner, "Despawn", {il::call(b->npc.object, "get_gameObject"), usual}, "GameObject");
        b->npc.set(nullptr);
    }
    bodies.clear();
    if (!alive) failed = false;
}

static constexpr const char* peopleKey = "leet.people";
static constexpr const char* peopleVersion = "4";
static uint64_t lobbyId() {
    Object* l = il::singleton(il::cls("ScheduleOne.Networking", "Lobby"));
    return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0;
}
static Class* cLobbies() { return il::cls("Steamworks", "SteamMatchmaking"); }

static bool hasIt(uint64_t lobby, uint64_t who) {
    return il::text(il::callStatic(cLobbies(), "GetLobbyMemberData", {&lobby, &who, il::str(peopleKey)})) == peopleVersion;
}

void shareMine() {
    uint64_t lobby = lobbyId(), me = lobby ? il::value(il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID"), uint64_t(0)) : 0;
    if (me && !hasIt(lobby, me)) il::callStatic(cLobbies(), "SetLobbyMemberData", {&lobby, il::str(peopleKey), il::str(peopleVersion)});
}

bool everyoneHasIt() {
    uint64_t lobby = lobbyId();
    int count = lobby ? il::value(il::callStatic(cLobbies(), "GetNumLobbyMembers", {&lobby}), 0) : 1;
    if ((int)players().size() > count) return false;
    if (!lobby) return true;
    for (int i = 0; i < count; i++) {
        uint64_t who = il::value(il::callStatic(cLobbies(), "GetLobbyMemberByIndex", {&lobby, &i}), uint64_t(0));
        if (!who || !hasIt(lobby, who)) return false;
    }
    return true;
}

static std::string published;

void publish() {
    static uint64_t last;
    uint64_t lobby = lobbyId();
    if (lobby != last) last = lobby, published = "?";
    if (!lobby) return;
    std::string text = std::string(peopleVersion) + ";";
    for (auto& p : everybody()) {
        if (!p->ready || !il::alive(p->npc.object)) continue;
        char one[160];
        snprintf(one, sizeof one, "%d,%u,%u,%d,%d,%d,%d,%s;", il::value(il::call(p->npc.object, "get_ObjectId"), -1), p->id, p->spec.seed, (int)p->spec.look, (int)p->spec.sex, p->life.stage == Stage::Sitting, p->named, p->spec.name.c_str());
        if (text.size() + strlen(one) > 6000) break;
        text += one;
    }
    if (text == published) return;
    if (il::value(il::callStatic(cLobbies(), "SetLobbyData", {&lobby, il::str(peopleKey), il::str(text)}), false)) published = text;
}

struct Told { int object, look, sex, seated, named; uint32_t id, seed; std::string name; };

static std::vector<Told> parse(const std::string& text) {
    std::vector<Told> out;
    if (text.size() > 6200 || text.rfind(std::string(peopleVersion) + ";", 0) != 0) return out;
    for (size_t at = 2, end; (end = text.find(';', at)) != std::string::npos && out.size() < 80; at = end + 1) {
        Told t;
        char name[48] = {};
        std::string one = text.substr(at, end - at);
        if (sscanf(one.c_str(), "%d,%u,%u,%d,%d,%d,%d,%40[A-Za-z .'-]", &t.object, &t.id, &t.seed, &t.look, &t.sex, &t.seated, &t.named, name) != 8) continue;
        if (t.object < 0 || !t.id || !t.seed || t.look <= 0 || t.look >= (int)Look::Count || t.sex < 1 || t.sex > 2 || t.named < -1 || t.named >= (int)cast().size()) continue;
        t.name = name;
        out.push_back(t);
    }
    return out;
}

static Object* bodyByNumber(int number) {
    Object* owner = manager();
    Object* room = owner ? il::get<Object*>(owner, "_standardPrefab", nullptr) : nullptr;
    if (!il::alive(room)) return nullptr;
    static std::vector<il::Held> seen;
    static DWORD looked;
    for (auto& h : seen)
        if (il::alive(h.object) && il::value(il::call(h.object, "get_ObjectId"), -1) == number) return h.object;
    if (GetTickCount() - looked < 4000) return nullptr;
    looked = GetTickCount();
    for (auto& h : seen) h.set(nullptr);
    seen.clear();
    bool hidden = true;
    int unsorted = 0;
    for (Object* o : il::array(il::callStatic(cObject(), "FindObjectsByType", {il::typeOf(il::classOf(room)), &hidden, &unsorted}, "Type,FindObjectsInactive,FindObjectsSortMode")))
        seen.emplace_back(), seen.back().set(o);
    return nullptr;
}

static void adopt(const Told& t) {
    Object* npc = bodyByNumber(t.object);
    if (!npc) return;
    Spec spec;
    spec.name = t.name, spec.seed = t.seed, spec.look = (Look)t.look, spec.sex = (Sex)t.sex;
    auto p = std::make_unique<Person>();
    p->id = t.id, p->spec = spec, p->named = t.named;
    p->npc.set(npc);
    show(npc, true);
    if (!dressIt(*p)) return dropLooks(*p), p->npc.set(nullptr);
    p->ready = true, p->born = now;
    everybody().push_back(std::move(p));
}

static void seat(Person& p, bool wanted) {
    if (wanted == (p.life.stage == Stage::Sitting)) return;
    if (!wanted) return p.life.stage = Stage::Plan, standUp(p);
    Vec3 at = spot(p.npc.object);
    for (auto& b : benches())
        if (flat(b.at, at) < 2 && !il::value(il::call(b.seat.object, "get_IsOccupied"), true)) return p.life.stage = Stage::Sitting, sitOn(p, b);
}

void mirror() {
    uint64_t lobby = lobbyId();
    auto told = parse(lobby ? il::text(il::callStatic(cLobbies(), "GetLobbyData", {&lobby, il::str(peopleKey)})) : "");
    std::erase_if(everybody(), [&](auto& p) {
        bool kept = il::alive(p->npc.object) && std::any_of(told.begin(), told.end(), [&](const Told& t) { return t.id == p->id; });
        if (!kept) release(*p);
        return !kept;
    });
    int budget = 2;
    for (auto& t : told) {
        if (Person* p = find(t.id)) seat(*p, t.seated), ease(*p);
        else if (budget-- > 0) adopt(t);
    }
}
}
