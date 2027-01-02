#include "cardoors.hpp"
#include "cardoors_parts.hpp"
#include "boots.hpp"
#include "camera_cabin.hpp"
#include "camera_cast.hpp"
#include "cardoor_core.hpp"
#include "cars.hpp"
#include "models.hpp"
#include "module.hpp"
#include "places_build.hpp"
#include "props_world.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <utility>

namespace cardoor {
struct Hung {
    il::Held vehicle, filter, was, body, leaf, leafMesh, liningMesh, inside;
    V hinge;
    int side = -1;
    float now = 0;
    bool wanted = false;
};
static auto& hung = *new std::vector<std::unique_ptr<Hung>>;
constexpr float widest = 64;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }

static Object* arrayOf(Class* type, const void* data, size_t count, size_t each) {
    Object* made = il::newArray(type, count);
    if (made && count) memcpy((char*)made + 0x20, data, count * each);
    return made;
}

bool axesOf(Object* from, Object* to, Axes& a) {
    V got[4], ask[4] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int i = 0; i < 4; i++) {
        bool ok = false;
        Vec3 world = il::value(il::call(from, "TransformPoint", {&ask[i]}, "Vector3", &ok), Vec3{});
        if (!ok) return false;
        Vec3 in = il::value(il::call(to, "InverseTransformPoint", {&world}, "Vector3", &ok), Vec3{});
        if (!ok) return false;
        got[i] = {in.x, in.y, in.z};
    }
    a = {got[0], got[1] - got[0], got[2] - got[0], got[3] - got[0]};
    return use::dot(a.x, a.x) > 1e-8f && use::dot(a.y, a.y) > 1e-8f && use::dot(a.z, a.z) > 1e-8f;
}

static std::vector<uint8_t> bytesOf(Object* buffer) {
    static auto fetch = (void (*)(Object*, Object*, int, int, int, int))il::engine("UnityEngine.GraphicsBuffer::InternalGetData");
    int all = buffer ? il::value(il::call(buffer, "get_count"), 0) * il::value(il::call(buffer, "get_stride"), 0) : 0;
    Object* list = fetch && all > 0 && all < 1 << 24 ? il::newArray(il::cls("System", "Byte"), (size_t)all) : nullptr;
    std::vector<uint8_t> out;
    if (list) fetch(buffer, list, 0, 0, all, 1), out.assign((uint8_t*)list + 0x20, (uint8_t*)list + 0x20 + all);
    if (buffer) il::call(buffer, "Dispose");
    return out;
}

static Channel channelOf(Object* mesh, int which) {
    Channel c;
    if (!il::value(il::call(mesh, "HasVertexAttribute", {&which}), false)) return c;
    c.format = il::value(il::call(mesh, "GetVertexAttributeFormat", {&which}), -1);
    c.offset = il::value(il::call(mesh, "GetVertexAttributeOffset", {&which}), 0), c.stream = il::value(il::call(mesh, "GetVertexAttributeStream", {&which}), 0);
    return c;
}

static bool fetched(Object* mesh, const Axes& a, Shape& s) {
    il::Uncollected still;
    Packed p;
    p.at = channelOf(mesh, 0), p.normal = channelOf(mesh, 1), p.uv = channelOf(mesh, 4);
    int corners = il::value(il::call(mesh, "get_vertexCount"), 0), parts = il::value(il::call(mesh, "get_subMeshCount"), 0);
    if (corners < 3 || corners > 200000) return false;
    for (const Channel* c : {&p.at, &p.normal, &p.uv}) {
        if (c->format < 0 || c->stream < 0 || c->stream > 3 || !p.streams[c->stream].empty()) continue;
        int stream = c->stream;
        p.streams[stream] = bytesOf(il::call(mesh, "GetVertexBuffer", {&stream})), p.stride[stream] = (int)(p.streams[stream].size() / (size_t)corners);
    }
    p.wide = il::value(il::call(mesh, "get_indexFormat"), 0) == 1, p.index = bytesOf(il::call(mesh, "GetIndexBuffer"));
    for (int k = 0; k < parts; k++) p.parts.push_back({il::value(il::call(mesh, "GetIndexStart", {&k}), 0u), il::value(il::call(mesh, "GetIndexCount", {&k}), 0u), il::value(il::call(mesh, "GetBaseVertex", {&k}), 0u)});
    if (!unpack(p, corners, s)) return false;
    for (auto& c : s.corners) c.at = a.out(c.at), c.normal = a.turn(c.normal);
    return true;
}

