#include "cars.hpp"
#include "garage.hpp"
#include <algorithm>
#include <cmath>
#include <map>

namespace garage {
struct Touched { il::Held renderer; int index = 0; };
struct Level { const char* field; float base = 0, wrote = 0; bool on = false; };

struct Fit {
    std::string key;
    il::Held vehicle;
    std::vector<Touched> touched;
    std::vector<Bent> bent;
    std::string dents;
    Level levels[2] = {{"TopSpeed"}, {"BrakeForceMultiplier"}};
    il::Held curve, stock, smoke;
    float torque = 1, stretch = 1;
};
static std::map<Object*, Fit> fits;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static void destroy(Object* o) {
    if (il::alive(o)) il::callStatic(unity("Object"), "Destroy", {o}, "Object");
}

static bool holds(const std::string& text, const char* word) { return text.find(word) != std::string::npos; }
static bool isRim(const cars::Surface& s) {
    if (!s.wheel) return false;
    for (const char* word : {"rim", "metal_", "alloy", "chrome", "cream", "steel"})
        if (holds(s.material, word)) return true;
    return false;
}
static bool isGlass(const cars::Surface& s) { return s.material == "glass" || holds(s.material, "window"); }

struct Coat { float r = 1, g = 1, b = 1, a = 1, metallic = -1, smooth = -1; };

static void coat(Fit& f, Object* renderer, int index, const Coat& c) {
    static Class* type = unity("MaterialPropertyBlock");
    il::Held block;
    block.set(il::create(type));
    bool ok = false;
    if (block.object) il::call(block.object, ".ctor", {}, nullptr, &ok);
    float colour[4] = {c.r, c.g, c.b, c.a}, metallic = c.metallic, smooth = c.smooth;
    if (ok) {
        il::call(block.object, "SetColor", {il::str("_BaseColor"), colour}, "String,Color");
        if (metallic >= 0) il::call(block.object, "SetFloat", {il::str("_Metallic"), &metallic}, "String,Single");
        if (smooth >= 0) il::call(block.object, "SetFloat", {il::str("_Smoothness"), &smooth}, "String,Single");
        il::call(renderer, "SetPropertyBlock", {block.object, &index}, nullptr, &ok);
    }
    block.set(nullptr);
    static bool told;
    if (!told) told = true, logf("garage: paint on a car %s", ok ? "ok" : "failed");
    if (!ok) return;
    f.touched.push_back({{}, index});
    f.touched.back().renderer.set(renderer);
}

static Coat plain(Object* renderer, int index) {
    Coat c;
    auto all = il::array(il::call(renderer, "get_sharedMaterials"));
    if (index < 0 || index >= (int)all.size() || !il::alive(all[index])) return c;
    struct Tone { float v[4] = {1, 1, 1, 1}; };
    Tone t = il::value(il::call(all[index], "GetColor", {il::str("_BaseColor")}, "String"), Tone{});
    c.r = t.v[0], c.g = t.v[1], c.b = t.v[2], c.a = t.v[3];
    c.smooth = il::value(il::call(all[index], "GetFloat", {il::str("_Smoothness")}, "String"), -1.f);
    return c;
}

static void tint(Coat& c, unsigned rgb) { c.r = (rgb >> 16 & 255) / 255.f, c.g = (rgb >> 8 & 255) / 255.f, c.b = (rgb & 255) / 255.f; }

static void body(Fit& f, Object* vehicle, const Car& car, float bad) {
    static const float finish[][2] = {{-1, -1}, {0.05f, 0.95f}, {0.05f, 0.55f}, {0, 0.08f}, {0.65f, 0.82f}};
    int paint = car.at(Work::Paint), kind = car.at(Work::Finish);
    if (!paint && !kind && bad <= 0) return;
    Object* colour = il::get<Object*>(vehicle, "Color", nullptr);
    for (Object* entry : il::array(il::alive(colour) ? il::get<Object*>(colour, "BodyMeshes", nullptr) : nullptr)) {
        Object* renderer = entry ? il::get<Object*>(entry, "Renderer", nullptr) : nullptr;
        int index = entry ? il::get<int>(entry, "MaterialIndex", 0) : 0;
        if (!il::alive(renderer)) continue;
        Coat c = plain(renderer, index);
        if (paint) tint(c, choices(Work::Paint)[paint].rgb);
        if (kind) c.metallic = finish[kind][0], c.smooth = finish[kind][1];
        float dirt = 1 - 0.35f * bad;
        c.r *= dirt, c.g *= dirt * (1 - 0.04f * bad), c.b *= dirt * (1 - 0.1f * bad);
        if (c.smooth >= 0) c.smooth *= 1 - 0.7f * bad;
        coat(f, renderer, index, c);
    }
}

static void rimsAndGlass(Fit& f, Object* vehicle, const Car& car) {
    int rims = car.at(Work::Wheels), shade = car.at(Work::Tint);
    if (!rims && !shade) return;
    static const float dark[] = {0, 0.45f, 0.75f, 0.93f};
    int metal = 0, panes = 0;
    for (auto& s : cars::surfacesOf(vehicle)) {
        if (rims && isRim(s)) {
            Coat c;
            tint(c, choices(Work::Wheels)[rims].rgb);
            c.metallic = rims >= 3 ? 1.f : 0.1f, c.smooth = rims == 5 ? 0.93f : rims >= 3 ? 0.75f : 0.6f;
            coat(f, s.renderer, s.index, c), metal++;
        }
        if (shade && isGlass(s)) {
            Coat c = plain(s.renderer, s.index);
            float keep = 1 - dark[shade];
            c.r = c.r * keep + 0.012f, c.g = c.g * keep + 0.013f, c.b = c.b * keep + 0.014f;
            c.a = std::max(c.a, dark[shade]), c.smooth = std::max(c.smooth, 0.9f);
            coat(f, s.renderer, s.index, c), panes++;
        }
    }
    static bool told;
    if (!told) told = true, logf("garage: %d rim surfaces, %d windows on this car", metal, panes);
}

static Object* bent(Object* old, float time, float value) {
    Object* made = old ? il::create(unity("AnimationCurve")) : nullptr;
    bool ok = false;
    if (made) il::call(made, ".ctor", {}, nullptr, &ok);
    int n = ok ? il::value(il::call(old, "get_length"), 0) : 0;
    if (n < 1 || n > 16) return nullptr;
    for (int i = 0; i < n; i++) {
        Object* key = il::call(old, "get_Item", {&i});
        if (!key) return nullptr;
        const float* raw = (const float*)il::unbox(key);
        float t = raw[0] * time, v = raw[1] * value;
        il::call(made, "AddKey", {&t, &v}, "Single,Single");
    }
    return il::value(il::call(made, "get_length"), 0) == n ? made : nullptr;
}

static void hold(Object* vehicle, Level& l, float times) {
    float now = il::get<float>(vehicle, l.field, 0.f);
    if (!l.on || now != l.wrote) l.base = now, l.on = true;
    float want = l.base * times;
    if (now != want && il::write(vehicle, l.field, want)) now = want;
    l.wrote = now;
}

static void drive(Fit& f, Object* vehicle, const Drive& d) {
    if (d.torque == 1 && d.top == 1 && d.brake == 1 && !f.levels[0].on) return;
    hold(vehicle, f.levels[0], d.top);
    hold(vehicle, f.levels[1], d.brake);
    Object* now = il::get<Object*>(vehicle, "motorTorque", nullptr);
    if (now == f.curve.object && now && f.torque == d.torque && f.stretch == d.top) return;
    if (now != f.curve.object) f.stock.set(now);
    il::Held made;
    made.set(bent(f.stock.object, d.top, d.torque));
    if (made.object && il::setRef(vehicle, "motorTorque", made.object)) f.curve.set(made.object), f.torque = d.torque, f.stretch = d.top;
    made.set(nullptr);
}

static void smoke(Fit& f, Object* vehicle, bool on) {
    if (on == il::alive(f.smoke.object)) return;
    if (!on) return destroy(f.smoke.object), f.smoke.set(nullptr);
    bool hidden = true;
    Object* effects = il::call(vehicle, "GetComponentInChildren", {il::typeOf(il::cls("ScheduleOne.Vehicles", "VehicleFX")), &hidden}, "Type");
    auto pipes = il::array(il::alive(effects) ? il::get<Object*>(effects, "exhaustFX", nullptr) : nullptr);
    Object* pipe = !pipes.empty() && il::alive(pipes[0]) ? il::call(pipes[0], "get_gameObject") : nullptr;
    Object* parent = transformOf(vehicle);
    static bool told;
    if (!told) told = true, logf("garage: engine smoke %s", pipe && parent ? "ok" : "has no exhaust to copy");
    if (!pipe || !parent) return;
    Object* made = il::callStatic(unity("Object"), "Instantiate", {pipe, parent}, "Object,Transform");
    if (!il::alive(made)) return;
    f.smoke.set(made);
    Vec3 size = il::value(il::call(vehicle, "get_BoundingBoxDimensions"), Vec3{1.8f, 1.4f, 4});
    Vec3 at{0, size.y * 0.25f, size.z * 0.34f};
    Quat up{-0.7071f, 0, 0, 0.7071f};
    float dark[4] = {0.1f, 0.1f, 0.1f, 0.55f};
    bool yes = true;
    Object* t = il::call(made, "get_transform");
    il::call(t, "set_localPosition", {&at});
    il::call(t, "set_localRotation", {&up});
    il::call(made, "SetActive", {&yes});
    Object* particles = il::call(made, "GetComponent", {il::typeOf(unity("ParticleSystem"))}, "Type");
    if (!il::alive(particles)) return;
    il::call(particles, "set_startColor", {dark});
    il::call(particles, "Play");
}

static void wipe(Fit& f) {
    Object* none = nullptr;
    for (auto& t : f.touched) {
        if (il::alive(t.renderer.object)) il::call(t.renderer.object, "SetPropertyBlock", {none, &t.index});
        t.renderer.set(nullptr);
    }
    f.touched.clear();
    f.key.clear();
}

static void flatten(Fit& f) {
    for (auto& b : f.bent) {
        if (il::alive(b.filter.object) && il::alive(b.was.object)) il::call(b.filter.object, "set_sharedMesh", {b.was.object});
        destroy(b.copy.object);
        b.filter.set(nullptr), b.was.set(nullptr), b.copy.set(nullptr);
    }
    f.bent.clear();
    f.dents.clear();
}

static bool choosingPaint() {
    static Class* type = il::cls("ScheduleOne.UI", "VehicleModMenu");
    Object* menu = il::singleton(type);
    return menu && il::value(il::call(menu, "get_IsOpen"), false);
}

static void finish(Object* vehicle, Fit& f) {
    wipe(f), flatten(f);
    destroy(f.smoke.object), f.smoke.set(nullptr);
    if (il::alive(vehicle)) {
        for (auto& l : f.levels)
            if (l.on && il::get<float>(vehicle, l.field, 0.f) == l.wrote) il::write(vehicle, l.field, l.base);
        if (f.curve.object && il::get<Object*>(vehicle, "motorTorque", nullptr) == f.curve.object) il::setRef(vehicle, "motorTorque", f.stock.object);
    }
    f.curve.set(nullptr), f.stock.set(nullptr), f.vehicle.set(nullptr);
}

void release(Object* vehicle) {
    auto it = fits.find(vehicle);
    if (it == fits.end()) return;
    finish(vehicle, it->second);
    fits.erase(it);
}

void fitLeave() {
    for (auto& [vehicle, f] : fits) finish(vehicle, f);
    fits.clear();
}

void fit(Object* vehicle, const Car& car) {
    std::erase_if(fits, [](auto& one) {
        if (il::alive(one.first)) return false;
        finish(one.first, one.second);
        return true;
    });
    if (car.plain()) return release(vehicle);
    Fit& f = fits[vehicle];
    f.vehicle.set(vehicle);
    bool hurts = rulesNow().damage;
    float bad = hurts && car.damage >= 0.08f ? car.damage : 0;
    drive(f, vehicle, driveOf(car, hurts));
    smoke(f, vehicle, bad >= 0.6f);
    Object* colour = il::get<Object*>(vehicle, "Color", nullptr);
    Car seen = car;
    if (car.at(Work::Paint) && choosingPaint()) seen.level[(int)Work::Paint] = 0;
    seen.damage = std::floor(bad * 20) / 20;
    int stage = bad > 0 ? wear(car.damage) : 0;
    std::string dents = stage ? cars::styleOf(vehicle) + "|" + std::to_string(car.seed) + "|" + std::to_string(stage) : "";
    if (dents != f.dents) {
        flatten(f);
        f.dents = dents;
        if (stage) dentsOn(vehicle, car, f.bent);
    }
    std::string key = textOf(seen) + "|" + cars::styleOf(vehicle) + "|" + std::to_string(il::alive(colour) ? il::get<int>(colour, "displayedColor", -1) : -1);
    if (key == f.key) return;
    wipe(f);
    f.key = key;
    body(f, vehicle, seen, seen.damage);
    rimsAndGlass(f, vehicle, car);
}
}
