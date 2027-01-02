#include "places_build.hpp"
#include "glass_break.hpp"
#include "models.hpp"
#include <algorithm>
#include <cstring>
#include <map>
#include <set>

namespace places {
static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Object* objectOf(Object* c) { return il::alive(c) ? il::call(c, "get_gameObject") : nullptr; }
static Object* add(Object* object, Class* type) { return type ? il::call(object, "AddComponent", {il::typeOf(type)}, "Type") : nullptr; }
Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }
Vec3 vec(Object* t, const char* getter) { return t ? il::value(il::call(t, getter), Vec3{}) : Vec3{}; }

static void destroy(il::Held& h) {
    if (il::alive(h.object)) il::callStatic(unity("Object"), "Destroy", {h.object}, "Object");
    h.set(nullptr);
}

static void active(Object* o, bool on) { if (il::alive(o)) il::call(o, "SetActive", {&on}); }

static Object* empty(const char* name, Object* parent) {
    Object* made = il::create(unity("GameObject"));
    bool ok = false, world = false;
    il::call(made, ".ctor", {il::str(name)}, "String", &ok);
    if (ok && parent) il::call(transformOf(made), "SetParent", {parent, &world}, "Transform,Boolean");
    return ok ? made : nullptr;
}

static void place(Object* o, Vec3 at, Turn turn = {}) {
    Object* t = transformOf(o);
    Quat q{turn.x, turn.y, turn.z, turn.w};
    il::call(t, "set_localPosition", {&at});
    il::call(t, "set_localRotation", {&q});
}

static std::vector<Object*> everything(Class* type) {
    return type ? il::array(il::callStatic(unity("Resources"), "FindObjectsOfTypeAll", {il::typeOf(type)}, "Type")) : std::vector<Object*>{};
}

struct Donors { il::Held solid, holes, bright; };
static Donors& donors = *new Donors;

static bool findDonors() {
    if (il::alive(donors.solid.object) && il::alive(donors.holes.object) && il::alive(donors.bright.object)) return true;
    for (Object* m : everything(unity("Material"))) {
        if (!il::alive(m)) continue;
        std::string name = il::text(il::call(m, "get_name"));
        if (name == "payphone mat") donors.solid.set(m);
        if (name == "chainlinkfence chain mat") donors.holes.set(m);
        if (name == "atm_screen_mat") donors.bright.set(m);
    }
    logf("places: donors %d %d %d", il::alive(donors.solid.object), il::alive(donors.holes.object), il::alive(donors.bright.object));
    return il::alive(donors.solid.object);
}

static bool isGlow(const std::string& name) { return name == "glow" || name == "security_light_bulb" || name == "security_light_glass"; }

static Object* glowMaterial() {
    Object* donor = il::alive(donors.bright.object) ? donors.bright.object : donors.solid.object;
    return models::material(donor, "", 0.5f, 0.49f, 0.46f, 0, 0.5f);
}

static Object* painted(const std::string& name) {
    bool neon = name.rfind("neon-", 0) == 0;
    if (!neon && name.rfind("paint-", 0)) return nullptr;
    unsigned rgb = (unsigned)std::strtoul(name.c_str() + (neon ? 5 : 6), nullptr, 16);
    float r = float(rgb >> 16 & 255) / 255, g = float(rgb >> 8 & 255) / 255, b = float(rgb & 255) / 255;
    if (neon && il::alive(donors.bright.object)) return models::material(donors.bright.object, "", r * 2, g * 2, b * 2, 0, 0.5f);
    return models::material(donors.solid.object, "", r, g, b, 0, 0.35f);
}

static Object* lent(std::string name) {
    static auto& known = *new std::map<std::string, il::Held>;
    std::replace(name.begin(), name.end(), '_', ' ');
    il::Held& held = known[name];
    if (il::alive(held.object)) return held.object;
    for (Object* m : everything(unity("Material"))) {
        std::string other = il::alive(m) ? il::text(il::call(m, "get_name")) : "";
        std::replace(other.begin(), other.end(), '_', ' ');
        if (other == name) return held.set(m), m;
    }
    return nullptr;
}

static const std::map<std::string, std::array<float, 3>> fineTones = {
    {"plaster", {0.888f, 0.888f, 0.888f}},
    {"wood", {0.642f, 0.610f, 0.563f}},
    {"metal", {0.724f, 0.724f, 0.724f}},
    {"plastic", {0.829f, 0.829f, 0.829f}},
    {"glaze", {0.891f, 0.891f, 0.891f}},
    {"fabric", {0.536f, 0.536f, 0.536f}},
    {"leather", {0.689f, 0.689f, 0.689f}},
    {"carpet", {0.486f, 0.486f, 0.486f}},
    {"card", {0.721f, 0.721f, 0.721f}},
    {"concrete", {0.542f, 0.542f, 0.542f}},
};

