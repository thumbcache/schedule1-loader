#include "bar.hpp"
#include "defence.hpp"
#include "defence_gear.hpp"
#include "il2cpp.hpp"
#include "models.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <cmath>
#include <map>

namespace bar {
using defence::empty, defence::transformOf, defence::unity, defence::destroy;
struct Built { il::Held root, prompt; Counter spot; };
struct Hit { Vec3 at, normal; unsigned face; float distance; float uv[2]; int collider; };

static std::map<int, Built> built;
static il::Held ghostRoot;
static Object* pressed;
static constexpr float reach = 5.5f;

static Vec3 vec(Spot s) { return {s.x, s.y, s.z}; }
static Spot spot(Vec3 v) { return {v.x, v.y, v.z}; }
static float flat(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
static Vec3 look(Object* t, const char* getter) { return t ? il::value(il::call(t, getter), Vec3{}) : Vec3{}; }
static Quat turned(float yaw) { return {0, std::sin(yaw * 0.00872665f), 0, std::cos(yaw * 0.00872665f)}; }

static int solidMask() {
    static int mask;
    if (mask) return mask;
    mask = ~((1 << 2) | (1 << 5));
    for (const char* name : {"Player", "NPC", "Invisible"})
        if (int layer = il::value(il::callStatic(unity("LayerMask"), "NameToLayer", {il::str(name)}), -1); layer >= 0) mask &= ~(1 << layer);
    return mask;
}

static bool ray(Vec3 from, Vec3 way, float far_, Hit& hit) {
    int mask = solidMask(), ignore = 1;
    return il::value(il::callStatic(unity("Physics"), "Raycast", {&from, &way, &hit, &far_, &mask, &ignore}, "Vector3"), false);
}

static std::vector<Object*> owned() {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.Property", "Property"), "OwnedProperties", &all);
    std::vector<Object*> out;
    for (Object* p : il::list(all))
        if (il::alive(p) && !il::isA(p, il::cls("ScheduleOne.Property", "RV"))) out.push_back(p);
    return out;
}
static std::string codeOf(Object* p) { return il::text(il::call(p, "get_PropertyCode")); }
static bool within(Object* p, Vec3 at) { return il::value(il::call(p, "DoBoundsContainPoint", {&at}), false); }

std::string siteAt(Vec3 at) {
    for (Object* p : owned())
        if (within(p, at)) return codeOf(p);
    return "";
}
std::string siteName(const std::string& code) { return defence::nameOf(code); }
bool owns(const std::string& code) {
    auto all = owned();
    return std::any_of(all.begin(), all.end(), [&](Object* p) { return codeOf(p) == code; });
}

static bool inside(const std::string& code, Vec3 at) {
    for (Object* p : owned())
        if (codeOf(p) == code) return within(p, at);
    return false;
}

static float squareTo(Vec3 eye, Vec3 way) {
    static float wall;
    Hit hit{};
    Vec3 level{way.x, 0, way.z};
    float size = std::hypot(level.x, level.z);
    if (size > 0.05f && ray(eye, level * (1 / size), 12, hit) && std::fabs(hit.normal.y) < 0.1f) wall = std::atan2(hit.normal.x, hit.normal.z) * 57.29578f;
    float want = std::atan2(way.x, way.z) * 57.29578f;
    return wall + std::round((want - wall) / 90) * 90;
}

static bool floorUnder(Vec3 at, float slack) {
    Hit hit{};
    return ray(at + Vec3{0, 0.6f, 0}, {0, -1, 0}, 1.2f, hit) && std::fabs(hit.at.y - at.y) < slack && hit.normal.y > 0.95f;
}

static bool blocked(const Counter& c) {
    Vec3 middle = vec(place(c, 0, 0.02f)) + Vec3{0, 0.64f, 0}, half{wide / 2 - 0.02f, 0.54f, deep / 2 + 0.03f};
    Quat turn = turned(c.yaw);
    int mask = solidMask(), ignore = 1;
    auto hits = il::array(il::callStatic(unity("Physics"), "OverlapBox", {&middle, &half, &turn, &mask, &ignore}, "Vector3,Vector3,Quaternion,Int32,QueryTriggerInteraction"));
    return std::any_of(hits.begin(), hits.end(), [](Object* o) { return il::alive(o); });
}

struct Walk { Vec3 at, normal; float distance; int mask, hit; };
static bool walkable(Vec3 wanted, float reach_, Vec3& found) {
    Walk hit{};
    int all = -1;
    if (!il::value(il::callStatic(il::cls("UnityEngine.AI", "NavMesh"), "SamplePosition", {&wanted, &hit, &reach_, &all}), false)) return false;
    return found = hit.at, true;
}

static bool connected(Vec3 from, Vec3 to) {
    static il::Held path;
    if (!path.object) {
        path.set(il::create(il::cls("UnityEngine.AI", "NavMeshPath")));
        il::call(path.object, ".ctor");
    }
    int all = -1;
    bool found = il::value(il::callStatic(il::cls("UnityEngine.AI", "NavMesh"), "CalculatePath", {&from, &to, &all, path.object}, "Vector3,Vector3,Int32"), false);
    return found && il::value(il::call(path.object, "get_status"), 2) == 0;
}

bool pathTo(const Counter& c, Vec3& start) {
    Vec3 seat;
    if (!walkable(vec(seatOf(c, 1)), 0.9f, seat)) return false;
    Vec3 eye = look(transformOf(il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerCamera"))), "get_position");
    float best = -1;
    auto doors = defence::doorsOf(c.site);
    if (doors.empty()) doors.push_back({vec(c.at), {0, 0, 1}});
    for (auto& d : doors)
        for (float away : {30.f, 22.f, 15.f})
            for (float turn : {0.f, 0.8f, -0.8f, 1.6f, -1.6f, 2.4f, -2.4f, 3.1f}) {
                Vec3 way{d.out.x * std::cos(turn) + d.out.z * std::sin(turn), 0, d.out.z * std::cos(turn) - d.out.x * std::sin(turn)}, at;
                if (!walkable(d.at + way * away, 3, at) || inside(c.site, at) || flat(at, d.at) < 9) continue;
                float score = std::min(flat(at, eye), 30.f);
                if (score > best && connected(at, seat)) best = score, start = at;
            }
    return best >= 0;
}

static Check no(Check c, const char* why) { return c.ok = false, c.why = why, c; }

Check aim(const Frame& f, int turns) {
    Check c;
    Object* t = transformOf(f.camera);
    Vec3 eye = look(t, "get_position"), way = look(t, "get_forward");
    Hit hit{};
    if (!ray(eye, way, reach, hit)) hit.at = eye + way * 3;
    else if (hit.normal.y < 0.9f) hit.at = hit.at + hit.normal * (deep / 2 + 0.02f);
    Hit ground{};
    if (!ray(hit.at + Vec3{0, 0.3f, 0}, {0, -1, 0}, 4, ground)) return no(c, "Point at the floor");
    c.spot.at = spot(ground.at), c.spot.yaw = std::fmod(squareTo(eye, way) + (float)turns * 45 + 720, 360.f);
    c.site = siteAt(ground.at + Vec3{0, 0.4f, 0});
    c.spot.site = c.site;
    if (c.site.empty()) return no(c, "Only inside a property you own");
    for (Spot s : outline(c.spot)) {
        if (!inside(c.site, vec(s) + Vec3{0, 0.4f, 0})) return no(c, "It has to stand inside the property");
        if (!floorUnder(vec(s), 0.05f)) return no(c, "The floor is not flat here");
    }
    if (blocked(c.spot)) return no(c, "Something is in the way");
    for (int seat = 0; seat < seats; seat++)
        if (!floorUnder(vec(seatOf(c.spot, seat)), 0.12f)) return no(c, "Guests need room in front of it");
    static Counter tried;
    static bool reachable;
    static DWORD last;
    bool moved = flat(vec(tried.at), vec(c.spot.at)) > 0.1f || tried.yaw != c.spot.yaw || tried.site != c.site;
    if (moved && GetTickCount() - last < 300) return no(c, "Checking the way in");
    if (moved) {
        Vec3 start;
        last = GetTickCount(), tried = c.spot, reachable = pathTo(c.spot, start);
        logf("bar: spot in %s, way for guests %s", c.site.c_str(), reachable ? "ok" : "not found");
    }
    if (!reachable) return no(c, "Guests cannot walk to this spot");
    c.ok = true;
    return c;
}

static void put(Object* object, const Counter& c) {
    Vec3 at = vec(c.at);
    Quat turn = turned(c.yaw);
    il::call(transformOf(object), "set_position", {&at});
    il::call(transformOf(object), "set_rotation", {&turn});
}

static Object* body(Object* parent) {
    Object* pistol = weapons::findDefinition("m1911");
    Object* donor = pistol ? weapons::donorMaterial(il::get<Object*>(pistol, "Equippable", nullptr)) : nullptr;
    Object* mesh = donor ? models::mesh("bar/counter.mesh") : nullptr;
    if (!mesh) return nullptr;
    return models::attach(parent, "leet counter", mesh, {models::material(donor, "bar/walnut.ltex", 1, 1, 1, 0, 0.38f), models::material(donor, "bar/walnut.ltex", 0.62f, 0.6f, 0.58f, 0, 0.72f), defence::paint(0.71f, 0.52f, 0.24f, 0.95f, 0.72f), defence::paint(0.03f, 0.03f, 0.035f, 0, 0.4f), defence::paint(0.6f, 0.61f, 0.63f, 0.95f, 0.65f)}, 0);
}

static Object* add(Object* object, Class* type) { return type ? il::call(object, "AddComponent", {il::typeOf(type)}, "Type") : nullptr; }

static Object* box(Object* object, Vec3 center, Vec3 size) {
    Object* made = add(object, unity("BoxCollider"));
    if (!il::alive(made)) return nullptr;
    il::call(made, "set_center", {&center});
    il::call(made, "set_size", {&size});
    return made;
}

static void walkAround(Object* root) {
    Object* wall = add(root, il::cls("UnityEngine.AI", "NavMeshObstacle"));
    if (!il::alive(wall)) return;
    int shape = 1;
    bool yes = true;
    Vec3 center{0, 0.55f, 0}, size{wide, 1.1f, deep};
    il::call(wall, "set_shape", {&shape});
    il::call(wall, "set_center", {&center});
    il::call(wall, "set_size", {&size});
    il::call(wall, "set_carving", {&yes});
}

static Object* prompt(Object* root) {
    Object* o = empty("leet counter use", transformOf(root));
    bool no = false, yes = true;
    if (!o) return nullptr;
    il::call(o, "SetActive", {&no});
    Object* manager = il::singleton(il::cls("ScheduleOne.Interaction", "InteractionManager"));
    int mask = manager ? il::value(il::call(manager, "get_InteractionMask"), 0) : 0, layer = 0;
    while (layer < 31 && !(mask >> layer & 1)) layer++;
    il::call(o, "set_layer", {&layer});
    Object* area = box(o, {0, 0.56f, -0.02f}, {wide + 0.04f, 1.16f, deep + 0.05f});
    Object* use = add(o, il::cls("ScheduleOne.Interaction", "InteractableObject"));
    if (!area || !il::alive(use)) return nullptr;
    il::call(use, "SetMessage", {il::str("Bar")}, "String");
    il::write(use, "MaxInteractionRange", 2.6f);
    il::setRef(use, "displayLocationCollider", area);
    il::call(o, "SetActive", {&yes});
    return use;
}

static void build(const Counter& c) {
    Built& b = built[c.number];
    b.spot = c;
    b.root.set(empty("leet bar", nullptr));
    if (!b.root.object) return;
    put(b.root.object, c);
    bool shown = body(transformOf(b.root.object)) != nullptr;
    box(b.root.object, {0, 0.54f, 0}, {wide, 1.08f, deep});
    walkAround(b.root.object);
    b.prompt.set(prompt(b.root.object));
    logf("bar: counter %d in %s, model %s, use %s", c.number, c.site.c_str(), shown ? "ok" : "failed", b.prompt.object ? "ok" : "failed");
}

static void tear(Built& b) {
    b.prompt.set(nullptr);
    destroy(b.root);
}

void show(const State& s, Vec3 me, int hidden) {
    std::erase_if(built, [&](auto& one) {
        Built& b = one.second;
        const Counter* c = counterOf(s, one.first);
        bool same = c && c->at.x == b.spot.at.x && c->at.z == b.spot.at.z && c->yaw == b.spot.yaw && one.first != hidden;
        if (same && il::alive(b.root.object) && flat(vec(c->at), me) < 90) return false;
        tear(b);
        return true;
    });
    for (auto& c : s.counters)
        if (c.number != hidden && !built.count(c.number) && flat(vec(c.at), me) < 70) return build(c);
}

void ghost(const Check* c) {
    if (!c) return destroy(ghostRoot);
    if (!il::alive(ghostRoot.object)) {
        ghostRoot.set(empty("leet bar ghost", nullptr));
        if (ghostRoot.object) body(transformOf(ghostRoot.object));
    }
    if (ghostRoot.object) put(ghostRoot.object, c->spot);
}

int usedCounter() {
    Object* manager = il::singleton(il::cls("ScheduleOne.Interaction", "InteractionManager"));
    Object* used = manager ? il::call(manager, "get_InteractedObject") : nullptr;
    if (used == pressed) return 0;
    pressed = used;
    for (auto& [number, b] : built)
        if (used && used == b.prompt.object) return number;
    return 0;
}

void hideAll() {
    for (auto& [number, b] : built) tear(b);
    built.clear();
    destroy(ghostRoot);
    pressed = nullptr;
}
}