bool read(Object* mesh, const Axes& a, Shape& s) {
    if (!il::alive(mesh)) return false;
    if (!il::value(il::call(mesh, "get_isReadable"), false)) {
        bool ok = fetched(mesh, a, s);
        logf("cardoors: body read back from the card, %s, %d faces", ok ? "ok" : "failed", s.triangles());
        return ok;
    }
    il::Uncollected still;
    Object *points = il::call(mesh, "get_vertices"), *normals = il::call(mesh, "get_normals"), *uvs = il::call(mesh, "get_uv");
    auto many = [](Object* list) { return list ? *(size_t*)((char*)list + 0x18) : size_t(0); };
    size_t n = many(points);
    if (!n || n > 200000) return false;
    bool shaded = many(normals) == n, mapped = many(uvs) == n;
    s.corners.resize(n);
    for (size_t i = 0; i < n; i++) {
        V p, d{0, 1, 0};
        float uv[2] = {};
        memcpy(&p, (char*)points + 0x20 + i * 12, 12);
        if (shaded) memcpy(&d, (char*)normals + 0x20 + i * 12, 12);
        if (mapped) memcpy(uv, (char*)uvs + 0x20 + i * 8, 8);
        s.corners[i] = {a.out(p), a.turn(d), uv[0], uv[1]};
    }
    int parts = il::value(il::call(mesh, "get_subMeshCount"), 0);
    for (int k = 0; k < parts; k++) {
        Object* list = il::call(mesh, "GetTriangles", {&k}, "Int32");
        auto& part = s.parts.emplace_back(many(list));
        if (!part.empty()) memcpy(part.data(), (char*)list + 0x20, part.size() * 4);
        for (int i : part)
            if (i < 0 || (size_t)i >= n) return false;
    }
    return parts > 0;
}

Object* meshOf(const Shape& s, const Axes* back, V from) {
    size_t n = s.corners.size();
    Object* m = n ? il::create(unity("Mesh")) : nullptr;
    bool ok = false;
    if (m) il::call(m, ".ctor", {}, nullptr, &ok);
    if (!ok) return nullptr;
    std::vector<V> points(n), normals(n);
    std::vector<float> uv(n * 2);
    for (size_t i = 0; i < n; i++) {
        auto& c = s.corners[i];
        points[i] = back ? back->back(c.at) : c.at - from, normals[i] = back ? back->unturn(c.normal) : c.normal, uv[i * 2] = c.u, uv[i * 2 + 1] = c.v;
    }
    int wide = 1, parts = (int)s.parts.size();
    if (n > 65535) il::call(m, "set_indexFormat", {&wide});
    Object *p = arrayOf(unity("Vector3"), points.data(), n, 12);
    il::call(m, "set_vertices", {p});
    il::call(m, "set_normals", {arrayOf(unity("Vector3"), normals.data(), n, 12)});
    il::call(m, "set_uv", {arrayOf(unity("Vector2"), uv.data(), n, 8)});
    il::call(m, "set_subMeshCount", {&parts});
    bool keep = false;
    for (int k = 0; k < parts; k++)
        il::call(m, "SetTriangles", {arrayOf(il::cls("System", "Int32"), s.parts[k].data(), s.parts[k].size(), 4), &k, &keep}, "Int32[],Int32,Boolean");
    il::call(m, "RecalculateBounds"), il::call(m, "RecalculateTangents");
    return m;
}

static Object* bodyRenderer(Object* vehicle) {
    Object *best = nullptr, *model = il::get<Object*>(vehicle, "vehicleModel", nullptr);
    int most = 0;
    for (Object* r : il::under(model, unity("MeshRenderer"))) {
        if (!il::alive(r) || !il::value(il::call(r, "get_enabled"), false)) continue;
        std::string name = il::text(il::call(r, "get_name"));
        if (name.rfind("leet", 0) == 0 || name.find("LOD1") != std::string::npos || name.find("LOD2") != std::string::npos) continue;
        Object* filter = il::call(r, "GetComponent", {il::typeOf(unity("MeshFilter"))}, "Type");
        Object* mesh = il::alive(filter) ? il::call(filter, "get_sharedMesh") : nullptr;
        int n = il::alive(mesh) ? il::value(il::call(mesh, "get_vertexCount"), 0) : 0;
        if (n > most && n > 900) most = n, best = r;
    }
    return best;
}