static Object* fine(const std::string& name) {
    size_t cut = name.rfind('-');
    std::string kind = name.substr(5, cut - 5), file = "insides/fine/" + kind;
    auto tone = fineTones.find(kind);
    if (cut <= 5 || tone == fineTones.end()) return nullptr;
    unsigned rgb = (unsigned)std::strtoul(name.c_str() + cut + 1, nullptr, 16);
    float c[3];
    for (int i = 0; i < 3; i++) {
        float v = float(rgb >> (16 - 8 * i) & 255) / 255, line = v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
        line = std::min(line / tone->second[i], 1.f);
        c[i] = line <= 0.0031308f ? line * 12.92f : 1.055f * std::pow(line, 1 / 2.4f) - 0.055f;
    }
    Object* made = models::detailed(donors.solid.object, file + ".ltex", file + "_n.ltex", file + "_m.ltex", c[0], c[1], c[2]);
    return made ? made : painted("paint-" + name.substr(cut + 1));
}

static Object* materialFor(const std::string& name) {
    if (name.rfind("own-", 0) == 0) return lent(name.substr(4));
    Object* solid = donors.solid.object;
    if (isGlow(name)) return glowMaterial();
    if (name.rfind("fine-", 0) == 0) return fine(name);
    if (name == "brass") return models::material(solid, "", 0.66f, 0.47f, 0.2f, 0.9f, 0.62f);
    if (name == "cable") return models::material(solid, "", 0.03f, 0.03f, 0.03f, 0, 0.35f);
    if (name == "chain") return il::alive(donors.holes.object) ? models::material(donors.holes.object, "places/tex/chain.png", 1, 1, 1, 0.5f, 0.4f) : nullptr;
    if (name == "chalk") return il::alive(donors.holes.object) ? models::material(donors.holes.object, "places/tex/chalk.png", 0.93f, 0.92f, 0.9f, 0, 0.05f) : nullptr;
    if (Object* plain = painted(name)) return plain;
    if (name == "clear") return panes::look(panes::Clear);
    if (name.rfind("lit-", 0) == 0) return models::material(il::alive(donors.bright.object) ? donors.bright.object : solid, "insides/tex/" + name.substr(4) + ".png", 1.6f, 1.6f, 1.6f, 0, 0.5f);
    static const std::set<std::string> raised = {"in-check_floor", "in-tile_blue", "in-home_carpet", "in-paper_green", "in-paper_rose", "in-arcade_carpet"};
    if (raised.count(name)) {
        std::string file = "insides/tex/" + name.substr(3);
        return models::detailed(solid, file + ".png", file + "_n.png", file + "_m.png");
    }
    if (name.rfind("in-", 0) == 0) return models::material(solid, "insides/tex/" + name.substr(3) + ".png", 1, 1, 1, 0, 0.3f);
    std::string file = "places/tex/" + name;
    return models::detailed(solid, file + ".png", name == "signs" ? "" : file + "_n.png", file + "_m.png");
}

Object* paint(const std::string& name) { return findDonors() ? materialFor(name) : nullptr; }
Object* chalk() { return findDonors() ? materialFor("chalk") : nullptr; }

static bool attachLevel(const Place& p, Built& b, size_t i) {
    const Level& l = p.levels[i];
    Object* mesh = models::mesh(l.mesh);
    std::vector<Object*> materials;
    for (auto& name : l.materials) {
        Object* m = materialFor(name);
        if (!m && name.rfind("own-", 0) == 0) logf("places: %s was not found, grey instead", name.c_str()), m = materialFor("paint-8a8883");
        if (!m) return logf("places: material %s is missing", name.c_str()), false;
        materials.push_back(m);
    }
    if (!mesh || models::submeshes(l.mesh) != (int)materials.size()) return false;
    Object* made = models::attach(transformOf(b.root.object), "level " + std::to_string(i), mesh, materials, 0);
    if (made) place(made, {});
    return made != nullptr;
}

struct LevelEntry { float height, fade; Object* renderers; };

