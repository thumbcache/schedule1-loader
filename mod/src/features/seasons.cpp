#include "seasons.hpp"
#include "camera_cast.hpp"
#include "gangs.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include "seasons_core.hpp"
#include "style.hpp"
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <map>
#include <memory>
#include <utility>

namespace seasons {
using Pictures = std::vector<std::vector<uint8_t>>;
struct Change {
    il::Held target, was, made;
    std::string picture, tint;
    Tint before, after;
    bool layer = false;
    Kind kind = Kind::None;
};
struct Job {
    il::Held target, was;
    std::string picture, tint;
    Kind kind = Kind::None;
    Tint before;
    bool layer = false;
    int wide = 0, high = 0;
    Season season = Season::Summer;
    std::future<Pictures> work;
};
struct Dyed { il::Held target; std::string name; Tint was; };
struct Sky { il::Held object, mesh, points, look, filter; bool shown = false, failed = false; std::vector<V3> spots; };
static std::atomic<int> choice{0};
static std::atomic<bool> dirty{false}, falling{true};
static auto& changes_ = *new std::vector<std::unique_ptr<Change>>;
static auto& jobs = *new std::vector<std::unique_ptr<Job>>;
static auto& dyed = *new std::vector<std::unique_ptr<Dyed>>;
static auto& skies = *new std::array<Sky, 2>;
static auto& roofs = *new Roofs;
static il::Held weather;
static int painted = -1, active = (int)Season::Summer, told = -1, next_, late;
static float settle, clockNow, amount;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-seasons.ini"; }
static void load() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);) {
        if (line.rfind("season=", 0) == 0) choice = std::clamp(std::atoi(line.c_str() + 7), 0, 5);
        if (line.rfind("falling=", 0) == 0) falling = line != "falling=0";
    }
}
static void save() { std::ofstream(file()) << "season=" << choice << "\nfalling=" << falling << '\n'; }

int current() { return active; }
float weigh(int season, float rain, float storm) { return rainWeight((Season)season, rain, storm); }

static void toss(il::Held& h) {
    if (il::alive(h.object)) il::callStatic(unity("Object"), "Destroy", {h.object}, "Object");
    h.set(nullptr);
}

static Object* layerPicture(Object* layer) {
    static auto get = (Object * (*)(Object*)) il::engine("UnityEngine.TerrainLayer::get_diffuseTexture");
    return get && il::alive(layer) ? get(layer) : nullptr;
}

static void layerSet(Object* layer, Object* picture, float smooth) {
    static auto set = (void (*)(Object*, Object*))il::engine("UnityEngine.TerrainLayer::set_diffuseTexture");
    static auto shine = (void (*)(Object*, float))il::engine("UnityEngine.TerrainLayer::set_smoothness");
    if (set) set(layer, picture);
    if (shine && smooth >= 0) shine(layer, smooth);
}

static void restore() {
    for (auto& c : changes_) {
        if (il::alive(c->target.object) && il::alive(c->was.object)) {
            if (c->layer) layerSet(c->target.object, c->was.object, -1);
            else {
                il::call(c->target.object, "SetTexture", {il::str(c->picture), c->was.object}, "String,Texture");
                if (!c->tint.empty()) il::call(c->target.object, "SetColor", {il::str(c->tint), &c->before}, "String,Color");
            }
        }
        toss(c->made), c->target.set(nullptr), c->was.set(nullptr);
    }
    changes_.clear();
    for (auto& d : dyed) {
        if (il::alive(d->target.object)) il::call(d->target.object, "SetColor", {il::str(d->name), &d->was}, "String,Color");
        d->target.set(nullptr);
    }
    dyed.clear();
}

static void dropJobs() {
    for (auto& j : jobs) {
        if (j->work.valid()) j->work.wait();
        j->target.set(nullptr), j->was.set(nullptr);
    }
    jobs.clear();
}

