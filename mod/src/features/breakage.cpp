#include "breakage.hpp"
#include "breakage_core.hpp"
#include "camera_cast.hpp"
#include "exhaust.hpp"
#include "garage.hpp"
#include "insides_core.hpp"
#include "insides_world.hpp"
#include "glass_break.hpp"
#include "models.hpp"
#include "module.hpp"
#include "places_build.hpp"
#include "raid_road.hpp"
#include "robbery.hpp"
#include "sparks.hpp"
#include "style.hpp"
#include "wire.hpp"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <cstring>
#include <map>
#include <memory>
#include <utility>

namespace breakage {
struct Hole { il::Held mesh; int part = 0; std::vector<int> corners; };
struct Spot { std::vector<std::unique_ptr<Hole>> holes; il::Held node; std::vector<std::unique_ptr<il::Held>> hidden, standing; int hits = 0; float again = 0; bool down = false, never = false; };
struct Chunk { il::Held object, body; float age = 0; bool settled = false; };
struct Blow { int who; V at, way; float strength; };
static auto& kinds = *new std::vector<Kind>;
static auto& all = *new std::vector<Thing>;
static auto& spots = *new std::vector<std::unique_ptr<Spot>>;
static auto& chunks = *new std::vector<std::unique_ptr<Chunk>>;
static auto& blows = *new std::vector<Blow>;
static auto& close_ = *new std::vector<int>;
static auto& broken = *new std::set<int>;
static auto& wire = *new Wire("broken");
static std::atomic<bool> on{true}, dirty{false};
static bool read_, inWorld, hosting;
static size_t turn_;
static int day = -1;
static float beat, slow;
struct Jet { V at; float left; };
static auto& jets = *new std::vector<Jet>;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Vec3 vec(V v) { return {v.x, v.y, v.z}; }
static V v3(Vec3 v) { return {v.x, v.y, v.z}; }
static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-breakage.ini"; }
static void load() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);)
        if (line.rfind("on=", 0) == 0) on = line != "on=0";
}
static void save() { std::ofstream(file()) << "on=" << on << '\n'; }

static void settle(Thing& t, const places::Place& p) {
    float best = 0.75f;
    for (size_t i = 0; t.path.ends_with("|lampglass") && i < p.lamps.size(); i++)
        if (float d = use::length(V{p.lamps[i].at.x, p.lamps[i].at.y, p.lamps[i].at.z} - t.at); d < best) best = d, t.lamp = (int)i;
    for (size_t i = 0; i < p.solids.size(); i++) {
        auto& s = p.solids[i];
        bool level = s.at.y - s.size.y / 2 < t.at.y + t.box.y / 2 && s.at.y + s.size.y / 2 > t.at.y - t.box.y / 2;
        if (level && s.size.y < 1.5f && std::fabs(s.at.x - t.at.x) < 0.25f && std::fabs(s.at.z - t.at.z) < 0.25f && s.size.x < t.box.x + 0.35f && s.size.z < t.box.z + 0.35f) t.solid = (int)i;
    }
}
static V middleOf(const Thing& t) {
    if (t.room < 0) return t.at;
    places::Spot w = places::toWorld(insides::rooms()[(size_t)t.room].place, {t.at.x, t.at.y, t.at.z});
    return {w.x, w.y, w.z};
}

static void files() {
    if (std::exchange(read_, true)) return;
    auto folder = std::filesystem::path(gameDir()) / L"leet-assets" / L"break";
    std::error_code bad;
    for (auto& e : std::filesystem::directory_iterator(folder, bad)) {
        if (e.path().extension() != L".txt" || e.path().stem() == L"street" || e.path().stem() == L"rooms") continue;
        std::ifstream in(e.path());
        if (Kind k; parse(in, k)) kinds.push_back(k);
    }
    std::ifstream in(folder / L"street.txt");
    all = things(in, kinds);
    int town = (int)all.size();
    std::ifstream rooms(folder / L"rooms.txt");
    for (auto& t : indoors(rooms, kinds)) {
        std::string mesh = "insides/" + t.path.substr(0, t.path.find('|')) + ".mesh";
        auto& list = insides::rooms();
        for (size_t i = 0; i < list.size(); i++)
            if (!list[i].place.levels.empty() && list[i].place.levels[0].mesh == mesh) t.room = (int)i;
        if (t.room < 0) t.kind = -1;
        else settle(t, list[(size_t)t.room].place);
        all.push_back(t);
    }
    logf("breakage: %d kinds, %d things in town, %d in rooms", (int)kinds.size(), town, (int)all.size() - town);
}