static void switchLevels(const Place& p, Built& b) {
    Object* root = b.root.object;
    Object* group = add(root, unity("LODGroup"));
    Object* list = il::newArray(unity("LOD"), p.levels.size());
    if (!il::alive(group) || !list) return;
    for (size_t i = 0; i < p.levels.size(); i++) {
        int index = (int)i;
        Object* child = il::call(transformOf(root), "GetChild", {&index});
        Object* renderer = il::alive(child) ? il::call(child, "GetComponent", {il::typeOf(unity("MeshRenderer"))}, "Type") : nullptr;
        Object* one = il::newArray(unity("Renderer"), 1);
        if (!renderer || !one) return;
        il::put(one, 0, renderer);
        LevelEntry entry{p.levels[i].share, 0, one};
        memcpy((char*)list + 0x20 + i * sizeof entry, &entry, sizeof entry);
    }
    il::stored(list, *(size_t*)((char*)list + 0x18) * sizeof(LevelEntry));
    il::call(group, "SetLODs", {list});
    il::call(group, "RecalculateBounds");
}

static Object* boxOn(Object* object, Vec3 size, Vec3 center = {}) {
    Object* box = add(object, unity("BoxCollider"));
    if (!il::alive(box)) return nullptr;
    il::call(box, "set_center", {&center});
    il::call(box, "set_size", {&size});
    return box;
}

static void solids(const Place& p, Built& b) {
    Object* parent = transformOf(empty("solids", transformOf(b.root.object)));
    for (auto& s : p.solids) {
        Object* o = empty("solid", parent);
        place(o, vec(s.at), s.turn);
        b.walls.emplace_back().set(boxOn(o, vec(s.size)));
    }
}

void pierce(const Place& p, Built& b, const std::vector<Gap>& gaps) {
    if (b.walls.size() != p.solids.size() || gaps.size() == b.gaps) return;
    b.gaps = gaps.size();
    for (auto& h : b.pieces)
        if (il::alive(h.object)) il::callStatic(unity("Object"), "Destroy", {h.object}, "Object");
    for (auto& h : b.pieces) h.set(nullptr);
    b.pieces.clear();
    for (size_t i = 0; i < p.solids.size(); i++) {
        if (!il::alive(b.walls[i].object) || std::find(b.lifted.begin(), b.lifted.end(), (int)i) != b.lifted.end()) continue;
        auto parts = carve(p.solids[i], gaps);
        bool whole = parts.size() == 1 && parts[0].size.x == p.solids[i].size.x && parts[0].size.y == p.solids[i].size.y && parts[0].size.z == p.solids[i].size.z;
        il::call(b.walls[i].object, "set_enabled", {&whole});
        if (whole) continue;
        for (auto& s : parts) {
            Object* o = empty("solid", transformOf(b.root.object));
            place(o, vec(s.at), s.turn), boxOn(o, vec(s.size));
            b.pieces.emplace_back().set(o);
        }
    }
}

static bool in(const std::vector<int>& all, size_t i) { return std::find(all.begin(), all.end(), (int)i) != all.end(); }
static void mark(std::vector<int>& all, int i, bool yes) {
    std::erase(all, i);
    if (yes) all.push_back(i);
}
void snuff(Built& b, int lamp, bool out) { mark(b.dark, lamp, out), b.glow = -1, b.powers.clear(); }
void lift(Built& b, int solid, bool gone) {
    if (solid < 0 || solid >= (int)b.walls.size()) return;
    bool solidNow = !gone;
    mark(b.lifted, solid, gone);
    if (il::alive(b.walls[(size_t)solid].object)) il::call(b.walls[(size_t)solid].object, "set_enabled", {&solidNow});
}

static void plates(const Place& p, Built& b) {
    Object* mesh = p.targets.empty() ? nullptr : models::mesh("places/steel.mesh");
    Object* material = mesh ? materialFor("signs") : nullptr;
    if (!material) return;
    for (auto& t : p.targets) {
        Object* made = models::attach(transformOf(b.root.object), "plate", mesh, {material}, 0);
        if (!made) continue;
        place(made, vec(t.at));
        boxOn(made, {0.28f, 0.92f, 0.03f}, {0, 0.48f, 0});
        b.plates.emplace_back().set(made);
    }
}

void tilt(Built& b, int i, float degrees) {
    if (i < 0 || i >= (int)b.plates.size() || !il::alive(b.plates[i].object)) return;
    float half = degrees * 0.00872665f;
    Quat q{std::sin(half), 0, 0, std::cos(half)};
    il::call(transformOf(b.plates[i].object), "set_localRotation", {&q});
}