static std::vector<Object*> everything(Class* type) { return type ? il::array(il::callStatic(unity("Resources"), "FindObjectsOfTypeAll", {il::typeOf(type)}, "Type")) : std::vector<Object*>{}; }

static bool known(Object* target, const std::string& picture) {
    for (auto& c : changes_)
        if (c->target.object == target && c->picture == picture) return true;
    for (auto& j : jobs)
        if (j->target.object == target && j->picture == picture) return true;
    return false;
}

static void plan(Season s) {
    int count = 0;
    for (Object* m : everything(unity("Material"))) {
        if (!il::alive(m)) continue;
        std::string name = il::text(il::call(m, "get_name"));
        Kind kind = kindOf(name);
        if (!changes(kind, s)) continue;
        for (auto& dye : dyesOf(kind, s)) {
            if (std::any_of(dyed.begin(), dyed.end(), [&](auto& d) { return d->target.object == m && d->name == dye.name; })) continue;
            if (!il::value(il::call(m, "HasProperty", {il::str(dye.name)}, "String"), false)) continue;
            auto& d = dyed.emplace_back(std::make_unique<Dyed>());
            d->target.set(m), d->name = dye.name, d->was = il::value(il::call(m, "GetColor", {il::str(dye.name)}, "String"), Tint{});
            Tint to = dye.to;
            il::call(m, "SetColor", {il::str(dye.name), &to}, "String,Color");
        }
        for (auto& slot : slotsOf(kind, name)) {
            if (!il::value(il::call(m, "HasProperty", {il::str(slot.picture)}, "String"), false)) continue;
            Object* picture = il::call(m, "GetTexture", {il::str(slot.picture)}, "String");
            if (!il::alive(picture) || known(m, slot.picture)) continue;
            auto j = std::make_unique<Job>();
            j->target.set(m), j->was.set(picture), j->picture = slot.picture, j->kind = kind, j->season = s;
            if (slot.tint && il::value(il::call(m, "HasProperty", {il::str(slot.tint)}, "String"), false)) j->tint = slot.tint, j->before = il::value(il::call(m, "GetColor", {il::str(slot.tint)}, "String"), Tint{});
            jobs.push_back(std::move(j)), count++;
            break;
        }
    }
    for (Object* l : everything(unity("TerrainLayer"))) {
        Kind kind = il::alive(l) ? layerKind(il::text(il::call(l, "get_name"))) : Kind::None;
        Object* picture = changes(kind, s) ? layerPicture(l) : nullptr;
        if (!il::alive(picture) || known(l, "layer")) continue;
        auto j = std::make_unique<Job>();
        j->target.set(l), j->was.set(picture), j->picture = "layer", j->kind = kind, j->season = s, j->layer = true;
        jobs.push_back(std::move(j)), count++;
    }
    if (count) logf("seasons: %s, %d surfaces to paint", nameOf(s), count);
}

static bool stacked(Object* picture) { return il::isA(picture, unity("Texture2DArray")); }

static std::vector<uint8_t> copyOf(Object* from, int w, int h) {
    std::vector<uint8_t> out;
    int deep = 0, format = 0, space = 2, argb = 4, zero = 0;
    Class* target = unity("RenderTexture");
    Object* small_ = il::callStatic(target, "GetTemporary", {&w, &h, &deep, &format, &space}, "Int32,Int32,Int32,RenderTextureFormat,RenderTextureReadWrite");
    Object* before = il::callStatic(target, "get_active");
    if (!il::alive(small_)) return out;
    il::Held kept;
    kept.set(il::create(unity("Texture2D")));
    bool mips = false, ok = false;
    if (kept.object) il::call(kept.object, ".ctor", {&w, &h, &argb, &mips}, "Int32,Int32,TextureFormat,Boolean", &ok);
    if (ok) {
        struct { float x, y, w, h; } all{0, 0, (float)w, (float)h};
        il::callStatic(unity("Graphics"), "Blit", {from, small_}, "Texture,RenderTexture");
        il::callStatic(target, "set_active", {small_});
        il::call(kept.object, "ReadPixels", {&all, &zero, &zero}, "Rect,Int32,Int32", &ok);
        Object* pixels = ok ? il::call(kept.object, "GetPixels32", {}, "") : nullptr;
        if (pixels) out.assign((uint8_t*)pixels + 0x20, (uint8_t*)pixels + 0x20 + (size_t)w * (size_t)h * 4);
        il::callStatic(target, "set_active", {before});
    }
    il::callStatic(target, "ReleaseTemporary", {small_});
    toss(kept);
    return out;
}