static Object* up(Object* t) { return il::alive(t) ? il::call(t, "get_parent") : nullptr; }
static Object* objectOf(Object* t) { return il::alive(t) ? il::call(t, "get_gameObject") : nullptr; }
static Object* above(Object* o, Class* kind) {
    bool hidden = true;
    Object* found = kind && il::alive(o) ? il::call(o, "GetComponentInParent", {il::typeOf(kind), &hidden}, "Type,Boolean") : nullptr;
    return il::alive(found) ? found : nullptr;
}

static Object* lookUp(const Thing& t) {
    Object* o = il::callStatic(unity("GameObject"), "Find", {il::str(t.path)}, "String");
    if (!il::alive(o)) return nullptr;
    auto right = [&](Object* node) { Vec3 at = road::spotOf(node); return std::fabs(at.y - t.at.y) < 2.5f && road::flat(at, vec(t.at)) < 1.6f; };
    if (right(o)) return o;
    std::string tail;
    Object* step = camera::transformOf(o);
    for (int k = 0; k < 4 && il::alive(step); k++) {
        tail = il::text(il::call(step, "get_name")) + (tail.empty() ? "" : "/" + tail);
        Object* parent = up(step);
        int count = il::alive(parent) ? il::value(il::call(parent, "get_childCount"), 0) : 0;
        std::string first = tail.substr(0, tail.find('/')), rest = first.size() < tail.size() ? tail.substr(first.size() + 1) : "";
        for (int i = 0; i < count && i < 400; i++) {
            Object* child = il::call(parent, "GetChild", {&i});
            if (!il::alive(child) || il::text(il::call(child, "get_name")) != first) continue;
            Object* deep = rest.empty() ? child : il::call(child, "Find", {il::str(rest)}, "String");
            if (il::alive(deep) && right(deep)) return objectOf(deep);
        }
        step = parent;
    }
    return nullptr;
}

static bool needed(Object* node) {
    for (Class* c : {il::cls("ScheduleOne.Economy", "DeadDrop"), il::cls("ScheduleOne.Storage", "StorageEntity"), il::cls("ScheduleOne.EntityFramework", "BuildableItem")})
        if (above(node, c)) return true;
    return false;
}
static bool busy(Object* node) {
    if (Object* seat = above(node, il::cls("ScheduleOne.AvatarFramework.Animation", "AvatarSeat")); seat && il::value(il::call(seat, "get_IsOccupied"), false)) return true;
    if (above(node, il::cls("ScheduleOne.Calling", "PayPhone"))) {
        Object* calls = il::singleton(il::cls("ScheduleOne.Calling", "CallManager"));
        return calls && il::alive(il::get<Object*>(calls, "<QueuedCallData>k__BackingField", nullptr));
    }
    return false;
}

static Pose poseOf(Object* node) {
    Object* t = camera::transformOf(node);
    auto point = [&](Vec3 in) { return v3(il::value(il::call(t, "TransformPoint", {&in}, "Vector3"), Vec3{})); };
    V at = point({});
    return {at, point({1, 0, 0}) - at, point({0, 1, 0}) - at, point({0, 0, 1}) - at};
}
static Object* nodeOf(int i) {
    Spot& s = *spots[(size_t)i];
    return s.never || !il::alive(s.node.object) ? nullptr : s.node.object;
}