static Quat facing(Spot way) {
    float yaw = std::atan2(way.x, way.z) / 2, pitch = -std::asin(std::clamp(way.y, -1.f, 1.f)) / 2;
    return {std::cos(yaw) * std::sin(pitch), std::sin(yaw) * std::cos(pitch), -std::sin(yaw) * std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
}

static void makeLamps(const Place& p, Built& b) {
    static auto setType = (void (*)(Object*, int))il::engine("UnityEngine.Light::set_type");
    static auto setAngle = (void (*)(Object*, float))il::engine("UnityEngine.Light::set_spotAngle");
    for (auto& l : p.lamps) {
        Object* o = empty("lamp", transformOf(b.root.object));
        Quat q = facing(l.way);
        place(o, vec(l.at), {q.x, q.y, q.z, q.w});
        active(o, false);
        Object* light = add(o, unity("Light"));
        if (!il::alive(light)) continue;
        bool cone = l.angle > 0 && setType && setAngle;
        if (cone) setType(light, 0), setAngle(light, l.angle);
        float color[4] = {l.r, l.g, l.b, 1}, range = l.range, dark = 0;
        int plain = 0;
        il::call(light, "set_color", {color});
        il::call(light, "set_range", {&range});
        il::call(light, "set_intensity", {&dark});
        il::call(light, "set_shadows", {&plain});
        b.lamps.emplace_back().set(light);
    }
}

float nightAt(int clock) {
    int m = clock / 100 * 60 + clock % 100;
    if (m >= 18 * 60 || m < 6 * 60) return 1;
    if (m >= 17 * 60 + 30) return (m - 17 * 60 - 30) / 30.f;
    return m < 6 * 60 + 30 ? 1 - (m - 6 * 60) / 30.f : 0;
}

void lamps(const Place& p, Built& b, float strength, bool bulbs) {
    if (std::fabs(strength - b.glow) < 0.01f) return;
    b.glow = strength;
    b.levels.clear(), b.powers.clear();
    for (size_t i = 0; i < b.lamps.size() && i < p.lamps.size(); i++) {
        if (!il::alive(b.lamps[i].object)) continue;
        float power = in(b.dark, i) ? 0 : p.lamps[i].strength * strength;
        il::call(b.lamps[i].object, "set_intensity", {&power});
        active(objectOf(b.lamps[i].object), power > 0);
    }
    if (!bulbs) return;
    float color[4] = {0.5f + 1.5f * strength, 0.49f + 1.21f * strength, 0.46f + 0.74f * strength, 1};
    if (Object* m = glowMaterial()) il::call(m, "SetColor", {il::str("_BaseColor"), color}, "String,Color");
}

void lampsNear(const Place& p, Built& b, float strength, Spot feet, float dt) {
    if (b.lamps.size() <= lampsLit || b.lamps.size() != p.lamps.size() || strength <= 0) return lamps(p, b, strength, false);
    glowing(p.lamps, feet, dt, b.levels);
    b.powers.resize(p.lamps.size(), -1), b.glow = strength;
    for (size_t i = 0; i < p.lamps.size(); i++) {
        float power = in(b.dark, i) ? 0 : p.lamps[i].strength * strength * b.levels[i];
        if (!il::alive(b.lamps[i].object) || (std::fabs(power - b.powers[i]) < 0.01f && (power > 0) == (b.powers[i] > 0))) continue;
        b.powers[i] = power;
        il::call(b.lamps[i].object, "set_intensity", {&power});
        active(objectOf(b.lamps[i].object), power > 0);
    }
}

static int layerFor() {
    Object* manager = il::singleton(il::cls("ScheduleOne.Interaction", "InteractionManager"));
    int mask = manager ? il::value(il::call(manager, "get_InteractionMask"), 0) : 0;
    for (int i = 0; i < 31; i++)
        if (mask >> i & 1) return i;
    return 0;
}

static void button(const Place& p, Built& b) {
    if (!p.button.size.x) return;
    Object* o = empty("pay box", transformOf(b.root.object));
    int layer = layerFor();
    place(o, vec(p.button.at));
    active(o, false);
    il::call(o, "set_layer", {&layer});
    Object* box = boxOn(o, vec(p.button.size));
    Object* interact = add(o, il::cls("ScheduleOne.Interaction", "InteractableObject"));
    if (!box || !il::alive(interact)) return;
    il::call(interact, "SetMessage", {il::str(p.targets.empty() ? "Sell a stolen car for parts" : "Pay $" + std::to_string(fee) + " for a round")}, "String");
    il::write(interact, "MaxInteractionRange", 3.f);
    il::setRef(interact, "displayLocationCollider", box);
    b.prompt.set(interact);
    active(o, true);
}

static void barrier(const Place& p, Built& b) {
    if (!p.block.size.x) return;
    Object* o = empty("walkers", transformOf(b.root.object));
    place(o, {});
    Object* wall = add(o, il::cls("UnityEngine.AI", "NavMeshObstacle"));
    if (!il::alive(wall)) return;
    int box = 1;
    bool yes = true;
    Vec3 center = vec(p.block.at), size = vec(p.block.size);
    il::call(wall, "set_shape", {&box});
    il::call(wall, "set_center", {&center});
    il::call(wall, "set_size", {&size});
    il::call(wall, "set_carving", {&yes});
}

static void mapName(const Place& p, Built& b) {
    if (!p.sign.x && !p.sign.y && !p.sign.z) return;
    Object* source = nullptr;
    for (Object* l : everything(il::cls("ScheduleOne.Map", "MapLabel")))
        if (il::alive(l) && il::value(il::call(objectOf(l), "get_activeInHierarchy"), false)) source = l;
    if (!source) return logf("places: the map has no name to copy");
    Object* holder = empty("map name", transformOf(b.root.object));
    place(holder, {});
    active(holder, false);
    Object* copy = il::callStatic(unity("Object"), "Instantiate", {objectOf(source), transformOf(holder)}, "Object,Transform");
    if (!il::alive(copy)) return;
    Vec3 at = vec(toWorld(p, p.sign));
    il::call(transformOf(copy), "set_position", {&at});
    Object* label = il::call(copy, "GetComponent", {il::typeOf(il::cls("ScheduleOne.Map", "MapLabel"))}, "Type");
    if (!il::alive(label)) return;
    il::call(label, "set_Text", {il::str(p.name)});
    active(copy, true);
    active(holder, true);
    b.label.set(copy);
}

static bool cleared(const Place& p, Vec3 world, float wider) {
    Spot l = toLocal(p, spot(world));
    for (float u : {-wider, 0.f, wider})
        for (float v : {-wider, 0.f, wider})
            if (within(p.clear, l.x + u, l.z + v)) return true;
    return false;
}

struct Pixel { float r, g, b, a; };

struct Forest {
    il::Held source, copy;
    std::vector<il::Held> sets;
    int users = 0;
};
static Forest& forest = *new Forest;

static Object* pixelsOf(Object* image, int& count) {
    Object* colors = il::alive(image) ? il::call(image, "GetPixels", {}) : nullptr;
    count = colors ? il::value(il::call(image, "get_width"), 0) * il::value(il::call(image, "get_height"), 0) : 0;
    return colors;
}

static void showPixels(Object* image, Object* colors) {
    bool mips = false;
    il::call(image, "SetPixels", {colors}, "Color[]");
    il::call(image, "Apply", {&mips}, "Boolean");
}

static Object* doubled(Object* source) {
    int width = il::value(il::call(source, "get_width"), 0), height = il::value(il::call(source, "get_height"), 0), format = 20, count = 0, point = 0;
    if (width < 1 || height < 1 || width * height > 1 << 16 || !il::value(il::call(source, "get_isReadable"), false)) return nullptr;
    Object *colors = pixelsOf(source, count), *made = colors ? il::create(unity("Texture2D")) : nullptr;
    bool mips = false, linear = true, ok = false;
    if (made) il::call(made, ".ctor", {&width, &height, &format, &mips, &linear}, "Int32,Int32,TextureFormat,Boolean,Boolean", &ok);
    if (!ok) return nullptr;
    il::call(made, "set_filterMode", {&point});
    showPixels(made, colors);
    return made;
}

static bool enterForest() {
    if (il::alive(forest.copy.object) && il::alive(forest.source.object)) return ++forest.users, true;
    forest.sets.clear(), forest.users = 0;
    Object* manager = il::singleton(il::cls("ScheduleOne.Instancing", "InstancingManager"));
    Object *source = nullptr, *copy = nullptr;
    for (Object* set : il::list(manager ? il::get<Object*>(manager, "BackedInstanceObjects", nullptr) : nullptr)) {
        Object* data = set ? il::get<Object*>(set, "PositionData", nullptr) : nullptr;
        if (!il::alive(data) || (source && data != source)) continue;
        if (!source) source = data, copy = doubled(data);
        if (!copy) return false;
        il::setRef(set, "PositionData", copy);
        forest.sets.emplace_back().set(set);
    }
    if (!copy) return false;
    forest.source.set(source), forest.copy.set(copy), forest.users = 1;
    return true;
}

static bool fells(const Place& p, Vec3 tree) {
    if (cleared(p, tree, 0.9f)) return true;
    Spot l = toLocal(p, spot(tree));
    return std::any_of(p.fell.begin(), p.fell.end(), [&](auto& f) { return std::hypot(f.x - l.x, f.z - l.z) < 0.6f; });
}

static void trees(const Place& p, Built& b) {
    if (p.clear.empty() && p.fell.empty()) return;
    if (!enterForest()) return logf("places: the trees could not be moved");
    b.inForest = true;
    int count = 0;
    Object* colors = pixelsOf(forest.copy.object, count);
    Pixel* at = colors ? (Pixel*)((char*)colors + 0x20) : nullptr;
    for (int i = 0; i < count; i++)
        if (at[i].a > 0 && at[i].g > -800 && fells(p, {at[i].r, at[i].g, at[i].b})) b.felled.push_back({i, at[i].g}), at[i].g = -900;
    if (!b.felled.empty()) showPixels(forest.copy.object, colors);
    logf("places: %s, %d trees cleared", p.id.c_str(), (int)b.felled.size());
}

static void replant(Built& b) {
    if (!b.inForest) return;
    b.inForest = false, forest.users--;
    int count = 0;
    if (forest.users > 0) {
        Object* colors = b.felled.empty() ? nullptr : pixelsOf(forest.copy.object, count);
        for (auto& [index, height] : b.felled)
            if (index < count) ((Pixel*)((char*)colors + 0x20))[index].g = height;
        if (colors) showPixels(forest.copy.object, colors);
        return b.felled.clear();
    }
    for (auto& set : forest.sets) {
        if (il::alive(set.object) && il::alive(forest.source.object)) il::setRef(set.object, "PositionData", forest.source.object);
        set.set(nullptr);
    }
    forest.sets.clear(), b.felled.clear();
    destroy(forest.copy);
    forest.source.set(nullptr), forest.users = 0;
}

static void rustles(const Place& p, Built& b) {
    if (p.clear.empty() && p.fell.empty()) return;
    Object* folder = il::callStatic(unity("GameObject"), "Find", {il::str("Map/Map Sounds/Tree rustle sounds")});
    Object* t = transformOf(folder);
    int n = t ? il::value(il::call(t, "get_childCount"), 0) : 0;
    for (int i = 0; i < n; i++) {
        Object* child = il::call(t, "GetChild", {&i});
        if (!il::alive(child) || !fells(p, vec(child, "get_position"))) continue;
        Object* o = objectOf(child);
        if (!il::value(il::call(o, "get_activeSelf"), false)) continue;
        active(o, false);
        b.rustles.emplace_back().set(o);
    }
    logf("places: %d tree sounds off", (int)b.rustles.size());
}

using SetLayer = void (*)(Object*, int, int, int, int, int, Object*);
static SetLayer setLayer() {
    static auto fn = (SetLayer)il::engine("UnityEngine.TerrainData::Internal_SetDetailLayer");
    return fn;
}

static Object* readLayer(const Lawn& l) {
    int x = l.x, z = l.z, wide = l.wide, deep = l.deep, layer = 0;
    return il::call(l.data.object, "GetDetailLayer", {&x, &z, &wide, &deep, &layer}, "Int32,Int32,Int32,Int32,Int32");
}

static bool lawnAt(const Place& p, Lawn& l, Vec3& corner, float& cell) {
    Vec3 low{1e9f, 0, 1e9f}, high{-1e9f, 0, -1e9f};
    for (auto& c : p.clear) {
        Spot w = toWorld(p, c);
        low.x = std::min(low.x, w.x), low.z = std::min(low.z, w.z), high.x = std::max(high.x, w.x), high.z = std::max(high.z, w.z);
    }
    for (Object* terrain : everything(unity("Terrain"))) {
        Object* data = il::alive(terrain) ? il::call(terrain, "get_terrainData") : nullptr;
        if (!il::alive(data)) continue;
        Vec3 at = vec(transformOf(terrain), "get_position"), size = il::value(il::call(data, "get_size"), Vec3{});
        int cells = il::value(il::call(data, "get_detailResolution"), 0);
        if (cells < 64 || size.x < 1 || low.x < at.x || low.z < at.z || high.x > at.x + size.x || high.z > at.z + size.z) continue;
        cell = size.x / cells, corner = at;
        l.x = int((low.x - at.x) / cell), l.z = int((low.z - at.z) / cell);
        l.wide = std::min(cells - l.x, int((high.x - at.x) / cell) + 1 - l.x), l.deep = std::min(cells - l.z, int((high.z - at.z) / cell) + 1 - l.z);
        l.data.set(data);
        return true;
    }
    return false;
}

static void lawn(const Place& p, Built& b) {
    if (p.clear.empty()) return;
    Vec3 corner;
    float cell = 0;
    Lawn& l = b.lawn;
    if (!setLayer() || !lawnAt(p, l, corner, cell)) return logf("places: the grass stays");
    Object *was = readLayer(l), *cut = readLayer(l);
    if (!was || !cut || was == cut) return l.data.set(nullptr);
    l.was.set(was);
    int* at = (int*)((char*)cut + 0x20);
    int gone = 0;
    for (int z = 0; z < l.deep; z++)
        for (int x = 0; x < l.wide; x++) {
            Spot here = toLocal(p, {corner.x + (l.x + x + 0.5f) * cell, 0, corner.z + (l.z + z + 0.5f) * cell});
            int& grass = at[z * l.wide + x];
            if (grass > 0 && within(p.clear, here.x, here.z)) grass = 0, gone++;
        }
    setLayer()(l.data.object, l.x, l.z, l.wide, l.deep, 0, cut);
    logf("places: grass cut in %d of %d cells", gone, l.wide * l.deep);
}

static void regrow(Lawn& l) {
    if (il::alive(l.data.object) && l.was.object && setLayer()) setLayer()(l.data.object, l.x, l.z, l.wide, l.deep, 0, l.was.object);
    l.data.set(nullptr), l.was.set(nullptr);
}

using SetHeights = void (*)(Object*, int, int, int, int, Object*);
static SetHeights setHeights() {
    static auto fn = (SetHeights)il::engine("UnityEngine.TerrainData::Internal_SetHeights");
    return fn;
}

static Object* readHeights(const Lawn& l) {
    int x = l.x, z = l.z, wide = l.wide, deep = l.deep;
    return il::call(l.data.object, "GetHeights", {&x, &z, &wide, &deep}, "Int32,Int32,Int32,Int32");
}

void sink(const Place& p, Built& b) {
    Lawn& l = b.ground;
    if (il::alive(l.data.object) || p.solids.empty() || !setHeights()) return;
    float far_ = 0;
    for (auto& s : p.solids) far_ = std::max(far_, std::hypot(s.at.x, s.at.z) + std::hypot(s.size.x, s.size.z) / 2);
    for (Object* terrain : everything(unity("Terrain"))) {
        Object* data = il::alive(terrain) ? il::call(terrain, "get_terrainData") : nullptr;
        if (!il::alive(data)) continue;
        Vec3 at = vec(transformOf(terrain), "get_position"), scale = vec(data, "get_heightmapScale");
        int points = il::value(il::call(data, "get_heightmapResolution"), 0);
        if (points < 33 || points > 8193 || scale.x < 0.01f || scale.y < 1 || scale.z < 0.01f) continue;
        int x0 = int((p.at.x - far_ - at.x) / scale.x), z0 = int((p.at.z - far_ - at.z) / scale.z), x1 = int((p.at.x + far_ - at.x) / scale.x) + 1, z1 = int((p.at.z + far_ - at.z) / scale.z) + 1;
        if (x0 < 0 || z0 < 0 || x1 >= points || z1 >= points) continue;
        l.x = x0, l.z = z0, l.wide = x1 - x0 + 1, l.deep = z1 - z0 + 1, l.data.set(data);
        Object *was = readHeights(l), *cut = readHeights(l);
        if (!was || !cut || was == cut) return l.data.set(nullptr);
        float* high = (float*)((char*)cut + 0x20);
        int count = 0;
        for (int z = 0; z < l.deep; z++)
            for (int x = 0; x < l.wide; x++) {
                float& here = high[z * l.wide + x];
                float now = at.y + here * scale.y, low = groundCut(p, {at.x + (l.x + x) * scale.x, now, at.z + (l.z + z) * scale.z});
                if (low < now) here = std::max(0.f, (low - at.y) / scale.y), count++;
            }
        if (!count) return l.data.set(nullptr);
        l.was.set(was);
        setHeights()(data, l.x, l.z, l.wide, l.deep, cut);
        return logf("places: ground lowered at %d points under %s", count, p.id.c_str());
    }
}

static void rise(Lawn& l) {
    if (il::alive(l.data.object) && l.was.object && setHeights()) setHeights()(l.data.object, l.x, l.z, l.wide, l.deep, l.was.object);
    l.data.set(nullptr), l.was.set(nullptr);
}

static void mowAll(const garden::Plan& p, Built& b) {
    if (p.grass.empty() || !setLayer()) return;
    Lawn& l = b.lawn;
    for (Object* terrain : everything(unity("Terrain"))) {
        Object* data = il::alive(terrain) ? il::call(terrain, "get_terrainData") : nullptr;
        if (!il::alive(data)) continue;
        Vec3 at = vec(transformOf(terrain), "get_position"), size = il::value(il::call(data, "get_size"), Vec3{});
        int cells = il::value(il::call(data, "get_detailResolution"), 0), gone = 0;
        if (cells < 64 || cells > 4096 || size.x < 1) continue;
        float cell = size.x / cells;
        int x0 = cells, z0 = cells, x1 = -1, z1 = -1;
        garden::mow(p, at.x, at.z, cell, [&](int x, int z) {
            if (x < 0 || z < 0 || x >= cells || z >= cells) return;
            x0 = std::min(x0, x), z0 = std::min(z0, z), x1 = std::max(x1, x), z1 = std::max(z1, z);
        });
        if (x1 < x0) continue;
        l.x = x0, l.z = z0, l.wide = x1 - x0 + 1, l.deep = z1 - z0 + 1, l.data.set(data);
        Object *was = readLayer(l), *cut = readLayer(l);
        if (!was || !cut || was == cut) return l.data.set(nullptr);
        l.was.set(was);
        int* grass = (int*)((char*)cut + 0x20);
        garden::mow(p, at.x, at.z, cell, [&](int x, int z) {
            if (x < x0 || z < z0 || x > x1 || z > z1) return;
            int& here = grass[(z - z0) * l.wide + x - x0];
            if (here > 0) here = 0, gone++;
        });
        setLayer()(l.data.object, l.x, l.z, l.wide, l.deep, 0, cut);
        return logf("garden: grass cut in %d cells of %.2f m", gone, cell);
    }
    logf("garden: no grass found");
}

bool tend(const garden::Plan& p, Built& b) {
    if (p.trees.empty() && p.grass.empty()) return true;
    if (!enterForest()) return false;
    b.inForest = true;
    int count = 0, moved = 0, gone = 0, sounds = 0;
    Object* colors = pixelsOf(forest.copy.object, count);
    Pixel* at = colors ? (Pixel*)((char*)colors + 0x20) : nullptr;
    for (int i = 0; i < count; i++) {
        const garden::Tree* t = at[i].a > 0 && at[i].g > -800 ? garden::treeAt(p, at[i].r, at[i].b) : nullptr;
        if (!t) continue;
        if (t->gone()) b.felled.push_back({i, at[i].g}), at[i].g = -900, gone++;
        else at[i].r += t->dx, at[i].b += t->dz, moved++;
    }
    if (moved + gone) showPixels(forest.copy.object, colors);
    Object* t = transformOf(il::callStatic(unity("GameObject"), "Find", {il::str("Map/Map Sounds/Tree rustle sounds")}));
    int n = t ? il::value(il::call(t, "get_childCount"), 0) : 0;
    for (int i = 0; i < n; i++) {
        Object* child = il::call(t, "GetChild", {&i});
        if (!il::alive(child)) continue;
        Vec3 where = vec(child, "get_position");
        const garden::Tree* tree = garden::treeAt(p, where.x, where.z);
        if (!tree) continue;
        sounds++;
        if (tree->gone()) active(objectOf(child), false);
        else where.x += tree->dx, where.z += tree->dz, il::call(child, "set_position", {&where});
    }
    logf("garden: %d trees moved, %d cut, %d trunks with them", moved, gone, sounds);
    mowAll(p, b);
    return true;
}

void untend(Built& b) { replant(b), regrow(b.lawn); }

using Step = void (*)(const Place&, Built&);

void buildStep(const Place& p, Built& b) {
    if (b.done || b.failed) return;
    int s = b.step++, levels = (int)p.levels.size();
    if (s == 0) {
        Object* root = findDonors() ? empty(("leet place " + p.id).c_str(), nullptr) : nullptr;
        if (!root) return void(b.failed = true);
        b.root.set(root);
        return place(root, vec(p.at), turnOf(p));
    }
    if (s <= levels) {
        if (!attachLevel(p, b, s - 1)) b.failed = true;
        return;
    }
    static const Step steps[] = {switchLevels, solids, plates, makeLamps, button, barrier, mapName, trees, rustles, lawn};
    if (s - levels - 1 < (int)std::size(steps)) return steps[s - levels - 1](p, b);
    b.done = true;
}

void remove(Built& b) {
    replant(b);
    regrow(b.lawn), rise(b.ground);
    for (auto& r : b.rustles) active(r.object, true), r.set(nullptr);
    for (auto* many : {&b.plates, &b.lamps})
        for (auto& h : *many) h.set(nullptr);
    b.prompt.set(nullptr), b.label.set(nullptr);
    destroy(b.root);
    b = {};
}
}