static Pictures read(Job& j) {
    Pictures out;
    int w = il::value(il::call(j.was.object, "get_width"), 0), h = il::value(il::call(j.was.object, "get_height"), 0), wide = w, high = h;
    while (w > 1024 || h > 1024) w /= 2, h /= 2;
    if (w < 4 || h < 4) return out;
    j.wide = w, j.high = h;
    if (!stacked(j.was.object)) {
        if (!il::isA(j.was.object, unity("Texture2D"))) return out;
        auto one = copyOf(j.was.object, w, h);
        if (!one.empty()) out.push_back(std::move(one));
        return out;
    }
    int deep = il::value(il::call(j.was.object, "get_depth"), 0), format = il::value(il::call(j.was.object, "get_graphicsFormat"), 0), flags = 0, zero = 0;
    for (int i = 0; i < deep && i < 8; i++) {
        il::Held page;
        page.set(il::create(unity("Texture2D")));
        bool ok = false;
        if (page.object) il::call(page.object, ".ctor", {&wide, &high, &format, &flags}, "Int32,Int32,GraphicsFormat,TextureCreationFlags", &ok);
        if (ok) il::callStatic(unity("Graphics"), "CopyTexture", {j.was.object, &i, &zero, page.object, &zero, &zero}, "Texture,Int32,Int32,Texture,Int32,Int32", &ok);
        auto one = ok ? copyOf(page.object, w, h) : std::vector<uint8_t>{};
        toss(page);
        if (one.empty()) return {};
        out.push_back(std::move(one));
    }
    return out;
}

static void finishLook(Object* made, Object* was) {
    int keep = 32, soft = 4, wrap = il::value(il::call(was, "get_wrapMode"), 0), filter = 2;
    il::call(made, "set_wrapMode", {&wrap}), il::call(made, "set_filterMode", {&filter}), il::call(made, "set_anisoLevel", {&soft}), il::call(made, "set_hideFlags", {&keep});
}

static Object* pictureOf(const Job& j, const std::vector<uint8_t>& bytes, bool seal) {
    Object *made = il::create(unity("Texture2D")), *raw = il::newArray(unity("Color32"), bytes.size() / 4);
    int w = j.wide, h = j.high, rgba = 4;
    bool mips = true, linear = false, ok = false;
    if (made && raw) il::call(made, ".ctor", {&w, &h, &rgba, &mips, &linear}, "Int32,Int32,TextureFormat,Boolean,Boolean", &ok);
    if (!ok) return nullptr;
    memcpy((char*)raw + 0x20, bytes.data(), bytes.size());
    il::call(made, "SetPixels32", {raw}, "Color32[]", &ok);
    bool open = false, fine = true;
    if (ok) il::call(made, "Apply", {&mips, &open}, "Boolean,Boolean", &ok);
    if (ok && seal && w % 4 == 0 && h % 4 == 0) il::call(made, "Compress", {&fine}, "Boolean");
    if (ok && seal) il::call(made, "Apply", {&open, &seal}, "Boolean,Boolean", &ok);
    finishLook(made, j.was.object);
    return ok ? made : nullptr;
}

