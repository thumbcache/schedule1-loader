#include "cars.hpp"
#include "car_seats.hpp"
#include "models.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

namespace cars {
std::atomic<float> trim{0};

struct Moved { il::Held transform; Vec3 was; };
struct Shape { il::Held collider, mesh; };
struct Hub { il::Held model, wheel, distant, caliper; float side = 1, drop = 0; };
struct Reference { const char* field; il::Held was; };
struct Number { const char* field; float was; };
struct Look { il::Held renderer; int index; std::string material; bool wheel; };

struct Skin {
    const Design* design = nullptr;
    il::Held vehicle, body, colour, lights, rim;
    seats::Rim steering;
    float steer = 0;
    std::vector<il::Held> hidden, made, kept, shell;
    std::vector<il::Held> level, wheelNear, wheelFar;
    std::vector<Hub> hubs;
    std::vector<Moved> moved;
    std::vector<Shape> shapes;
    std::vector<Reference> vehicleRefs, lightRefs, colourRefs;
    std::vector<Number> numbers;
    std::vector<Look> looks;
    float mass = 0, raised = 0;
    int shown = -1;
    ~Skin() {
        auto drop = [](il::Held& h) { h.set(nullptr); };
        for (auto* one : {&vehicle, &body, &colour, &lights, &rim}) drop(*one);
        for (auto* many : {&hidden, &made, &kept, &shell, &level, &wheelNear, &wheelFar})
            for (auto& h : *many) drop(h);
        for (auto& l : looks) drop(l.renderer);
        for (auto& m : moved) drop(m.transform);
        for (auto& s : shapes) drop(s.collider), drop(s.mesh);
        for (auto& h : hubs) drop(h.model), drop(h.wheel), drop(h.distant), drop(h.caliper);
        for (auto* many : {&vehicleRefs, &lightRefs, &colourRefs})
            for (auto& r : *many) drop(r.was);
    }
};

static Class* engineClass(const char* name) { return il::cls("UnityEngine", name); }
static bool usable(Object* o) { return il::alive(o); }

Object* transformOf(Object* component) {
    Object* t = usable(component) ? il::call(component, "get_transform") : nullptr;
    return usable(t) ? t : nullptr;
}
Vec3 position(Object* t) { return usable(t) ? il::value(il::call(t, "get_position"), Vec3{}) : Vec3{}; }
Quat rotation(Object* t) { return usable(t) ? il::value(il::call(t, "get_rotation"), Quat{}) : Quat{}; }

static Quat inverse(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }
static Quat times(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
static Vec3 turned(Quat q, Vec3 v) {
    Quat r = times(times(q, {v.x, v.y, v.z, 0}), inverse(q));
    return {r.x, r.y, r.z};
}
static void place(Object* t, Vec3 at, Quat facing) { il::call(t, "SetPositionAndRotation", {&at, &facing}); }

static Object* component(Object* transform, Class* type) {
    Object* c = type ? il::call(transform, "GetComponent", {il::typeOf(type)}, "Type") : nullptr;
    return usable(c) ? c : nullptr;
}

static std::string nameOf(Object* o) { return il::text(il::call(o, "get_name")); }

static std::vector<Object*> children(Object* t) {
    std::vector<Object*> out;
    int n = il::value(il::call(t, "get_childCount"), 0);
    for (int i = 0; i < n; i++)
        if (Object* child = il::call(t, "GetChild", {&i}); usable(child)) out.push_back(child);
    return out;
}

static void collect(Object* t, std::vector<Object*>& renderers, int depth) {
    if (depth > 12) return;
    std::string name = nameOf(t);
    if (name.find("TrunkGrid") == 0 || name == "Items" || name == "ItemContainer" || name == "Projector" || component(t, engineClass("Light"))) return;
    if (Object* r = component(t, engineClass("MeshRenderer"))) renderers.push_back(r);
    for (Object* child : children(t)) collect(child, renderers, depth + 1);
}

std::vector<Surface> surfaces(Object* vehicle, const Skin* skin) {
    std::vector<Surface> out;
    if (skin) {
        for (auto& l : skin->looks)
            if (usable(l.renderer.object)) out.push_back({l.renderer.object, l.index, l.material, l.wheel});
        return out;
    }
    auto add = [&](Object* root, bool wheel) {
        std::vector<Object*> found;
        if (usable(root)) collect(root, found, 0);
        for (Object* r : found) {
            if (std::any_of(out.begin(), out.end(), [&](auto& s) { return s.renderer == r; })) continue;
            auto materials = il::array(il::call(r, "get_sharedMaterials"));
            for (int i = 0; i < (int)materials.size(); i++)
                if (usable(materials[i])) out.push_back({r, i, nameOf(materials[i]), wheel});
        }
    };
    for (Object* wheel : il::list(il::get<Object*>(vehicle, "<Wheels>k__BackingField", nullptr)))
        if (usable(wheel)) add(il::get<Object*>(wheel, "wheelModel", nullptr), true);
    add(transformOf(il::get<Object*>(vehicle, "vehicleModel", nullptr)), false);
    return out;
}

Object* prefab(const Design& design) {
    Object* manager = il::singleton(il::cls("ScheduleOne.Vehicles", "VehicleManager"));
    for (Object* v : il::list(manager ? il::get<Object*>(manager, "VehiclePrefabs", nullptr) : nullptr))
        if (usable(v) && il::text(il::get<Object*>(v, "vehicleCode", nullptr)) == design.base) return v;
    return nullptr;
}

static Object* paintDonor(const Design& design) {
    Object* original = prefab(design);
    Object* colour = original ? il::get<Object*>(original, "Color", nullptr) : nullptr;
    auto entries = il::array(usable(colour) ? il::get<Object*>(colour, "BodyMeshes", nullptr) : nullptr);
    Object* renderer = !entries.empty() && entries[0] ? il::get<Object*>(entries[0], "Renderer", nullptr) : nullptr;
    int index = renderer ? il::get<int>(entries[0], "MaterialIndex", 0) : 0;
    auto materials = il::array(usable(renderer) ? il::call(renderer, "get_sharedMaterials") : nullptr);
    return index >= 0 && index < (int)materials.size() && usable(materials[index]) ? materials[index] : nullptr;
}

static void seeThrough(Object* material, const float* look) {
    float color[4] = {look[0], look[1], look[2], look[5]};
    il::call(material, "SetColor", {il::str("_BaseColor"), color}, "String,Color");
    static const std::pair<const char*, float> numbers[] = {{"_Surface", 1.f}, {"_Blend", 0.f}, {"_SrcBlend", 1.f}, {"_DstBlend", 10.f}, {"_ZWrite", 0.f}, {"_AlphaClip", 0.f}};
    for (auto [name, value] : numbers) il::call(material, "SetFloat", {il::str(name), &value}, "String,Single");
    for (const char* word : {"_SURFACE_TYPE_TRANSPARENT", "_ALPHAPREMULTIPLY_ON"}) il::call(material, "EnableKeyword", {il::str(word)}, "String");
    int queue = 3000;
    bool off = false;
    il::call(material, "set_renderQueue", {&queue});
    il::call(material, "SetShaderPassEnabled", {il::str("ShadowCaster"), &off});
}

static Object* materialFor(Object* donor, const std::string& name, const Design& design) {
    for (auto& p : parts(design)) {
        if (p.kind != "look" || p.target != name) continue;
        const float* l = p.look;
        Object* made = models::material(donor, "", l[0], l[1], l[2], l[3], l[4]);
        if (made && l[5] < 0.99f) seeThrough(made, l);
        return made;
    }
    logf("cars: unknown material %s in %s", name.c_str(), design.id);
    return nullptr;
}

static bool ready(const Design& design, Object* donor) {
    auto& list = parts(design);
    if (list.empty() || !usable(donor)) return false;
    bool body = false;
    for (auto& p : list) {
        if (p.file.empty()) continue;
        if (!models::mesh(p.file)) return false;
        body |= p.kind == "body";
        for (auto& m : p.materials)
            if (!materialFor(donor, m, design)) return false;
        if (p.kind != "hull" && (int)p.materials.size() != models::submeshes(p.file)) return false;
    }
    return body;
}

bool prepare(const Design& design) {
    static std::map<const Design*, size_t> done;
    size_t& next = done[&design];
    auto& list = parts(design);
    for (DWORD begun = GetTickCount(); next < list.size(); next++) {
        if (GetTickCount() - begun > 3) return false;
        if (!list[next].file.empty()) models::mesh(list[next].file);
    }
    return true;
}

Frame4 frameOf(const Design& design) {
    static const std::map<std::string, Frame4> known = {{"cheetah", {-0.33f, 0.095f, 2.79f, 0.37f}}, {"shitbox", {-0.29f, 0.11f, 2.308f, 0.34f}}, {"hounddog", {-0.35f, 0.098f, 2.97f, 0.375f}}, {"bruiser", {-0.453f, 0.243f, 2.924f, 0.40f}}, {"dinkler", {-0.365f, 0.264f, 3.766f, 0.44f}}};
    auto it = known.find(design.base);
    return it == known.end() ? Frame4{-0.33f, 0.095f, 2.79f, 0.37f} : it->second;
}

bool stand(const Design& design, Object* root, const float* paint, std::vector<Shown>& out) {
    Object* donor = paintDonor(design);
    if (!usable(root) || !ready(design, donor)) return false;
    Frame4 f = frameOf(design);
    auto add = [&](const Part& p, Vec3 at, Quat turn, int level) {
        std::vector<Object*> materials;
        for (auto& name : p.materials) {
            const float* look = nullptr;
            for (auto& one : parts(design))
                if (one.kind == "look" && one.target == name) look = one.look;
            materials.push_back(name == "paint" && look ? models::material(donor, "", paint[0], paint[1], paint[2], look[3], look[4]) : materialFor(donor, name, design));
        }
        Object* made = models::attach(root, "leet " + p.kind, models::mesh(p.file), materials, 0);
        if (!usable(made)) return;
        Object* t = transformOf(made);
        il::call(t, "set_localPosition", {&at}), il::call(t, "set_localRotation", {&turn});
        out.push_back({component(t, engineClass("MeshRenderer")), level});
    };
    int body = 0;
    for (auto& p : parts(design)) {
        if (p.kind == "body") add(p, {}, {0, 0, 0, 1}, body++);
        if (p.kind == "head" || p.kind == "brake" || p.kind == "reverse") add(p, {}, {0, 0, 0, 1}, -1);
        if (p.kind == "rim") {
            float half = (float)std::atof(p.target.c_str()) * 0.0087266f;
            add(p, {p.point.x, p.point.y, p.point.z}, {std::sin(half), 0, 0, std::cos(half)}, 0);
        }
        bool front = p.kind.rfind("front_", 0) == 0;
        if (!front && p.kind.rfind("rear_", 0)) continue;
        bool distant = p.kind.find("far") != std::string::npos;
        float z = f.middle + (front ? f.base : -f.base) / 2;
        add(p, {p.point.x, f.axle - p.point.y, z}, {0, 0, 0, 1}, distant ? 3 : 0);
        add(p, {-p.point.x, f.axle - p.point.y, z}, {0, 1, 0, 0}, distant ? 3 : 0);
    }
    return true;
}

struct Builder {
    Skin& s;
    Object *vehicle, *root, *model, *donor;
    Vec3 at;
    Quat facing;
    int layer = 0;
    std::vector<std::pair<Object*, int>> painted{};
    std::vector<Object*> lamps[3]{};

    Vec3 world(Vec3 local) const { return at + turned(facing, local); }

    Vec3 above() const { return turned(facing, {0, s.design->lift, 0}); }

    Object* shell(const Part& p) {
        Object* t = attach(p, model);
        if (t) s.shell.emplace_back().set(t);
        return t;
    }

    Object* attach(const Part& p, Object* parent) {
        std::vector<Object*> materials;
        for (auto& m : p.materials) materials.push_back(materialFor(donor, m, *s.design));
        Object* made = models::attach(parent, "leet " + p.kind, models::mesh(p.file), materials, layer);
        if (!made) return nullptr;
        s.made.emplace_back().set(made);
        Object* t = transformOf(made);
        Vec3 outer = il::value(il::call(parent, "get_lossyScale"), Vec3{1, 1, 1});
        Vec3 scale{1 / std::max(outer.x, 0.01f), 1 / std::max(outer.y, 0.01f), 1 / std::max(outer.z, 0.01f)};
        il::call(t, "set_localScale", {&scale});
        place(t, at, facing);
        Object* renderer = component(t, engineClass("MeshRenderer"));
        auto paint = std::find(p.materials.begin(), p.materials.end(), "paint");
        if (paint != p.materials.end()) painted.push_back({renderer, int(paint - p.materials.begin())});
        bool wheel = p.kind.rfind("front_", 0) == 0 || p.kind.rfind("rear_", 0) == 0;
        for (int i = 0; i < (int)p.materials.size(); i++) {
            s.looks.push_back({{}, i, p.materials[i], wheel});
            s.looks.back().renderer.set(renderer);
        }
        return t;
    }

    void swap(Object* owner, std::vector<Reference>& list, const char* field, Object* value) {
        if (!value) return;
        Reference r{field, {}};
        r.was.set(il::get<Object*>(owner, field, nullptr));
        if (il::setRef(owner, field, value)) list.push_back(r);
    }

    void number(const char* field, float value) {
        float was = il::get<float>(vehicle, field, 0.f);
        if (value > 0 && il::write(vehicle, field, value)) s.numbers.push_back({field, was});
    }

    void shift(Object* t, Vec3 to) {
        if (!usable(t)) return;
        Moved m;
        m.transform.set(t);
        m.was = il::value(il::call(t, "get_localPosition"), Vec3{});
        s.moved.push_back(m);
        il::call(t, "set_position", {&to});
    }

    Object* arrayOf(Class* type, const std::vector<Object*>& items) {
        Object* a = il::newArray(type, items.size());
        for (size_t i = 0; a && i < items.size(); i++) il::put(a, i, items[i]);
        for (Object* o : items) s.kept.emplace_back().set(o);
        return a;
    }

    Object* scaledCurve(const char* field, float time, float value) {
        Object* old = il::get<Object*>(vehicle, field, nullptr);
        Object* made = old ? il::create(engineClass("AnimationCurve")) : nullptr;
        bool ok = false;
        if (made) il::call(made, ".ctor", {}, nullptr, &ok);
        int n = old ? il::value(il::call(old, "get_length"), 0) : 0;
        if (!ok || n < 1 || n > 16) return nullptr;
        for (int i = 0; i < n; i++) {
            Object* key = il::call(old, "get_Item", {&i});
            if (!key) return nullptr;
            const float* raw = (const float*)il::unbox(key);
            float t = raw[0] * time, v = raw[1] * value;
            il::call(made, "AddKey", {&t, &v}, "Single,Single");
        }
        return il::value(il::call(made, "get_length"), 0) == n ? made : nullptr;
    }

    void bodyParts() {
        for (auto& p : parts(*s.design)) {
            if (p.kind == "body") {
                if (Object* t = shell(p)) s.level.emplace_back().set(component(t, engineClass("MeshRenderer")));
            } else if (p.kind == "head" || p.kind == "brake" || p.kind == "reverse") {
                Object* t = shell(p);
                Object* r = t ? component(t, engineClass("MeshRenderer")) : nullptr;
                if (r) lamps[p.kind == "head" ? 0 : p.kind == "brake" ? 1 : 2].push_back(r);
            } else if (p.kind == "rim") {
                Object* t = attach(p, model);
                if (!t) continue;
                s.rim.set(t);
                s.steering.at = {p.point.x, p.point.y, p.point.z}, s.steering.tilt = (float)std::atof(p.target.c_str());
                s.wheelNear.emplace_back().set(component(t, engineClass("MeshRenderer")));
            } else if (p.kind == "hull") {
                Object* t = il::call(root, "Find", {il::str(p.target)});
                Object* c = usable(t) ? component(t, engineClass("MeshCollider")) : nullptr;
                Object* mesh = c ? models::mesh(p.file) : nullptr;
                if (!mesh) {
                    logf("cars: no collider %s", p.target.c_str());
                    continue;
                }
                Shape shape;
                shape.collider.set(c);
                shape.mesh.set(il::call(c, "get_sharedMesh"));
                s.shapes.push_back(shape);
                il::call(c, "set_sharedMesh", {mesh});
                shift(t, position(t) + above());
            }
        }
    }

    Object* wheelPart(const std::string& kind, bool left, float& track, float& drop) {
        for (auto& p : parts(*s.design)) {
            if (p.kind != kind) continue;
            track = p.point.x * (left ? -1 : 1);
            drop = p.point.y;
            return attach(p, model);
        }
        return nullptr;
    }

    void wheels() {
        for (Object* wheel : il::list(il::get<Object*>(vehicle, "<Wheels>k__BackingField", nullptr))) {
            Object* hub = usable(wheel) ? il::get<Object*>(wheel, "wheelModel", nullptr) : nullptr;
            if (!usable(hub)) continue;
            Vec3 where = turned(inverse(facing), position(hub) - at);
            bool left = where.x < 0;
            std::string end = where.z > 0 ? "front_" : "rear_";
            Hub h;
            float track = where.x;
            Object* close = wheelPart(end + "near", left, track, h.drop);
            Object* distant = wheelPart(end + "far", left, track, h.drop);
            Object* caliper = wheelPart(end + "caliper", left, track, h.drop);
            if (!close) continue;
            h.model.set(hub);
            h.wheel.set(close);
            h.distant.set(distant);
            h.caliper.set(caliper);
            h.side = track;
            s.hubs.push_back(h);
            for (Object* t : {close, caliper})
                if (t) s.wheelNear.emplace_back().set(component(t, engineClass("MeshRenderer")));
            if (distant) s.wheelFar.emplace_back().set(component(distant, engineClass("MeshRenderer")));
        }
    }

    void lamplight() {
        Object* lights = il::get<Object*>(vehicle, "lights", nullptr);
        if (!usable(lights)) return;
        s.lights.set(lights);
        static const char* fields[3][3] = {{"headLightMeshes", "headLightSources", "headLightsApplied"}, {"brakeLightMeshes", "brakeLightSources", "brakeLightsApplied"}, {"reverseLightMeshes", "reverseLightSources", "reverseLightsApplied"}};
        static const char* kinds[3] = {"head", "brake", "reverse"};
        for (int i = 0; i < 3; i++) {
            if (!lamps[i].empty()) swap(lights, s.lightRefs, fields[i][0], arrayOf(engineClass("MeshRenderer"), lamps[i]));
            for (auto& p : parts(*s.design)) {
                if (p.kind != kinds[i]) continue;
                for (Object* source : il::array(il::get<Object*>(lights, fields[i][1], nullptr))) {
                    Object* t = transformOf(source);
                    if (!t) continue;
                    float side = turned(inverse(facing), position(t) - at).x < 0 ? -1.f : 1.f;
                    shift(t, world({p.point.x * side, p.point.y, p.point.z}) + above());
                }
                break;
            }
        }
    }

    void paint() {
        Object* colour = il::get<Object*>(vehicle, "Color", nullptr);
        Class* entry = il::nested(il::cls("ScheduleOne.Vehicles", "VehicleColor"), "BodyMesh");
        if (!usable(colour) || !entry || painted.empty()) return;
        s.colour.set(colour);
        std::vector<Object*> entries;
        for (auto& [renderer, index] : painted) {
            Object* e = il::create(entry);
            s.kept.emplace_back().set(e);
            il::setRef(e, "Renderer", renderer);
            il::write(e, "MaterialIndex", index);
            entries.push_back(e);
        }
        swap(colour, s.colourRefs, "BodyMeshes", arrayOf(entry, entries));
    }

    void tune() {
        const Tuning& d = s.design->drive;
        float top = il::get<float>(vehicle, "TopSpeed", 40.f);
        swap(vehicle, s.vehicleRefs, "motorTorque", scaledCurve("motorTorque", d.top / std::max(top, 1.f), d.torque * (d.rearDrive ? 1.9f : 1)));
        number("TopSpeed", d.top);
        number("BrakeForceMultiplier", il::get<float>(vehicle, "BrakeForceMultiplier", 0.f) * d.brake);
        number("handBrakeForce", il::get<float>(vehicle, "handBrakeForce", 0.f) * d.handbrake);
        number("maxSteeringAngle", d.steer);
        number("steerRate", il::get<float>(vehicle, "steerRate", 0.f) * d.steerRate);
        number("downforce", d.downforce);
        if (d.rearDrive) {
            float idle = 0;
            for (Object* wheel : il::list(il::get<Object*>(vehicle, "<Wheels>k__BackingField", nullptr)))
                if (Object* c = il::get<Object*>(wheel, "wheelCollider", nullptr); usable(c)) il::call(c, "set_motorTorque", {&idle});
            swap(vehicle, s.vehicleRefs, "_driveWheels", il::get<Object*>(vehicle, "_handbrakeWheels", nullptr));
        }
        Object* rb = il::get<Object*>(vehicle, "Rb", nullptr);
        if (usable(rb) && d.mass > 0) {
            float mass = d.mass;
            s.mass = il::value(il::call(rb, "get_mass"), 0.f);
            il::call(rb, "set_mass", {&mass});
        }
        Object* centre = il::get<Object*>(vehicle, "centerOfMass", nullptr);
        if (usable(centre)) {
            shift(centre, position(centre) + turned(facing, d.balance));
            Vec3 local = turned(inverse(facing), position(centre) - at);
            if (usable(rb)) il::call(rb, "set_centerOfMass", {&local});
        }
        Object* eye = il::get<Object*>(vehicle, "cameraOrigin", nullptr);
        if (usable(eye)) shift(eye, position(eye) + turned(facing, d.view) + above());
    }
};

static void refresh(Skin& s) {
    Object* lights = s.lights.object;
    if (usable(lights)) {
        il::write(lights, "headLightsApplied", !il::get<bool>(lights, "<HeadlightsOn>k__BackingField", false));
        il::write(lights, "brakeLightsApplied", !il::get<bool>(s.vehicle.object, "<BrakesApplied>k__BackingField", false));
        il::write(lights, "reverseLightsApplied", !il::get<bool>(s.vehicle.object, "<IsReversing>k__BackingField", false));
    }
    Object* colour = s.colour.object;
    if (!usable(colour)) return;
    bool begun = il::get<bool>(colour, "initialColorApplied", false);
    int shade = il::get<int>(colour, begun ? "displayedColor" : "DefaultColor", 0);
    il::call(colour, "ApplyColor", {&shade});
}

static void hide(Object* renderer, bool off) {
    if (usable(renderer)) il::call(renderer, "set_forceRenderingOff", {&off});
}

std::shared_ptr<Skin> wear(Object* vehicle, const Design& design) {
    il::Uncollected whole;
    Object* donor = paintDonor(design);
    if (!ready(design, donor)) return nullptr;
    Object* body = il::get<Object*>(vehicle, "vehicleModel", nullptr);
    Object *root = transformOf(vehicle), *model = transformOf(body);
    if (!root || !model) return nullptr;

    auto s = std::make_shared<Skin>();
    s->design = &design;
    s->vehicle.set(vehicle);
    s->body.set(body);
    std::vector<Object*> old;
    collect(model, old, 0);

    Builder b{*s, vehicle, root, model, donor, position(root), rotation(root)};
    b.layer = il::value(il::call(body, "get_layer"), 0);
    b.bodyParts();
    if (s->level.empty()) {
        undress(*s);
        return nullptr;
    }
    b.wheels();
    b.lamplight();
    b.paint();
    b.tune();
    for (Object* r : old) {
        if (il::value(il::call(r, "get_forceRenderingOff"), false)) continue;
        s->hidden.emplace_back().set(r);
        hide(r, true);
    }
    refresh(*s);
    follow(*s);
    label(*s);
    return s;
}

static void turnWheel(Hub& h, Vec3 at, Quat facing) {
    if (!usable(h.model.object)) return;
    Quat spin = rotation(h.model.object);
    Vec3 local = turned(inverse(facing), position(h.model.object) - at);
    Vec3 to = at + turned(facing, {h.side, local.y - h.drop, local.z});
    Quat flip = h.side < 0 ? Quat{0, 1, 0, 0} : Quat{};
    for (Object* t : {h.wheel.object, h.distant.object})
        if (usable(t)) place(t, to, times(spin, flip));
    if (!usable(h.caliper.object)) return;
    Vec3 axle = turned(inverse(facing), turned(spin, {1, 0, 0}));
    float yaw = std::atan2(-axle.z, axle.x) / 2;
    place(h.caliper.object, to, times(times(facing, {0, std::sin(yaw), 0, std::cos(yaw)}), flip));
}

static void steer(Skin& s, Vec3 at, Quat facing) {
    if (!usable(s.rim.object)) return;
    float wanted = il::get<float>(s.vehicle.object, "<CurrentSteerAngle>k__BackingField", 0.f) * seats::steering;
    s.steer += (wanted - s.steer) * 0.18f;
    seats::Q q = s.steering.facing(s.steer);
    Vec3 middle{s.steering.at.x, s.steering.at.y + s.raised, s.steering.at.z};
    place(s.rim.object, at + turned(facing, middle), times(facing, {q.x, q.y, q.z, q.w}));
}

static void settle(Skin& s, float height, Vec3 at, Quat facing) {
    if (std::abs(height - s.raised) < 0.001f) return;
    s.raised = height;
    for (auto& part : s.shell)
        if (usable(part.object)) place(part.object, at + turned(facing, {0, height, 0}), facing);
}

void follow(Skin& s) {
    Object* vehicle = s.vehicle.object;
    if (!usable(vehicle)) return;
    float away = il::get<float>(vehicle, "<LocalPlayerSquareDistance>k__BackingField", 0.f);
    int want = away < 30 * 30 ? 0 : away < 75 * 75 ? 1 : 2;
    want = std::min(want, (int)s.level.size() - 1);
    if (want != s.shown) {
        s.shown = want;
        for (int i = 0; i < (int)s.level.size(); i++) hide(s.level[i].object, i != want);
        for (auto& w : s.wheelNear) hide(w.object, want > 0);
        for (auto& w : s.wheelFar) hide(w.object, want == 0);
    }
    if (away > 150 * 150) return;
    Object* root = transformOf(vehicle);
    if (!root) return;
    Vec3 at = position(root);
    Quat facing = rotation(root);
    settle(s, s.design->lift + trim / 100, at, facing);
    for (auto& h : s.hubs) turnWheel(h, at, facing);
    if (want == 0) steer(s, at, facing);
}

void label(Skin& s) {
    Object* vehicle = s.vehicle.object;
    if (!usable(vehicle) || !il::get<bool>(vehicle, "<IsPlayerOwned>k__BackingField", false)) return;
    Object* poi = il::get<Object*>(vehicle, "POI", nullptr);
    if (usable(poi)) il::call(poi, "SetMainText", {il::str(std::string("Owned Vehicle\n") + s.design->name)});
}

void undress(Skin& s) {
    Object* vehicle = s.vehicle.object;
    if (!usable(vehicle)) return;
    for (auto& r : s.vehicleRefs) il::setRef(vehicle, r.field, r.was.object);
    for (auto& n : s.numbers) il::write(vehicle, n.field, n.was);
    if (usable(s.lights.object))
        for (auto& r : s.lightRefs) il::setRef(s.lights.object, r.field, r.was.object);
    if (usable(s.colour.object))
        for (auto& r : s.colourRefs) il::setRef(s.colour.object, r.field, r.was.object);
    for (auto it = s.moved.rbegin(); it != s.moved.rend(); ++it)
        if (usable(it->transform.object)) il::call(it->transform.object, "set_localPosition", {&it->was});
    for (auto& shape : s.shapes)
        if (usable(shape.collider.object)) il::call(shape.collider.object, "set_sharedMesh", {shape.mesh.object});
    Object* rb = il::get<Object*>(vehicle, "Rb", nullptr);
    if (usable(rb) && s.mass > 0) {
        Object* root = transformOf(vehicle);
        Object* centre = il::get<Object*>(vehicle, "centerOfMass", nullptr);
        il::call(rb, "set_mass", {&s.mass});
        if (root && usable(centre)) {
            Vec3 local = turned(inverse(rotation(root)), position(centre) - position(root));
            il::call(rb, "set_centerOfMass", {&local});
        }
    }
    for (auto& r : s.hidden)
        hide(r.object, false);
    for (auto& made : s.made)
        if (usable(made.object)) il::callStatic(engineClass("Object"), "Destroy", {made.object}, "Object");
    refresh(s);
    il::call(vehicle, "RefreshPoI");
}

const Design* designOf(const Skin& s) { return s.design; }
Object* bodyOf(const Skin& s) { return s.level.empty() ? nullptr : s.level[0].object; }
Object* vehicleOf(const Skin& s) { return s.vehicle.object; }
float raisedOf(const Skin& s) { return s.raised; }
float steerOf(const Skin& s) { return s.steer; }
}