static bool stands(int i) {
    const Thing& t = all[(size_t)i];
    return t.kind >= 0 && (t.room >= 0 ? insides::standing(t.room) : nodeOf(i) != nullptr);
}
static Pose poseAt(int i) {
    const Thing& t = all[(size_t)i];
    const Kind& k = kinds[(size_t)t.kind];
    if (t.room < 0) return fitted(poseOf(nodeOf(i)), k.fit);
    Pose in = inBox(t, k.size);
    auto world = [&](V v) { places::Spot w = places::toWorld(insides::rooms()[(size_t)t.room].place, {v.x, v.y, v.z}); return V{w.x, w.y, w.z}; };
    V at = world(in.at);
    return {at, world(in.at + in.x) - at, world(in.at + in.y) - at, world(in.at + in.z) - at};
}
static V sizeAt(int i) {
    const Thing& t = all[(size_t)i];
    V size = kinds[(size_t)t.kind].size;
    if (t.room < 0) return size;
    float a = std::fabs(std::sin(t.yaw * 0.01745329f));
    Pose in = inBox(t, size);
    return {(a > 0.7f ? t.box.z : t.box.x) / use::length(in.x), t.box.y / use::length(in.y), (a > 0.7f ? t.box.x : t.box.z) / use::length(in.z)};
}

static const std::vector<V>& pointsOf(Object* mesh) {
    static auto& kept = *new std::map<Object*, std::vector<V>>;
    auto [it, fresh] = kept.try_emplace(mesh);
    Object* list = fresh ? il::call(mesh, "get_vertices") : nullptr;
    if (list) {
        size_t n = (size_t)il::value(il::call(mesh, "get_vertexCount"), 0);
        it->second.resize(n);
        static_assert(sizeof(V) == 12);
        memcpy((void*)it->second.data(), (char*)list + 0x20, n * 12);
    }
    return it->second;
}
static std::vector<int> cornersOf(Object* mesh, int part) {
    Object* list = il::call(mesh, "GetTriangles", {&part}, "Int32");
    size_t n = list ? *(size_t*)((char*)list + 0x18) : 0;
    std::vector<int> out(n);
    if (n) memcpy(out.data(), (char*)list + 0x20, n * 4);
    return out;
}
static bool giveCorners(Object* mesh, int part, const std::vector<int>& corners) {
    Object* list = il::newArray(il::cls("System", "Int32"), corners.size());
    bool bounds = false, ok = false;
    if (!list) return false;
    if (!corners.empty()) memcpy((char*)list + 0x20, corners.data(), corners.size() * 4);
    il::call(mesh, "SetTriangles", {list, &part, &bounds}, "Int32[],Int32,Boolean", &ok);
    return ok;
}
static void carveOut(Spot& s, const Thing& t) {
    for (auto& level : insides::rooms()[(size_t)t.room].place.levels) {
        Object* mesh = models::mesh(level.mesh);
        if (!il::alive(mesh)) continue;
        auto& points = pointsOf(mesh);
        int parts = il::value(il::call(mesh, "get_subMeshCount"), 0), gone = 0;
        for (int i = 0; i < parts; i++) {
            auto corners = cornersOf(mesh, i);
            auto out = cutOut(points, corners, t.at, t.box);
            if (out.empty() || !giveCorners(mesh, i, corners)) continue;
            auto& h = s.holes.emplace_back(std::make_unique<Hole>());
            h->mesh.set(mesh), h->part = i, gone += (int)out.size() / 3, h->corners = std::move(out);
        }
        if (&level == &insides::rooms()[(size_t)t.room].place.levels[0] && gone != t.triangles) logf("breakage: %s took %d faces, %d expected", t.path.c_str(), gone, t.triangles);
    }
    insides::smashed(t.room, t.lamp, t.solid, true);
}
static void fillIn(Spot& s) {
    for (auto& h : s.holes) {
        if (il::alive(h->mesh.object)) {
            auto corners = cornersOf(h->mesh.object, h->part);
            corners.insert(corners.end(), h->corners.begin(), h->corners.end());
            giveCorners(h->mesh.object, h->part, corners);
        }
        h->mesh.set(nullptr);
    }
    s.holes.clear();
}