static Object* picture(const Job& j, const Pictures& pages) {
    if (pages.size() == 1 && !stacked(j.was.object)) return pictureOf(j, pages[0], true);
    il::Held made;
    made.set(il::create(unity("Texture2DArray")));
    int w = j.wide, h = j.high, deep = (int)pages.size(), rgba = 4, levels = 1, zero = 0;
    for (int v = std::max(w, h); v > 1; v /= 2) levels++;
    bool mips = true, linear = false, ok = false;
    if (made.object) il::call(made.object, ".ctor", {&w, &h, &deep, &rgba, &mips, &linear}, "Int32,Int32,Int32,TextureFormat,Boolean,Boolean", &ok);
    for (int i = 0; i < deep && ok; i++) {
        il::Held page;
        page.set(pictureOf(j, pages[(size_t)i], false));
        ok = page.object != nullptr;
        for (int m = 0; m < levels && ok; m++) il::callStatic(unity("Graphics"), "CopyTexture", {page.object, &zero, &m, made.object, &i, &m}, "Texture,Int32,Int32,Texture,Int32,Int32", &ok);
        toss(page);
    }
    Object* out = ok ? made.object : nullptr;
    if (out) finishLook(out, j.was.object), made.set(nullptr);
    else toss(made);
    return out;
}

static Object* twin(const Job& j) {
    for (auto& c : changes_)
        if (c->was.object == j.was.object && c->kind == j.kind && !c->layer && !j.layer && il::alive(c->made.object) && !memcmp(&c->before, &j.before, sizeof(Tint))) return c->made.object;
    return nullptr;
}

static void apply(Job& j, Object* made) {
    auto c = std::make_unique<Change>();
    c->made.set(made), c->target.set(j.target.object), c->was.set(j.was.object);
    c->picture = j.picture, c->tint = j.tint, c->before = j.before, c->after = tintFor(j.kind, j.season, j.before), c->layer = j.layer, c->kind = j.kind;
    if (c->layer) layerSet(c->target.object, made, 0.05f);
    else {
        il::call(c->target.object, "SetTexture", {il::str(c->picture), made}, "String,Texture");
        if (!c->tint.empty()) il::call(c->target.object, "SetColor", {il::str(c->tint), &c->after}, "String,Color");
    }
    changes_.push_back(std::move(c));
}

static void finish(Job& j, const Pictures& pages) {
    if (Object* made = pages.empty() || !il::alive(j.target.object) ? nullptr : picture(j, pages)) apply(j, made);
}

static void paintStep() {
    for (size_t i = 0; i < jobs.size() && i < 3; i++) {
        Job& j = *jobs[i];
        if (!j.work.valid()) {
            if (!il::alive(j.target.object) || !il::alive(j.was.object)) { j.target.set(nullptr), j.was.set(nullptr), jobs.erase(jobs.begin() + (long)i); return; }
            if (Object* same = twin(j)) { apply(j, same), j.target.set(nullptr), j.was.set(nullptr), jobs.erase(jobs.begin() + (long)i); return; }
            auto pages = std::make_shared<Pictures>(read(j));
            Tint was = j.tint.empty() ? Tint{} : j.before;
            j.work = std::async(std::launch::async, [pages, w = j.wide, h = j.high, k = j.kind, s = j.season, was] {
                for (auto& one : *pages) repaint(one, w, h, k, s, was);
                return std::move(*pages);
            });
            return;
        }
        if (j.work.wait_for(std::chrono::seconds(0)) != std::future_status::ready) continue;
        finish(j, j.work.get());
        j.target.set(nullptr), j.was.set(nullptr), jobs.erase(jobs.begin() + (long)i);
        if (jobs.empty()) logf("seasons: %d surfaces painted", (int)changes_.size());
        return;
    }
}

