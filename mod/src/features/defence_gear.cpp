#include "defence_gear.hpp"
#include "models.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <cmath>
#include <map>

namespace defence {
struct Fitted { std::string site; int door = 0; bool alarm = false, strap = false, camera = false; std::vector<il::Held> parts; };

static std::vector<Fitted> fitted;
static std::map<std::string, Vec3> mounts;
static il::Held voice, siren;
static bool searched, sounding;
static float quietFor;

Class* unity(const char* name) { return il::cls("UnityEngine", name); }
Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }
void destroy(il::Held& held) {
    if (il::alive(held.object)) il::callStatic(unity("Object"), "Destroy", {held.object}, "Object");
    held.set(nullptr);
}

Object* paint(float r, float g, float b, float metal, float smooth) {
    Object* pistol = weapons::findDefinition("m1911");
    Object* donor = pistol ? weapons::donorMaterial(il::get<Object*>(pistol, "Equippable", nullptr)) : nullptr;
    return donor ? models::material(donor, "", r, g, b, metal, smooth) : nullptr;
}

Object* model(Object* parent, const std::string& name, const std::vector<Object*>& paints) {
    Object* mesh = models::mesh("defence/" + name + ".mesh");
    if (!mesh || std::find(paints.begin(), paints.end(), nullptr) != paints.end()) return nullptr;
    return models::attach(parent, "leet " + name, mesh, paints, 0);
}

Object* empty(const char* name, Object* parent) {
    Object* made = il::create(unity("GameObject"));
    bool ok = false, world = false;
    il::call(made, ".ctor", {il::str(name)}, "String", &ok);
    if (ok && parent) il::call(transformOf(made), "SetParent", {parent, &world}, "Transform,Boolean");
    return ok ? made : nullptr;
}

static float dotFlat(Vec3 a, Vec3 b) { return a.x * b.x + a.z * b.z; }
static bool wallAt(Vec3 from, Vec3 way, float reach, Vec3& point) {
    struct Hit { Vec3 at, normal; unsigned face; float distance; float uv[2]; int collider; } hit{};
    int mask = ~((1 << 2) | (1 << 5)), ignore = 1;
    if (!il::value(il::callStatic(unity("Physics"), "Raycast", {&from, &way, &hit, &reach, &mask, &ignore}, "Vector3"), false)) return false;
    if (dotFlat(hit.normal, way) > -0.8f) return false;
    return point = hit.at, true;
}

static Vec3 mountAt(const Door& door, float side, float height) {
    Vec3 across{door.out.z, 0, -door.out.x}, back{-door.out.x, 0, -door.out.z}, base = door.at + across * side, found;
    for (float up : {height, height - 0.25f, height + 0.35f, height - 0.5f})
        if (wallAt(base + door.out * 1.6f + Vec3{0, up, 0}, back, 2.6f, found) && std::fabs(dotFlat(found - door.at, door.out)) < 0.6f) return found;
    return base + door.out * 0.12f + Vec3{0, height, 0};
}

Vec3 eyeOf(const std::string& code, int door, const Door& place) {
    std::string key = code + std::to_string(door);
    auto it = mounts.find(key);
    if (it == mounts.end()) it = mounts.emplace(key, mountAt(place, 0.75f, 2.55f)).first;
    return it->second;
}

static Quat facing(Vec3 out) {
    float half = std::atan2(out.x, out.z) / 2;
    return {0, std::sin(half), 0, std::cos(half)};
}

static void putAt(Object* object, Vec3 at, Quat turn) {
    il::call(transformOf(object), "set_position", {&at});
    il::call(transformOf(object), "set_rotation", {&turn});
}

static void keep(Fitted& f, Object* made, Vec3 at, Quat turn) {
    if (!made) return;
    f.parts.emplace_back().set(made);
    putAt(made, at, turn);
}

struct Leaf { Vec3 middle; float wide = 0, high = 0, front = 0; Object* transform = nullptr; };
static std::vector<Leaf> leavesOf(Object* door, const Door& place) {
    struct Box { Vec3 center, extents; };
    Vec3 across{place.out.z, 0, -place.out.x};
    std::vector<Leaf> out;
    for (Object* r : weapons::partsOf(door, "MeshRenderer")) {
        Object* t = transformOf(r);
        if (!t || !il::value(il::call(r, "get_enabled"), false)) continue;
        std::string name = il::text(il::call(t, "get_name"));
        if (name != "mansion door" && name.find("Door") == std::string::npos) continue;
        if (name.find("Handle") != std::string::npos || name.find("Frame") != std::string::npos) continue;
        Box b = il::value(il::call(r, "get_localBounds"), Box{});
        float low[3] = {1e9f, 1e9f, 1e9f}, top[3] = {-1e9f, -1e9f, -1e9f};
        for (int i = 0; i < 8; i++) {
            Vec3 corner{b.center.x + (i & 1 ? 1 : -1) * b.extents.x, b.center.y + (i & 2 ? 1 : -1) * b.extents.y, b.center.z + (i & 4 ? 1 : -1) * b.extents.z};
            Vec3 at = il::value(il::call(t, "TransformPoint", {&corner}, "Vector3"), Vec3{}) - place.at;
            float v[3] = {dotFlat(at, across), at.y, dotFlat(at, place.out)};
            for (int k = 0; k < 3; k++) low[k] = std::min(low[k], v[k]), top[k] = std::max(top[k], v[k]);
        }
        float wide = top[0] - low[0], high = top[1] - low[1], thick = top[2] - low[2];
        if (wide < 0.6f || wide > 1.9f || high < 1.5f || high > 4 || thick > 0.16f || std::fabs(top[2]) > 0.3f) continue;
        float side = (low[0] + top[0]) / 2;
        if (std::any_of(out.begin(), out.end(), [&](const Leaf& l) { return std::fabs(dotFlat(l.middle - place.at, across) - side) < 0.3f; })) continue;
        out.push_back({place.at + across * side + Vec3{0, (low[1] + top[1]) / 2, 0}, wide, high, top[2], t});
    }
    return out;
}