static void hide(Spot& s, Object* part) {
    bool off = false;
    if (!il::alive(part) || !il::value(il::call(part, "get_enabled"), false)) return;
    il::call(part, "set_enabled", {&off});
    s.hidden.emplace_back(std::make_unique<il::Held>())->set(part);
}
static void takeAway(Spot& s, V size) {
    Object *node = camera::transformOf(s.node.object), *root = objectOf(up(node));
    if (!il::alive(root)) return;
    for (const char* kind : {"Renderer", "Collider", "Light"})
        for (Object* part : il::under(root, unity(kind))) hide(s, part);
    Object* step = up(node);
    struct Box { Vec3 middle, half; };
    for (int k = 0; k < 2 && il::alive(step = up(step)); k++)
        if (Object* c = il::call(step, "GetComponent", {il::typeOf(unity("Collider"))}, "Type"); il::alive(c)) {
            Box b = il::value(il::call(c, "get_bounds"), Box{});
            float mine = std::max({size.x, size.y, size.z}), its = 2 * std::max({b.half.x, b.half.y, b.half.z});
            if (its < mine * 1.7f && its > mine * 0.4f) hide(s, c);
        }
}

static void dropChunk(Chunk& c) {
    if (il::alive(c.object.object)) il::callStatic(unity("Object"), "Destroy", {c.object.object}, "Object");
    c.object.set(nullptr), c.body.set(nullptr);
}
static Object* put(const Kind& k, const Piece& p, const Pose& pose) {
    std::vector<Object*> paints;
    for (auto& n : p.paints) {
        Object* m = n == "clear" ? panes::look(panes::Clear) : places::paint(n);
        if (!il::alive(m)) return nullptr;
        paints.push_back(m);
    }
    Object* mesh = models::mesh(p.mesh);
    Object* o = mesh ? models::attach(nullptr, "leet broken " + k.name, mesh, paints, 0) : nullptr;
    if (!il::alive(o)) return nullptr;
    V at = to(pose, p.at);
    Vec3 where = vec(at), ahead = vec(pose.z), high = vec(pose.y), scale{use::length(pose.x), use::length(pose.y), use::length(pose.z)}, size = vec(p.size);
    Quat turn = il::value(il::callStatic(unity("Quaternion"), "LookRotation", {&ahead, &high}, "Vector3,Vector3"), Quat{0, 0, 0, 1});
    Object* t = camera::transformOf(o);
    il::call(t, "SetPositionAndRotation", {&where, &turn}), il::call(t, "set_localScale", {&scale});
    Object* box = il::call(o, "AddComponent", {il::typeOf(unity("BoxCollider"))}, "Type");
    size = {std::max(size.x * 0.9f, 0.01f), std::max(size.y * 0.9f, 0.01f), std::max(size.z * 0.9f, 0.01f)};
    if (il::alive(box)) il::call(box, "set_size", {&size});
    return o;
}

static void hear(const Kind& k, V at, bool whole) {
    Vec3 w = vec(at);
    robbery::Spot s{at.x, at.y, at.z};
    if (k.sound == "wood") panes::play(whole ? panes::Noise::Splinter : panes::Noise::Thump, w, 1);
    else if (k.sound == "glass" || k.sound == "ceramic") panes::play(whole ? panes::Noise::Small : panes::Noise::Crack, w, 0.9f);
    else if (k.sound == "card") panes::play(panes::Noise::Rip, w, whole ? 0.9f : 0.5f);
    else if (k.sound == "metal") panes::play(panes::Noise::Thump, w, 1), robbery::noise(robbery::Noise::Rattle, s, whole ? 1 : 0.6f);
    else panes::play(panes::Noise::Crunch, w, whole ? 0.9f : 0.5f);
}