static Object* dot(bool leaf) {
    int size = 64, rgba = 4, keep = 32;
    bool mips = true, linear = false, sealed = true, ok = false;
    Object *made = il::create(unity("Texture2D")), *raw = il::newArray(unity("Color32"), (size_t)size * (size_t)size);
    if (made && raw) il::call(made, ".ctor", {&size, &size, &rgba, &mips, &linear}, "Int32,Int32,TextureFormat,Boolean,Boolean", &ok);
    if (!ok) return nullptr;
    uint8_t* to = (uint8_t*)raw + 0x20;
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++, to += 4) {
            float u = ((float)x + 0.5f) / 32 - 1, v = ((float)y + 0.5f) / 32 - 1, d = std::hypot(u, v), a = std::clamp((1 - d) * 1.6f, 0.f, 1.f);
            if (leaf) {
                float wide = 0.62f * std::pow(std::max(0.f, 1 - v * v), 0.8f) * (1 - 0.25f * v) + 0.03f * std::sin(v * 30);
                a = std::clamp((wide - std::fabs(u)) * 14, 0.f, 1.f);
                if (v < -0.7f) a = std::max(a, std::fabs(u) < 0.05f ? 1.f : 0.f);
            }
            float vein = leaf && (std::fabs(u) < 0.035f || std::fabs(std::fmod(std::fabs(u) * 0.8f + v + 4, 0.33f)) < 0.04f) ? 0.7f : 1;
            float r = leaf ? 0.72f * vein : 1, g = leaf ? 0.36f * vein : 1, b = leaf ? 0.1f * vein : 1;
            to[0] = (uint8_t)(r * a * 255), to[1] = (uint8_t)(g * a * 255), to[2] = (uint8_t)(b * a * 255), to[3] = (uint8_t)(a * 255);
        }
    il::call(made, "SetPixels32", {raw}, "Color32[]", &ok);
    if (ok) il::call(made, "Apply", {&mips, &sealed}, "Boolean,Boolean", &ok);
    il::call(made, "set_hideFlags", {&keep});
    return ok ? made : nullptr;
}

static Object* lookOf(bool leaf) {
    Object *shader = il::callStatic(unity("Shader"), "Find", {il::str("Universal Render Pipeline/Lit")}), *picture_ = dot(leaf), *made = il::alive(shader) && picture_ ? il::create(unity("Material")) : nullptr;
    bool ok = false, off = false;
    int keep = 32, queue = 3001;
    if (made) il::call(made, ".ctor", {shader}, "Shader", &ok);
    if (!ok) return nullptr;
    for (auto [name, v] : {std::pair{"_Surface", 1.f}, {"_Blend", 0.f}, {"_ZWrite", 0.f}, {"_AlphaClip", 0.f}, {"_Cull", 0.f}, {"_Metallic", 0.f}, {"_Smoothness", 0.f}, {"_SrcBlend", 1.f}, {"_DstBlend", 10.f}}) {
        float value = v;
        il::call(made, "SetFloat", {il::str(name), &value}, "String,Single");
    }
    for (const char* w : {"_SURFACE_TYPE_TRANSPARENT", "_ALPHAPREMULTIPLY_ON"}) il::call(made, "EnableKeyword", {il::str(w)}, "String");
    float white[4] = {1, 1, 1, leaf ? 1.f : 0.9f};
    il::call(made, "SetTexture", {il::str("_BaseMap"), picture_}, "String,Texture"), il::call(made, "SetColor", {il::str("_BaseColor"), white}, "String,Color");
    il::call(made, "set_renderQueue", {&queue}), il::call(made, "SetShaderPassEnabled", {il::str("ShadowCaster"), &off}), il::call(made, "set_hideFlags", {&keep});
    return made;
}