bool busy(Object* vehicle) {
    return std::any_of(hung.begin(), hung.end(), [&](auto& h) { return h->vehicle.object == vehicle; });
}
Object* bodyOf(Object* vehicle) { return bodyRenderer(vehicle); }
bool shapeOf(Object* mesh, Shape& out) { return read(mesh, Axes{{}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, out); }
Object* meshFrom(const Shape& s) { return meshOf(s, nullptr, {}); }

static void furnish(Hung& h, Object* root, const Plan& plan, int layer) {
    Object* there = il::call(root, "Find", {il::str("leet inside")}, "String");
    std::string file = "cabin/" + std::string(plan.code) + ".mesh";
    if (il::alive(there) || !models::mesh(file)) return;
    std::vector<Object*> looks;
    const char* const paints[] = {"paint-212124", "paint-4c4a45", "paint-b2b0a3", "paint-212124"};
    for (int i = 0; i < std::clamp(models::submeshes(file), 1, 4); i++) looks.push_back(places::paint(paints[i]));
    if (std::all_of(looks.begin(), looks.end(), [](Object* o) { return il::alive(o); })) h.inside.set(models::attach(root, "leet door cabin", models::mesh(file), looks, layer));
}

static void takeDown(Hung& h) {
    Object* now = il::alive(h.filter.object) ? il::call(h.filter.object, "get_sharedMesh") : nullptr;
    if (now && now == h.body.object && il::alive(h.was.object)) il::call(h.filter.object, "set_sharedMesh", {h.was.object});
    for (auto* held : {&h.leaf, &h.inside, &h.leafMesh, &h.liningMesh, &h.body}) props::drop(*held);
    h.vehicle.set(nullptr), h.filter.set(nullptr), h.was.set(nullptr);
}

Worn wornBy(Object* vehicle, bool body) {
    Worn w;
    if (!il::alive(vehicle)) return w;
    const cars::Skin* skin = cars::skinOf(vehicle);
    if (!skin) {
        w.plan = planOf(il::text(il::get<Object*>(vehicle, "vehicleCode", nullptr))), w.root = camera::transformOf(vehicle);
        if (w.plan && body) w.renderer = bodyRenderer(vehicle);
        return w;
    }
    const cars::Design* design = cars::designOf(*skin);
    Object* worn = cars::bodyOf(*skin);
    if (!design || !il::alive(worn)) return w;
    w.plan = planOf(design->id), w.root = camera::transformOf(worn), w.renderer = worn;
    for (auto& p : cars::parts(*design)) {
        if (p.kind != "body") continue;
        for (auto& name : p.materials) w.stays.push_back(name == "leather"), w.clear.push_back(name == "glass");
        break;
    }
    return w;
}

static std::vector<bool> glassOf(const std::vector<Object*>& looks) {
    std::vector<bool> out;
    for (Object* o : looks) {
        std::string name = il::alive(o) ? il::text(il::call(o, "get_name")) : "";
        out.push_back(name.find("window") != std::string::npos || name.find("glass") != std::string::npos);
    }
    return out;
}

static bool hang(Hung& h, Object* vehicle, int side) {
    Worn worn = wornBy(vehicle, true);
    const Plan* plan = worn.plan;
    Object *root = worn.root, *renderer = plan ? worn.renderer : nullptr;
    Object* filter = renderer ? il::call(renderer, "GetComponent", {il::typeOf(unity("MeshFilter"))}, "Type") : nullptr;
    Object* was = il::alive(filter) ? il::call(filter, "get_sharedMesh") : nullptr;
    Axes a;
    Shape whole;
    if (!root || !was || !axesOf(camera::transformOf(renderer), root, a) || !read(was, a, whole)) return false;
    auto looks = il::array(il::call(renderer, "get_sharedMaterials"));
    if (worn.clear.empty()) worn.clear = glassOf(looks);
    Cut cut = split(whole, *plan, side, worn.stays, worn.clear);
    if (!cut.door.triangles()) return false;
    Object* lining = places::paint("paint-2a2a2d");
    if (!il::alive(lining) || looks.empty()) return false;
    h.vehicle.set(vehicle), h.filter.set(filter), h.was.set(was), h.side = side, h.hinge = cut.hinge;
    h.body.set(meshOf(cut.body, &a, {})), h.leafMesh.set(meshOf(cut.door, nullptr, cut.hinge)), h.liningMesh.set(meshOf(cut.lining, nullptr, cut.hinge));
    int layer = il::value(il::call(il::call(renderer, "get_gameObject"), "get_layer"), 0);
    Object* leaf = il::alive(h.leafMesh.object) ? models::attach(root, "leet car door", h.leafMesh.object, looks, layer) : nullptr;
    h.leaf.set(leaf);
    Object* trim = leaf && il::alive(h.liningMesh.object) ? models::attach(camera::transformOf(leaf), "leet door trim", h.liningMesh.object, {lining}, layer) : nullptr;
    if (!trim || !il::alive(h.body.object)) return takeDown(h), false;
    il::call(filter, "set_sharedMesh", {h.body.object});
    props::set(leaf, {h.hinge, {}});
    if (cars::skinOf(vehicle)) furnish(h, root, *plan, layer);
    logf("cardoors: %s door %d hung, %d and %d faces", plan->code, side, cut.body.triangles(), cut.door.triangles());
    return true;
}

static bool onTop(const Hung& h) { return !il::alive(h.filter.object) || !boots::wears(il::call(h.filter.object, "get_sharedMesh")); }
bool wears(Object* mesh) {
    return mesh && std::any_of(hung.begin(), hung.end(), [&](auto& h) { return h->body.object == mesh; });
}

static Hung* of(Object* vehicle, int side) {
    for (auto& h : hung)
        if (h->vehicle.object == vehicle && h->side == side) return h.get();
    return nullptr;
}

bool open(Object* vehicle, int side, bool wanted) {
    if (!il::alive(vehicle)) return false;
    if (Hung* h = of(vehicle, side)) return h->wanted = wanted, true;
    if (!wanted || std::any_of(hung.begin(), hung.end(), [&](auto& h) { return h->vehicle.object == vehicle; })) return false;
    static Object* refused;
    static DWORD when;
    if (vehicle == refused && GetTickCount() - when < 20000) return false;
    auto made = std::make_unique<Hung>();
    if (!hang(*made, vehicle, side)) return refused = vehicle, when = GetTickCount(), logf("cardoors: this car keeps its doors shut"), false;
    if (!cars::skinOf(vehicle)) camera::cabin::show(vehicle);
    made->wanted = true;
    hung.push_back(std::move(made));
    return true;
}

float openness(Object* vehicle, int side) {
    Hung* h = of(vehicle, side);
    return h ? h->now : 0;
}

static void tick(const Frame& f) {
    boots::tick(f);
    for (size_t i = 0; i < hung.size();) {
        Hung& h = *hung[i];
        bool there = il::alive(h.vehicle.object) && il::alive(h.leaf.object);
        bool moving = there && std::fabs(il::value(il::call(h.vehicle.object, "get_Speed_Kmh"), 0.f)) > 15;
        float goal = there && h.wanted && !moving ? 1.f : 0.f, step = f.paused ? 0 : f.dt * (goal > h.now ? 1.5f : 2.2f);
        h.now += std::clamp(goal - h.now, -step, step);
        if (!there || (goal == 0 && h.now <= 0 && onTop(h))) {
            takeDown(h), hung.erase(hung.begin() + (long)i);
            continue;
        }
        float eased = h.now * h.now * (3 - 2 * h.now);
        props::set(h.leaf.object, {h.hinge, use::around({0, 1, 0}, -widest * eased * h.side)});
        i++;
    }
}

static void leave() {
    for (auto& h : hung)
        if (onTop(*h)) takeDown(*h);
    boots::leave();
    for (auto& h : hung) takeDown(*h);
    hung.clear();
}
}

extern const Module carDoorsModule;
const Module carDoorsModule{.name = "Car doors", .tick = cardoor::tick, .leave = cardoor::leave};