static void spill(const Kind& k, V at, bool mine) {
    if (k.inside == "sparks") sparks::burst(at, {0, 1, 0}, 30);
    if (k.inside == "water") jets.push_back({at, 45});
    if (k.inside == "splinters" || k.inside == "earth") exhaust::dust(at.x, at.y, at.z, 0, 1, 0, 0.6f);
    if (k.inside == "coins" && mine && robbery::pocket(5 + rand() % 21)) robbery::noise(robbery::Noise::Coins, {at.x, at.y, at.z}, 1);
}

static void shatter(int i, V at, V way, float strength, bool burst, bool mine) {
    Spot& s = *spots[(size_t)i];
    if (s.down || !stands(i)) return;
    const Thing& t = all[(size_t)i];
    const Kind& k = kinds[(size_t)t.kind];
    Pose whole = poseAt(i);
    V size = sizeAt(i);
    s.down = true;
    if (t.room >= 0) carveOut(s, t);
    else takeAway(s, k.size * t.size);
    for (V off : copies(t, k.size)) for (auto& p : k.pieces) {
        if (!p.stays && !burst) continue;
        Pose pose = whole;
        if (t.room >= 0) {
            Thing moved = t;
            moved.at = t.at + off, pose.at = pose.at + middleOf(moved) - middleOf(t);
        }
        Object* o = put(k, p, pose);
        if (!o) continue;
        if (p.stays) { s.standing.emplace_back(std::make_unique<il::Held>())->set(o); continue; }
        auto& c = chunks.emplace_back(std::make_unique<Chunk>());
        c->object.set(o);
        Object* body = il::call(o, "AddComponent", {il::typeOf(unity("Rigidbody"))}, "Type");
        if (!il::alive(body)) continue;
        c->body.set(body);
        float mass = p.mass, drag = 0.6f;
        V speed = thrown(to(pose, p.at), at, way, strength, (unsigned)rand() * 2654435761u);
        Vec3 go = vec(speed), spin{(float)(rand() % 7 - 3), (float)(rand() % 7 - 3), (float)(rand() % 7 - 3)};
        il::call(body, "set_mass", {&mass}), il::call(body, "set_angularDrag", {&drag}), il::call(body, "set_velocity", {&go}), il::call(body, "set_angularVelocity", {&spin});
    }
    while (chunks.size() > (size_t)mostPieces) dropChunk(*chunks.front()), chunks.erase(chunks.begin());
    if (burst) hear(k, at, true), spill(k, to(whole, {0, size.y * 0.3f, 0}), mine);
}
static void mend(int i) {
    Spot& s = *spots[(size_t)i];
    const Thing& t = all[(size_t)i];
    bool yes = true;
    fillIn(s);
    if (t.room >= 0) insides::smashed(t.room, t.lamp, t.solid, false);
    for (auto& h : s.hidden)
        if (il::alive(h->object)) il::call(h->object, "set_enabled", {&yes});
    for (auto& h : s.standing)
        if (il::alive(h->object)) il::callStatic(unity("Object"), "Destroy", {h->object}, "Object");
    for (auto* list : {&s.hidden, &s.standing}) {
        for (auto& h : *list) h->set(nullptr);
        list->clear();
    }
    s.down = false, s.hits = 0;
}

static int aimedAt(V from, V way, float range, float& away) {
    int best = -1;
    away = range;
    for (int i : close_) {
        if (spots[(size_t)i]->down || !stands(i)) continue;
        if (float d = 0; hit(poseAt(i), sizeAt(i), from, way, away, d)) away = d, best = i;
    }
    if (best < 0) return -1;
    camera::Hit wall = camera::ray(from, way, away + 0.1f, camera::SolidAim);
    return wall.any && wall.distance < away - 0.25f ? -1 : best;
}
static void blow(int i, V at, V way, float strength) {
    if (blows.size() < 24) blows.push_back({i, at, way, strength});
}
void shot(V from, V way, float range) {
    if (!on || !inWorld) return;
    way = use::unit(way);
    float away = 0;
    if (int i = aimedAt(from, way, std::min(range, 60.f), away); i >= 0) blow(i, from + way * away, way, 1);
}
bool swung(V from, V way, float range, float strength) {
    if (!on || !inWorld) return false;
    way = use::unit(way);
    float away = 0;
    int i = aimedAt(from, way, range, away);
    if (i < 0) return false;
    return blow(i, from + way * away, way, strength), true;
}