static bool raise(Sky& s, bool leaf) {
    if (il::alive(s.object.object)) return true;
    if (s.failed) return false;
    s.failed = true;
    size_t count = (size_t)(leaf ? leaves : flakes);
    Object *mesh = il::create(unity("Mesh")), *made = il::create(unity("GameObject")), *look = lookOf(leaf), *spots = il::newArray(unity("Vector3"), count * 4), *face = il::newArray(unity("Vector3"), count * 4), *uv = il::newArray(unity("Vector2"), count * 4), *index = il::newArray(il::cls("System", "Int32"), count * 6);
    bool a = false, b = false;
    int none = 0;
    if (!mesh || !made || !look || !spots || !face || !uv || !index) return false;
    il::call(mesh, ".ctor", {}, nullptr, &a), il::call(made, ".ctor", {il::str(leaf ? "leet leaves" : "leet snow")}, "String", &b);
    if (!a || !b) return false;
    s.mesh.set(mesh), s.object.set(made), s.look.set(look), s.points.set(spots);
    V3* n = (V3*)((char*)face + 0x20);
    float* t = (float*)((char*)uv + 0x20);
    int* k = (int*)((char*)index + 0x20);
    for (size_t i = 0; i < count; i++) {
        static constexpr float corner[] = {0, 0, 1, 0, 1, 1, 0, 1};
        static constexpr int order[] = {0, 2, 1, 0, 3, 2};
        for (int j = 0; j < 4; j++) n[i * 4 + (size_t)j] = {0, 1, 0}, t[(i * 4 + (size_t)j) * 2] = corner[j * 2], t[(i * 4 + (size_t)j) * 2 + 1] = corner[j * 2 + 1];
        for (int j = 0; j < 6; j++) k[i * 6 + (size_t)j] = (int)i * 4 + order[j];
    }
    il::call(mesh, "MarkDynamic");
    il::call(mesh, "set_vertices", {spots}), il::call(mesh, "set_normals", {face}), il::call(mesh, "set_uv", {uv}), il::call(mesh, "set_triangles", {index});
    Object *filter = il::call(made, "AddComponent", {il::typeOf(unity("MeshFilter"))}, "Type"), *renderer = il::call(made, "AddComponent", {il::typeOf(unity("MeshRenderer"))}, "Type");
    if (!il::alive(filter) || !il::alive(renderer)) return toss(s.object), false;
    il::call(filter, "set_sharedMesh", {mesh}), il::call(renderer, "set_sharedMaterial", {look}), il::call(renderer, "set_shadowCastingMode", {&none});
    s.failed = false, s.shown = true;
    return true;
}

static void lower(Sky& s) {
    toss(s.object), toss(s.mesh), toss(s.look), s.points.set(nullptr);
    s.shown = s.failed = false;
}

static void feel(V3 eye) {
    for (int i = 0, rays = 0; i < cells * cells && rays < 28; i++) {
        int gx, gz, at = next_ = (next_ + 1) % (cells * cells);
        if (!roofs.stale(at, eye, gx, gz)) continue;
        rays++;
        Vec3 from{((float)gx + 0.5f) * cell, eye.y + 40, ((float)gz + 0.5f) * cell}, down{0, -1, 0};
        struct { Vec3 at, normal; unsigned face; float away; float uv[2]; int collider; } hit{};
        float reach = 90;
        int mask = ~(1 << 2 | 1 << 5), ignore = 1;
        bool found = il::value(il::callStatic(unity("Physics"), "Raycast", {&from, &down, &hit, &reach, &mask, &ignore}, "Vector3,Vector3,RaycastHit,Single,Int32,QueryTriggerInteraction"), false);
        roofs.set(at, gx, gz, found ? hit.at.y : -1e6f);
    }
}