static void strapDoor(Fitted& f, Object* object, const Door& door) {
    Quat turn = facing(door.out);
    for (auto& leaf : leavesOf(object, door)) {
        Vec3 scale{(leaf.wide - 0.06f) / 0.87f, 1, 1};
        for (float up : {-0.35f, 0.17f, 0.39f}) {
            Object* made = model(nullptr, "strap", {paint(0.3f, 0.31f, 0.33f, 0.9f, 0.45f), paint(0.12f, 0.12f, 0.13f, 0.9f, 0.5f)});
            if (!made) return;
            f.parts.emplace_back().set(made);
            putAt(made, leaf.middle + door.out * leaf.front + Vec3{0, leaf.high * up, 0}, turn);
            il::call(transformOf(made), "set_localScale", {&scale});
            bool stay = true;
            il::call(transformOf(made), "SetParent", {leaf.transform, &stay}, "Transform,Boolean");
        }
    }
}

static void fit(const Site& site, int index, const Door& door) {
    Fitted f{site.code, index, site.alarm, site.door, site.camera, {}};
    Quat turn = facing(door.out);
    Object *shell = paint(0.82f, 0.82f, 0.79f, 0, 0.45f), *trim = paint(0.1f, 0.1f, 0.11f, 0, 0.5f);
    if (site.alarm && index == 0) keep(f, model(nullptr, "alarm", {shell, trim, paint(0.75f, 0.06f, 0.04f, 0, 0.85f)}), mountAt(door, -0.75f, 2.6f), turn);
    if (site.camera) keep(f, model(nullptr, "camera", {shell, trim, paint(0.02f, 0.03f, 0.06f, 0, 0.95f)}), eyeOf(site.code, index, door), turn);
    if (site.door) strapDoor(f, doorObject(site.code, index), door);
    logf("defence: %d parts put up at door %d of %s", (int)f.parts.size(), index + 1, site.code.c_str());
    fitted.push_back(std::move(f));
}

static void takeDown(Fitted& f) {
    for (auto& p : f.parts) destroy(p);
}

static bool matches(const Fitted& f, const Site* s) { return s && f.alarm == s->alarm && f.strap == s->door && f.camera == s->camera; }

static bool closed(const std::string& code, int index) {
    Object* door = doorObject(code, index);
    auto& all = doorsOf(code);
    return door && index < (int)all.size() && atRest(door, all[(size_t)index]) && !il::value(il::call(door, "get_IsOpen"), true) && il::value(il::call(door, "get_timeInCurrentState"), 0.f) > 2;
}

static void showGear(const State& s) {
    std::erase_if(fitted, [&](Fitted& f) {
        if (matches(f, siteOf(s, f.site))) return false;
        takeDown(f);
        return true;
    });
    for (auto& site : s.sites) {
        if (!site.alarm && !site.door && !site.camera) continue;
        auto& all = doorsOf(site.code);
        if (all.empty() || !someoneNear(site.code, 90)) continue;
        for (int i = 0; i < (int)all.size(); i++) {
            bool done = std::any_of(fitted.begin(), fitted.end(), [&](const Fitted& f) { return f.site == site.code && f.door == i; });
            if (!done && closed(site.code, i)) return fit(site, i, all[(size_t)i]);
        }
    }
}

static Object* clipNamed(const std::string& name) {
    for (Object* c : il::array(il::callStatic(unity("Resources"), "FindObjectsOfTypeAll", {il::typeOf(unity("AudioClip"))}, "Type")))
        if (il::alive(c) && il::text(il::call(c, "get_name")) == name) return c;
    return nullptr;
}

static void sound(bool on, Vec3 at) {
    if (on && !searched) {
        searched = true;
        Object* clip = clipNamed("megaphone_siren_c_02");
        siren.set(clip);
        logf("defence: siren sound %s", clip ? "ok" : "not found");
    }
    if (on && siren.object && !il::alive(voice.object)) {
        Object* manager = il::singleton(il::cls("ScheduleOne.Audio", "AudioManager"));
        int kind = 2;
        float loud = 0.6f;
        bool space = true, loop = true;
        voice.set(manager ? il::call(manager, "CreateAudioSourceController", {&kind, siren.object, &loud, &space}) : nullptr);
        if (il::alive(voice.object)) il::call(voice.object, "SetLoop", {&loop});
    }
    if (!il::alive(voice.object) || on == sounding) return;
    sounding = on;
    if (on) il::call(transformOf(voice.object), "set_position", {&at});
    il::call(voice.object, on ? "Play" : "Stop");
}

static void soundTick(const State& s, float dt) {
    const Raid& r = s.raid;
    const Site* site = siteOf(s, r.site);
    bool alarmed = options.siren && r.active() && site && site->alarm && !doorsOf(r.site).empty();
    quietFor = alarmed ? quietFor + dt : 0;
    bool on = alarmed && (quietFor < 12 || r.stage == Stage::Fight);
    sound(on, on ? doorsOf(r.site)[0].at + Vec3{0, 2.6f, 0} : Vec3{});
}

void gearTick(const State& s, float dt) {
    static float wait;
    soundTick(s, dt);
    if ((wait += dt) < 0.7f) return;
    wait = 0;
    showGear(s);
}

void removeGear() {
    for (auto& f : fitted) takeDown(f);
    fitted.clear(), mounts.clear();
    destroy(voice), siren.set(nullptr);
    searched = sounding = false, quietFor = 0;
}
}