void blast(V at, float radius) {
    if (!on || !inWorld || radius <= 0) return;
    for (int i : close_) {
        if (spots[(size_t)i]->down || !stands(i)) continue;
        Pose pose = poseAt(i);
        V size = sizeAt(i);
        if (!touches(pose, size, at, radius)) continue;
        V middle = to(pose, {0, size.y / 2, 0}), out = middle - at;
        blow(i, at, use::length(out) > 0.05f ? use::unit(out) : V{0, 1, 0}, std::clamp(6 - 3.5f * use::length(out) / radius, 2.5f, 6.f));
    }
}

static void take(const Blow& b) {
    Spot& s = *spots[(size_t)b.who];
    if (s.down || !stands(b.who) || (all[(size_t)b.who].room < 0 && busy(nodeOf(b.who)))) return;
    const Kind& k = kinds[(size_t)all[(size_t)b.who].kind];
    s.hits += hitsOf(b.strength);
    if (s.hits < k.hits) return hear(k, b.at, false);
    shatter(b.who, b.at, b.way, b.strength, true, true);
    broken.insert(b.who);
    logf("breakage: a %s is broken", k.name.c_str());
    if (!hosting) wire.ask(std::to_string(b.who));
}

static void cars() {
    if (close_.empty()) return;
    for (Object* car : garage::vehicles()) {
        float speed = road::speedOf(car) / 3.6f;
        if (speed < 5) continue;
        Object *t = camera::transformOf(car), *body = il::get<Object*>(car, "Rb", nullptr);
        if (!il::alive(body)) continue;
        V way = v3(il::value(il::call(body, "get_velocity"), Vec3{})), at = v3(road::spotOf(car)) + V{0, 0.5f, 0};
        if (use::length(way) < 4) way = camera::vec(t, "get_forward") * speed;
        V ahead = use::unit(way);
        for (int i : close_) {
            Object* node = nodeOf(i);
            if (all[(size_t)i].room >= 0 || !node || spots[(size_t)i]->down || use::length(all[(size_t)i].at - at) > 6 + speed * 0.1f) continue;
            const Kind& k = kinds[(size_t)all[(size_t)i].kind];
            Pose pose = fitted(poseOf(node), k.fit);
            for (float reach : {1.4f, 2.2f + speed * 0.06f})
                if (touches(pose, k.size, at + ahead * reach, 1.05f)) { blow(i, at + ahead * reach, ahead, std::clamp(speed * 0.35f, 2.5f, 6.f)); break; }
        }
    }
}

static void gather(V me) {
    for (int n = 0; n < 40 && !all.empty(); n++) {
        size_t i = turn_++ % all.size();
        Spot& s = *spots[i];
        float away = use::length(middleOf(all[i]) - me);
        bool listed = std::find(close_.begin(), close_.end(), (int)i) != close_.end();
        if (away > 62) { if (listed && !s.down) std::erase(close_, (int)i); continue; }
        if (s.never || all[i].kind < 0) continue;
        if (all[i].room >= 0) {
            if (!insides::standing(all[i].room)) continue;
        } else if (!il::alive(s.node.object)) {
            if (slow < s.again) continue;
            s.again = slow + 4;
            Object* node = lookUp(all[i]);
            if (!node) continue;
            if (needed(node)) { s.never = true; continue; }
            s.node.set(node);
        }
        if (!listed) close_.push_back((int)i);
        if (broken.count((int)i) && !s.down) shatter((int)i, middleOf(all[i]), {0, 0, 0}, 1.5f, away < 45 && day >= 0 && !hosting, false);
        if (!broken.count((int)i) && s.down && away > 35) mend((int)i);
    }
}