static void draw(const Frame& f, bool leaf, float much) {
    Sky& s = skies[(size_t)leaf];
    bool want = much > 0.01f;
    if (!want && !il::alive(s.object.object)) return;
    if (want && !raise(s, leaf)) return;
    if (std::exchange(s.shown, want) != want) il::call(s.object.object, "SetActive", {&want});
    if (!want) return;
    Object* eye = il::call(f.camera, "get_transform");
    V3 at = il::value(il::call(eye, "get_position"), V3{}), right = il::value(il::call(eye, "get_right"), V3{1, 0, 0}), up = il::value(il::call(eye, "get_up"), V3{0, 1, 0});
    fall(s.spots, roofs, at, right, up, clockNow, much, leaf);
    memcpy((char*)s.points.object + 0x20, s.spots.data(), s.spots.size() * sizeof(V3));
    struct { V3 middle, half; } box{at, {span, tall, span}};
    il::call(s.mesh.object, "set_vertices", {s.points.object}), il::call(s.mesh.object, "set_bounds", {&box});
}

static float snowing(int day, float hour) {
    if (!il::alive(weather.object)) weather.set(il::singleton(il::cls("ScheduleOne.Weather", "EnvironmentManager")));
    Object* now = il::alive(weather.object) ? il::get<Object*>(weather.object, "_currentWeatherConditions", nullptr) : nullptr;
    if (!now) return 0;
    auto v = [&](const char* name) { return il::get<float>(now, name, 0.f); };
    return snowfall(day, hour, v("Cloudy"), v("Foggy"), std::max({v("Rainy"), v("Stormy"), v("Sleet")}));
}

static void tick(const Frame& f) {
    if (dirty.exchange(false)) save();
    if (!il::alive(f.player) || !il::alive(f.camera) || (settle += f.dt) < 6) return;
    Object* time = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    int day = time ? il::value(il::call(time, "get_ElapsedDays"), 0) : 0, clock = time ? il::value(il::call(time, "get_CurrentTime"), 1200) : 1200, pick = choice;
    Season s = pick == 0 ? seasonOf(day) : pick == 5 ? Season::Summer : (Season)(pick - 1);
    active = pick == 5 ? -1 : (int)s;
    if (painted != (int)s) {
        dropJobs(), restore(), plan(s);
        painted = (int)s, late = 0, settle = 6;
        if (pick == 0 && told != (int)s && (told >= 0 || day % lasts == 0) && (told >= 0 || day > 0)) {
            gangs::News n;
            n.title = nameOf(s), n.line = newsOf(s);
            gangs::notify(n);
        }
        told = (int)s;
    }
    if (late < 2 && settle > 30.f * (float)(late + 1)) late++, plan(s);
    paintStep();
    if (f.paused) return;
    clockNow += f.dt;
    bool winter = s == Season::Winter && falling, autumn = s == Season::Autumn && falling;
    float want = winter ? snowing(day, (float)(clock / 100) + (float)(clock % 100) / 60) : 0;
    amount += (want - amount) * std::min(1.f, f.dt * 0.25f);
    if (winter || autumn || amount > 0.01f) {
        Vec3 eye = il::value(il::call(il::call(f.camera, "get_transform"), "get_position"), Vec3{});
        feel({eye.x, eye.y, eye.z});
    }
    draw(f, false, amount), draw(f, true, autumn ? 0.7f : 0);
}

static void leave() {
    dropJobs(), restore(), lower(skies[0]), lower(skies[1]), weather.set(nullptr);
    roofs = Roofs{}, painted = told = -1, active = (int)Season::Summer, settle = amount = 0, late = 0;
}

static void settings() {
    static const std::vector<std::string> names = {"Change every week", "Always spring", "Always summer", "Always autumn", "Always winter", "Off"};
    int now = choice;
    if (ui::gameDropdown("Seasons", names, now)) choice = std::clamp(now, 0, 5), dirty = true;
    bool show = falling;
    if (ui::gameTick("Falling snow and leaves", show)) falling = show, dirty = true;
    ui::hintText("Seven days each: summer, autumn, winter, spring. In winter it snows instead of raining.");
}
}

extern const Module seasonsModule;
const Module seasonsModule{.name = "Seasons", .load = seasons::load, .save = seasons::save, .tick = seasons::tick, .leave = seasons::leave, .settings = seasons::settings};
