#include "npcs_internal.hpp"
#include <algorithm>

namespace npcs {
float now;
Vec3 watcher;
static std::vector<std::unique_ptr<Person>> people;
static Id lastId;

std::vector<std::unique_ptr<Person>>& everybody() { return people; }

Person* find(Id id) {
    for (auto& p : people)
        if (p->id == id && !p->dropped) return p.get();
    return nullptr;
}

static std::string cleanName(const std::string& name) {
    std::string out;
    for (char c : name)
        if (out.size() < 32 && (isalpha((unsigned char)c) || c == ' ' || c == '.' || c == '\'' || c == '-')) out += c;
    return out;
}

Person& add(const Spec& spec, bool street) {
    auto p = std::make_unique<Person>();
    p->id = ++lastId, p->spec = settled(spec), p->street = street;
    p->order = street ? Order::Free : Order::Wait;
    people.push_back(std::move(p));
    return *people.back();
}

void finish(Person& p, End how) {
    if (p.over) return;
    p.over = true;
    auto endings = std::move(p.endings);
    p.endings.clear();
    for (auto& ending : endings) ending(how);
}

void drop(Person& p) { p.dropped = true; }

Object* part(Person& p, const char* getter) {
    Object* o = il::call(p.npc.object, getter);
    return il::alive(o) ? o : nullptr;
}
Object* behaviours(Person& p) { return part(p, "get_Behaviour"); }

Vec3 spot(Object* component) { return il::value(il::call(il::call(component, "get_transform"), "get_position"), Vec3{}); }
float flat(Vec3 a, Vec3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z)); }

std::vector<Object*> players() {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &all);
    std::vector<Object*> out;
    for (Object* p : il::list(all))
        if (il::alive(p)) out.push_back(p);
    return out;
}

Object* nearestPlayer(Vec3 to, float* distance) {
    Object* best = nullptr;
    float least = 1e9f;
    for (Object* p : players())
        if (float d = flat(spot(p), to); d < least) least = d, best = p;
    if (distance) *distance = least;
    return best;
}

bool ready();

Id spawn(const Spec& spec) {
    if (!ready() || people.size() >= 80) return 0;
    Spec clean = spec;
    clean.name = cleanName(spec.name);
    return add(clean, false).id;
}
void remove(Id id) {
    if (Person* p = find(id)) drop(*p);
}
bool exists(Id id) { return find(id) != nullptr; }
bool arrived(Id id) {
    Person* p = find(id);
    return p && p->arrived;
}
Vec3 placeOf(Id id) {
    Person* p = find(id);
    if (!p) return {};
    return p->ready && il::alive(p->npc.object) ? spot(p->npc.object) : p->spec.place;
}
Object* object(Id id) {
    Person* p = find(id);
    return p && p->ready ? p->npc.object : nullptr;
}

static bool give(Id id, Order order, Object* target = nullptr) {
    Person* p = find(id);
    if (!p || p->over) return false;
    if (p->ready && !p->street && p->named < 0) stopAct(*p);
    p->order = order, p->sent = p->arrived = false, p->next = 0, p->stuck = 0, p->moved = now;
    p->target.set(target), p->chosen = target != nullptr;
    return true;
}
bool wait(Id id) { return give(id, Order::Wait); }
bool walk(Id id, Vec3 to, bool run) {
    if (!give(id, Order::Walk)) return false;
    Person* p = find(id);
    p->goal = to, p->running = run;
    return true;
}
bool follow(Id id, Object* target) { return give(id, Order::Follow, target); }
bool flee(Id id) { return give(id, Order::Flee); }
bool fight(Id id, Object* target) { return give(id, Order::Fight, target); }
bool leave(Id id) { return give(id, Order::Leave); }
bool act(Id id, const std::string& what, Vec3 at, float yaw) {
    Person* p = find(id);
    if (!p || !p->ready || !give(id, Order::Wait)) return false;
    p->sent = true;
    float turn = yaw * 0.01745329f;
    return startAct(*p, what.c_str(), at, {std::sin(turn), 0, std::cos(turn)}, -1);
}

void whenOver(Id id, std::function<void(End)> done) {
    if (Person* p = find(id); p && !p->over && done) p->endings.push_back(std::move(done));
}
}