static void tick(const Frame& f) {
    if (dirty.exchange(false)) save();
    if (!inWorld || !il::alive(f.player) || f.paused) return;
    files();
    while (spots.size() < all.size()) spots.push_back(std::make_unique<Spot>());
    hosting = f.host, slow += f.dt;
    for (auto& b : std::exchange(blows, {})) take(b);
    if (on) gather(v3(road::spotOf(f.player))), cars();
    for (size_t i = 0; i < chunks.size();) {
        Chunk& c = *chunks[i];
        c.age += f.dt;
        if (c.age > 6 && !std::exchange(c.settled, true)) {
            bool still = true, off = false;
            if (il::alive(c.body.object)) il::call(c.body.object, "set_isKinematic", {&still});
            for (Object* box : il::alive(c.object.object) ? il::under(c.object.object, unity("Collider")) : std::vector<Object*>{}) il::call(box, "set_enabled", {&off});
        }
        if (c.age > 45 && il::alive(c.object.object)) {
            Vec3 at = road::spotOf(c.object.object) + Vec3{0, -0.12f * f.dt, 0};
            il::call(camera::transformOf(c.object.object), "set_position", {&at});
        }
        if (c.age < 49) { i++; continue; }
        dropChunk(c), chunks.erase(chunks.begin() + (long)i);
    }
    static float spray;
    if ((spray += f.dt) > 0.05f) {
        for (auto& j : jets) j.left -= spray, exhaust::dust(j.at.x, j.at.y + (float)(rand() % 12) * 0.1f, j.at.z, 0, 1, 0, 0.25f + std::min(0.5f, j.left * 0.03f));
        std::erase_if(jets, [](auto& j) { return j.left <= 0; }), spray = 0;
    }
    if ((beat += f.dt) < 0.5f) return;
    beat = 0;
    Object* time = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    int now = time ? il::value(il::call(time, "get_ElapsedDays"), 0) : 0;
    if (f.host) {
        if (std::exchange(day, now) != now) broken.clear();
        for (auto& [who, line] : wire.asked())
            if (int i = std::atoi(line.c_str()); i >= 0 && i < (int)all.size() && all[(size_t)i].kind >= 0 && broken.insert(i).second) {
                if (stands(i)) shatter(i, middleOf(all[(size_t)i]), {0, 0, 0}, 1.5f, true, false);
            }
        wire.publish(pack(day, (int)all.size(), broken));
    } else if (std::string text; wire.receive(text)) {
        std::set<int> told;
        int when = 0;
        if (read(text, (int)all.size(), when, told)) {
            if (when != day) broken.clear();
            day = when, broken.insert(told.begin(), told.end());
        }
    }
}

static void enter(const Frame&) { inWorld = true, day = -1; }
static void leave() {
    inWorld = false;
    for (auto& s : spots) {
        fillIn(*s), s->node.set(nullptr);
        for (auto* list : {&s->hidden, &s->standing})
            for (auto& h : *list) h->set(nullptr);
    }
    for (auto& c : chunks) c->object.set(nullptr), c->body.set(nullptr);
    spots.clear(), chunks.clear(), blows.clear(), close_.clear(), broken.clear(), jets.clear(), wire.clear();
    turn_ = 0, slow = beat = 0, day = -1;
}
static void settings() {
    bool now = on;
    if (ui::gameTick("Things in town can break", now)) on = now, dirty = true;
    ui::hintText("Crates, benches, bins, fences, mailboxes, hydrants and more, by fist, bat, gun or car. In shops and houses lamps, pictures, chairs, TVs and bottles too. Everything stands again the next day.");
}
}

extern const Module breakageModule;
const Module breakageModule{.name = "Breakable things", .load = breakage::load, .save = breakage::save, .enter = breakage::enter, .tick = breakage::tick, .leave = breakage::leave, .settings = breakage::settings};
