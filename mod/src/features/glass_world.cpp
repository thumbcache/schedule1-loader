#include "camera_cabin.hpp"
#include "boards_world.hpp"
#include <cstring>

namespace panes {
static std::vector<std::unique_ptr<Body>>& all = *new std::vector<std::unique_ptr<Body>>;
static std::map<std::string, il::Held> roots;
std::vector<std::unique_ptr<Body>>& bodies() { return all; }

Class* engineClass(const char* name) { return il::cls("UnityEngine", name); }

Object* transformOf(Object* component) {
    Object* t = il::alive(component) ? il::call(component, "get_transform") : nullptr;
    return il::alive(t) ? t : nullptr;
}

Object* component(Object* transform, const char* type) {
    Object* c = il::alive(transform) ? il::call(transform, "GetComponent", {il::typeOf(engineClass(type))}, "Type") : nullptr;
    return il::alive(c) ? c : nullptr;
}

static Vec3 vector(Object* o, const char* getter, Vec3 fallback = {}) { return il::value(il::call(o, getter), fallback); }
static std::string nameOf(Object* o) { return il::text(il::call(o, "get_name")); }

Pose poseOf(Object* t) {
    if (!il::alive(t)) return {};
    return {vector(t, "get_position"), il::value(il::call(t, "get_rotation"), Quat{})};
}

void destroy(Object* o) {
    if (il::alive(o)) il::callStatic(engineClass("Object"), "Destroy", {o}, "Object");
}

static void drop(il::Held& h) { h.set(nullptr); }

Body::~Body() {
    for (auto& p : parts) drop(p.transform), drop(p.renderer), drop(p.material);
    for (auto& o : overlays) drop(o);
    drop(thing);
}

static Object* rootNamed(const std::string& name) {
    il::Held& held = roots[name];
    if (!il::alive(held.object)) {
        Object* o = il::callStatic(engineClass("GameObject"), "Find", {il::str("/" + name)}, "String");
        held.set(transformOf(o));
    }
    return held.object;
}

static bool reached(Object* t, const Ref& ref) {
    return component(t, "MeshRenderer") && length(vector(t, "get_position") - ref.at) < (ref.moves ? 4.f : 0.06f);
}

static Object* follow(Object* t, const Ref& ref, size_t depth) {
    if (depth == ref.path.size()) return reached(t, ref) ? t : nullptr;
    const std::string& name = data().names[ref.path[depth].name];
    int count = il::value(il::call(t, "get_childCount"), 0), first = ref.path[depth].index;
    for (int k = -1; k < count; k++) {
        int i = k < 0 ? first : k;
        if (i >= count || (k >= 0 && k == first)) continue;
        Object* child = il::call(t, "GetChild", {&i});
        if (!il::alive(child) || nameOf(child) != name) continue;
        if (Object* found = follow(child, ref, depth + 1)) return found;
    }
    return nullptr;
}

static bool adopt(Body& b, Object* t, int slot, bool moves, int count) {
    Object* renderer = component(t, "MeshRenderer");
    auto materials = il::array(renderer ? il::call(renderer, "get_sharedMaterials") : nullptr);
    if (slot >= (int)materials.size() || (count && count != (int)materials.size()) || !il::alive(materials[slot])) return false;
    Part& p = b.parts.emplace_back();
    p.transform.set(t);
    p.renderer.set(renderer);
    p.material.set(materials[slot]);
    p.slot = slot;
    p.moves = moves;
    return true;
}

static std::string pathOf(const Ref& ref) {
    std::string out;
    for (auto& step : ref.path) out += (out.empty() ? "" : "/") + data().names[step.name];
    return out;
}

static bool inRoom(int group) { return data().names[data().groups[group].refs[0].path[0].name].rfind("leet place ", 0) == 0; }
bool unbuilt(int group) { return inRoom(group) && !scenery(group); }

Body* scenery(int group) {
    for (auto& b : all)
        if (b->group == group) return b->failed ? nullptr : b.get();
    const Group& g = data().groups[group];
    if (inRoom(group) && !rootNamed(data().names[g.refs[0].path[0].name])) return nullptr;
    auto made = std::make_unique<Body>();
    Body& b = *made;
    b.group = group;
    all.push_back(std::move(made));
    std::vector<int> place(g.refs.size(), -1);
    for (size_t i = 0; i < g.refs.size(); i++) {
        const Ref& ref = g.refs[i];
        Object* t = rootNamed(data().names[ref.path[0].name]);
        if (t) t = follow(t, ref, 1);
        if (t && adopt(b, t, ref.slot, ref.moves, ref.materials)) place[i] = (int)b.parts.size() - 1;
    }
    for (auto& pane : g.panes) {
        Site& s = b.sites.emplace_back();
        s.pane = &pane;
        s.owner = place[pane.owner];
        s.flat = flatten(pane, {1, 1, 1});
        if (!(pane.flags & Open) && std::fabs(pane.normal.y) < 0.7f) s.behind = behindOf(s.flat, group);
        describe(s, pathOf(g.refs[pane.owner]));
        b.failed |= s.owner < 0;
    }
    if (b.failed && inRoom(group)) return all.pop_back(), nullptr;
    static int told = 0;
    if (b.failed && told++ < 20) logf("glass: window group %d (%s) was not found in the scene", group, data().names[g.refs[0].path.back().name].c_str());
    return b.failed ? nullptr : &b;
}

static const Mould* mouldOf(Object* mesh) {
    static std::map<std::string, std::vector<const Mould*>> byName;
    if (byName.empty())
        for (auto& m : data().moulds) byName[m.mesh].push_back(&m);
    if (!il::alive(mesh)) return nullptr;
    auto it = byName.find(nameOf(mesh));
    if (it == byName.end()) return nullptr;
    int count = il::value(il::call(mesh, "get_vertexCount"), 0);
    for (auto* m : it->second)
        if (m->vertices == count) return m;
    return nullptr;
}

static bool shownAt(Object* renderer, bool ours) {
    if (!il::value(il::call(renderer, "get_enabled"), false)) return false;
    return ours || !il::value(il::call(renderer, "get_forceRenderingOff"), false);
}

static const Pane* clearOne(const Pane& pane) {
    static auto& all = *new std::map<const Pane*, Pane>;
    auto [it, made] = all.try_emplace(&pane, pane);
    if (made) it->second.flags |= Open;
    return &it->second;
}

static void cast(Body& b, Object* t, bool road, Vec3 ahead) {
    Object* renderer = component(t, "MeshRenderer");
    Object* filter = renderer ? component(t, "MeshFilter") : nullptr;
    const Mould* mould = filter ? mouldOf(il::call(filter, "get_sharedMesh")) : nullptr;
    if (!mould || !shownAt(renderer, mould->mesh.rfind("cars/", 0) == 0)) return;
    std::map<int, int> slots;
    for (int slot : mould->slots)
        if (adopt(b, t, slot, true, 0)) slots[slot] = (int)b.parts.size() - 1;
    Vec3 scale = vector(t, "get_lossyScale", {1, 1, 1});
    Pose pose = poseOf(t);
    for (auto& pane : mould->panes) {
        if (!slots.count(pane.owner)) continue;
        Site s;
        s.pane = b.room && pane.flags & Breakable ? clearOne(pane) : &pane;
        s.owner = slots[pane.owner];
        s.flat = flatten(pane, scale);
        if (road) s.make = dot(turned(pose.turn, s.flat.n), ahead) > 0.35f ? cut::Make::Laminated : cut::Make::Tempered;
        Vec3 centre = pose.out(s.flat.at(cut::middle(s.flat.rim)));
        bool twin = false;
        for (auto& o : b.sites) {
            Pose other = poseOf(b.parts[o.owner].transform.object);
            twin |= length(other.out(o.flat.at(cut::middle(o.flat.rim))) - centre) < 0.05f;
        }
        if (!twin) b.sites.push_back(std::move(s));
    }
}

static void search(Body& b, Object* t, int depth, bool road, Vec3 ahead) {
    if (depth > 10 || b.parts.size() > 40) return;
    Object* owner = il::call(t, "get_gameObject");
    if (!owner || !il::value(il::call(owner, "get_activeSelf"), false)) return;
    cast(b, t, road, ahead);
    int count = il::value(il::call(t, "get_childCount"), 0);
    for (int i = 0; i < count; i++)
        if (Object* child = il::call(t, "GetChild", {&i}); il::alive(child)) search(b, child, depth + 1, road, ahead);
}

Body* thing(Object* o, int id) {
    if (!il::alive(o)) return nullptr;
    for (auto it = all.begin(); it != all.end(); ++it) {
        Body& b = **it;
        if (b.thing.object != o) continue;
        bool touched = false, sound = true;
        for (auto& s : b.sites) touched |= s.state != Whole;
        for (auto& p : b.parts) sound &= il::alive(p.renderer.object);
        if (sound && (touched || GetTickCount() - b.built < 5000)) return &b;
        mend(b);
        all.erase(it);
        break;
    }
    auto made = std::make_unique<Body>();
    Body& b = *made;
    b.thing.set(o);
    b.id = id;
    b.built = GetTickCount();
    b.room = il::isA(o, il::cls("ScheduleOne.Vehicles", "LandVehicle")) && camera::cabin::known(o);
    if (Object* root = transformOf(o)) search(b, root, 0, il::isA(o, il::cls("ScheduleOne.Vehicles", "LandVehicle")), turned(poseOf(root).turn, {0, 0, 1}));
    b.failed = b.sites.empty();
    all.push_back(std::move(made));
    return &b;
}

static bool drawn(const Part& p) { return il::alive(p.renderer.object) && il::value(il::call(p.renderer.object, "get_enabled"), false); }

bool present(Body& b, int part) {
    if (part < 0 || part >= (int)b.parts.size()) return false;
    Object* renderer = b.parts[part].renderer.object;
    Object* owner = il::alive(renderer) ? il::call(renderer, "get_gameObject") : nullptr;
    if (b.group >= 0 && !drawn(b.parts[part])) return false;
    return owner && il::value(il::call(owner, "get_activeInHierarchy"), false);
}

Pose frameOf(Body& b, int owner) {
    Part& p = b.parts[owner];
    return b.group >= 0 && !p.moves ? Pose{} : poseOf(p.transform.object);
}

static Object* arrayOf(Class* element, size_t count, const void* from, size_t bytes) {
    Object* a = il::newArray(element, count);
    if (a) memcpy((char*)a + 0x20, from, bytes), il::stored(a, bytes);
    return a;
}

static void swapSlot(Part& p, Object* material) {
    if (!il::alive(p.renderer.object) || !il::alive(material)) return;
    auto list = il::array(il::call(p.renderer.object, "get_sharedMaterials"));
    if (p.slot >= (int)list.size() || list[p.slot] == material) return;
    list[p.slot] = material;
    if (Object* a = arrayOf(engineClass("Material"), list.size(), list.data(), list.size() * sizeof(Object*))) il::call(p.renderer.object, "set_sharedMaterials", {a});
}

static Object* ghost();

static void hide(Body& b, bool off) {
    if (b.hidden == off) return;
    if (off && !ghost()) return;
    b.hidden = off;
    for (auto& p : b.parts) swapSlot(p, off ? ghost() : p.material.object);
}

Object* pointsOf(const std::vector<Vec3>& points) { return arrayOf(engineClass("Vector3"), points.size(), points.data(), points.size() * 12); }

bool fill(Object* mesh, const Sheet& s) {
    bool ok = false;
    size_t n = s.points.size();
    Object *points = pointsOf(s.points), *normals = pointsOf(s.normals);
    if (!points || !normals) return false;
    il::call(mesh, "set_vertices", {points}, nullptr, &ok);
    il::call(mesh, "set_normals", {normals});
    if (!ok) return false;
    if (Object* uv = arrayOf(engineClass("Vector2"), n, s.uv.data(), n * 8)) il::call(mesh, "set_uv", {uv});
    int parts = (int)s.faces.size();
    il::call(mesh, "set_subMeshCount", {&parts});
    for (int i = 0; i < parts && ok; i++) {
        Object* a = arrayOf(il::cls("System", "Int32"), s.faces[i].size(), s.faces[i].data(), s.faces[i].size() * 4);
        bool bounds = false;
        if (!a) return false;
        il::call(mesh, "SetTriangles", {a, &i, &bounds}, "Int32[],Int32,Boolean", &ok);
    }
    il::call(mesh, "RecalculateTangents");
    il::call(mesh, "RecalculateBounds");
    return ok;
}

Object* meshOf(const Sheet& sheet) {
    if (sheet.points.empty() || sheet.points.size() > 65000) return nullptr;
    Object* mesh = il::create(engineClass("Mesh"));
    bool ok = false;
    il::call(mesh, ".ctor", {}, nullptr, &ok);
    if (!ok || !fill(mesh, sheet)) return nullptr;
    il::call(mesh, "set_name", {il::str("leet glass")});
    return mesh;
}

static void number(Object* m, const char* name, float v) { il::call(m, "SetFloat", {il::str(name), &v}, "String,Single"); }
static void word(Object* m, const char* name) { il::call(m, "EnableKeyword", {il::str(name)}, "String"); }
static void colour(Object* m, float r, float g, float b, float a) {
    float c[4] = {r, g, b, a};
    il::call(m, "SetColor", {il::str("_BaseColor"), c}, "String,Color");
}

static Object* freshMaterial() {
    static il::Held shader;
    if (!il::alive(shader.object)) shader.set(il::callStatic(engineClass("Shader"), "Find", {il::str("Universal Render Pipeline/Lit")}));
    if (!il::alive(shader.object)) return nullptr;
    Object* made = il::create(engineClass("Material"));
    bool ok = false;
    int keep = 32;
    il::call(made, ".ctor", {shader.object}, "Shader", &ok);
    if (!ok || !il::alive(made)) return nullptr;
    il::call(made, "set_hideFlags", {&keep});
    return made;
}

static void seeThrough(Object* m, float from, float to) {
    static const std::pair<const char*, float> fixed[] = {{"_Surface", 1.f}, {"_Blend", 0.f}, {"_ZWrite", 0.f}, {"_AlphaClip", 0.f}};
    for (auto [name, v] : fixed) number(m, name, v);
    number(m, "_SrcBlend", from);
    number(m, "_DstBlend", to);
    for (const char* w : {"_SURFACE_TYPE_TRANSPARENT", "_ALPHAPREMULTIPLY_ON"}) word(m, w);
    int queue = 3001;
    bool off = false;
    il::call(m, "set_renderQueue", {&queue});
    il::call(m, "SetShaderPassEnabled", {il::str("ShadowCaster"), &off});
}

struct Paint { float r, g, b, a, smooth; };
static const Paint paints[LookCount] = {
    {0.7f, 0.84f, 0.8f, 0.14f, 0.97f}, {0.12f, 0.15f, 0.155f, 0.78f, 0.95f}, {0.012f, 0.012f, 0.014f, 1, 0.02f}, {0.9f, 0.96f, 0.96f, 0.68f, 0.85f},
    {0.46f, 0.74f, 0.66f, 0.62f, 0.93f}, {0.93f, 0.96f, 0.96f, 0.85f, 0.25f}, {0.88f, 0.9f, 0.9f, 0.2f, 0},
    {0.74f, 0.7f, 0.6f, 1, 0.3f}, {0.52f, 0.54f, 0.56f, 1, 0.45f}, 
    {0.64f, 0.57f, 0.45f, 1, 0.04f}, {0.56f, 0.49f, 0.38f, 1, 0.04f}, {0.46f, 0.4f, 0.31f, 1, 0.04f}, {0.34f, 0.29f, 0.22f, 1, 0.04f}, {0.21f, 0.18f, 0.135f, 1, 0.04f},
    {0.38f, 0.145f, 0.135f, 1, 0.04f}, {0.325f, 0.12f, 0.112f, 1, 0.04f}, {0.26f, 0.095f, 0.09f, 1, 0.04f}, {0.185f, 0.066f, 0.063f, 1, 0.04f}, {0.11f, 0.04f, 0.038f, 1, 0.04f},
    {0.28f, 0.33f, 0.255f, 1, 0.04f}, {0.24f, 0.285f, 0.22f, 1, 0.04f}, {0.195f, 0.23f, 0.178f, 1, 0.04f}, {0.14f, 0.165f, 0.128f, 1, 0.04f}, {0.083f, 0.098f, 0.076f, 1, 0.04f},
    {0.07f, 0.065f, 0.06f, 1, 0.02f},
};

Object* ownCopy(int which) {
    Object* m = freshMaterial();
    if (!m) return nullptr;
    const Paint& p = paints[which];
    colour(m, p.r, p.g, p.b, p.a);
    number(m, "_Metallic", 0);
    number(m, "_Smoothness", p.smooth);
    if (which >= Slat) return m;
    if (which == Hollow)
        for (const char* w : {"_SPECULARHIGHLIGHTS_OFF", "_ENVIRONMENTREFLECTIONS_OFF"}) word(m, w);
    else seeThrough(m, 1, 10);
    return m;
}

Object* look(int which) {
    static il::Held made[LookCount];
    if (!il::alive(made[which].object)) {
        made[which].set(ownCopy(which));
        if (!made[which].object) {
            static bool told;
            if (!told) told = true, logf("glass: the lit shader was not found, glass stays whole");
        }
    }
    return made[which].object;
}

static Object* ghost() {
    static il::Held made;
    if (il::alive(made.object)) return made.object;
    Object* m = freshMaterial();
    if (!m) return nullptr;
    seeThrough(m, 0, 1);
    colour(m, 0, 0, 0, 0);
    bool off = false;
    for (const char* pass : {"DepthOnly", "DepthNormals", "DepthNormalsOnly", "UniversalGBuffer"}) il::call(m, "SetShaderPassEnabled", {il::str(pass), &off});
    made.set(m);
    return m;
}

void fade(Object* material, int which, float alpha) {
    const Paint& p = paints[which];
    if (il::alive(material)) colour(material, p.r, p.g, p.b, p.a * alpha);
}

Object* hang(Object* parent, const Sheet& sheet, const std::vector<Object*>& materials) {
    Object* mesh = meshOf(sheet);
    Object* made = mesh ? il::create(engineClass("GameObject")) : nullptr;
    bool ok = false, stay = false;
    if (made) il::call(made, ".ctor", {il::str("leet broken glass")}, "String", &ok);
    if (!ok) return nullptr;
    Object* t = transformOf(made);
    if (parent) {
        il::call(t, "SetParent", {parent, &stay}, "Transform,Boolean");
        Vec3 outer = vector(parent, "get_lossyScale", {1, 1, 1});
        auto over = [](float v) { return 1 / (std::fabs(v) < 1e-5f ? 1.f : v); };
        Vec3 scale{over(outer.x), over(outer.y), over(outer.z)};
        il::call(t, "set_localScale", {&scale});
        Pose pose = poseOf(parent);
        il::call(t, "SetPositionAndRotation", {&pose.at, &pose.turn});
    }
    Object* filter = il::call(made, "AddComponent", {il::typeOf(engineClass("MeshFilter"))}, "Type");
    Object* renderer = il::call(made, "AddComponent", {il::typeOf(engineClass("MeshRenderer"))}, "Type");
    Object* list = arrayOf(engineClass("Material"), materials.size(), materials.data(), materials.size() * sizeof(Object*));
    if (!il::alive(filter) || !il::alive(renderer) || !list) {
        destroy(made);
        destroy(mesh);
        return nullptr;
    }
    il::call(filter, "set_sharedMesh", {mesh});
    il::call(renderer, "set_sharedMaterials", {list});
    int none = 0;
    il::call(renderer, "set_shadowCastingMode", {&none});
    return made;
}

static void clearOverlays(Body& b) {
    for (auto& o : b.overlays) {
        if (il::alive(o.object)) {
            Object* filter = component(transformOf(o.object), "MeshFilter");
            destroy(filter ? il::call(filter, "get_sharedMesh") : nullptr);
            destroy(o.object);
        }
        drop(o);
    }
    b.overlays.clear();
}

static void dress(Body& b, int owner) {
    Part& part = b.parts[owner];
    Object* parent = part.transform.object;
    if (!il::alive(parent) || !drawn(part)) return;
    bool fixed = b.group >= 0 && !part.moves;
    Pose pose = fixed ? poseOf(parent) : Pose{};
    if (b.room && std::any_of(b.sites.begin(), b.sites.end(), [](auto& s) { return s.state == Broken; })) camera::cabin::show(b.thing.object);
    Sheet sheet;
    for (size_t i = 0; i < b.sites.size(); i++) {
        Site& s = b.sites[i];
        if (s.owner != owner) continue;
        drawSite(sheet, s, pose, seedOf(b, (int)i), b.hidden);
    }
    std::vector<Object*> materials;
    std::vector<std::vector<int>> used;
    for (size_t i = 0; i < sheet.faces.size(); i++) {
        if (sheet.faces[i].empty()) continue;
        Object* m = i ? look((int)i - 1) : part.material.object;
        if (!il::alive(m)) return;
        materials.push_back(m);
        used.push_back(std::move(sheet.faces[i]));
    }
    sheet.faces = std::move(used);
    if (materials.empty()) return;
    if (Object* made = hang(parent, sheet, materials)) b.overlays.emplace_back().set(made);
}

void redraw(Body& b) {
    b.stale = false;
    bool broken = false;
    for (auto& s : b.sites) broken |= s.state >= Broken;
    if (!look(Clear)) return;
    clearOverlays(b);
    hide(b, broken);
    for (int i = 0; i < (int)b.parts.size(); i++) if (drawn(b.parts[i])) dress(b, i), dressBoards(b, i);
}

void mend(Body& b) {
    b.stale = false;
    for (auto& s : b.sites) s.state = Whole, s.strain = 0, s.guessed = 0, s.holes.clear();
    clearOverlays(b);
    hide(b, false);
}

static const Site* siteOf(int group, int pane) {
    for (auto& b : all)
        if (b->group == group && group >= 0) return !b->failed && pane >= 0 && pane < (int)b->sites.size() ? &b->sites[pane] : nullptr;
    return nullptr;
}
bool boarded(int group, int pane) {
    const Site* s = siteOf(group, pane);
    return s && boarded(*s);
}
bool holeOpen(int group, int pane) {
    const Site* s = siteOf(group, pane);
    return s && holeOpen(*s);
}

bool paneNear(Vec3 at, float reach, Seen& seen) {
    auto& groups = data().groups;
    bool found = false;
    for (int i = 0; i < (int)groups.size(); i++) {
        if (length(groups[i].centre - at) > groups[i].radius + reach + 2) continue;
        Body* b = scenery(i);
        for (int k = 0; b && k < (int)b->sites.size(); k++) {
            const Site& s = b->sites[k];
            if (!(s.pane->flags & Breakable) || s.kind == (uint8_t)boards::Kind::Thing) continue;
            Pose pose = frameOf(*b, s.owner);
            Vec3 inner = pose.in(at);
            cut::P flat = s.flat.flatten(inner);
            float away = length(s.flat.at(cut::inside(s.flat.rim, flat) ? flat : cut::nearestEdge(s.flat.rim, flat)) - inner);
            if (away > reach) continue;
            reach = away, found = true;
            seen = {i, k, s.state, pose.out(s.flat.at(cut::middle(s.flat.rim))), turned(pose.turn, s.flat.n), b->parts[s.owner].moves};
        }
    }
    return found;
}

void forget() {
    all.clear();
    for (auto& [name, held] : roots) drop(held);
    roots.clear();
}
}
