#include "use_stage.hpp"
#include "drugs_model.hpp"
#include "il2cpp.hpp"
#include "models.hpp"
#include "use_models.hpp"
#include "use_voice.hpp"

namespace use::stage {
struct Bone { il::Held object; V at; Q facing; };
struct Arms {
    il::Held avatar, body;
    Bone hips, trunk[TrunkCount], shoulder[2], part[2][PartCount];
    V bodyAt;
    Q bodyFacing;
    bool wasVisible = false, taken = false, placed = false;
};
struct Set {
    il::Held root, props[ModelCount], liquid, liquidMesh, liquidArray, wisp, exhale;
    Q exhaleFacing;
    bool shown[ModelCount] = {}, wisping = false, exhaling = false, wet = false;
};
struct Library {
    il::Held donor, wisp, exhale, sounds[SoundCount];
    float volume[SoundCount] = {};
    Q exhaleFacing;
    int tries = 0;
    bool ready = false;
};
struct Hidden { il::Held object; V size; };
struct Eye {
    il::Held lens, place;
    float usualNear = 0;
};
struct Reach {
    V want, mouth;
    V hand, at;
    float closest = 1e9f, handOff = 0;
    bool wanted = false;
};

static Arms arms;
static Set set;
static Library library;
static Hidden held;
static Eye lens;
static Reach reach;
static constexpr float closeNear = 0.006f;
static Look look;
static drugs::Model skin;
static Arm3 pose[2];

using LateFn = void (*)(Object*, Method*);
static LateFn original;

static Class* avatarClass() { return il::cls("ScheduleOne.PlayerScripts", "ViewmodelAvatar"); }
static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static V vec(Object* t, const char* getter) { return il::value(il::call(t, getter), V{}); }
static Q quat(Object* t, const char* getter) { return il::value(il::call(t, getter), Q{}); }
static void put(Object* t, const char* setter, V v) { il::call(t, setter, {&v}); }
static void put(Object* t, const char* setter, Q q) { il::call(t, setter, {&q}); }
static Object* transformOf(Object* o) {
    Object* t = il::alive(o) ? il::call(o, "get_transform") : nullptr;
    return il::alive(t) ? t : nullptr;
}
static Object* objectOf(Object* component) { return il::alive(component) ? il::call(component, "get_gameObject") : nullptr; }
static Object* find(Object* t, const std::string& path) {
    Object* found = il::alive(t) ? il::call(t, "Find", {il::str(path)}, "String") : nullptr;
    return il::alive(found) ? found : nullptr;
}
static std::string nameOf(Object* o) { return il::alive(o) ? il::text(il::call(o, "get_name")) : ""; }
static void setActive(Object* o, bool on) {
    if (il::alive(o)) il::call(o, "SetActive", {&on});
}
static void destroy(Object* o) {
    if (il::alive(o)) il::callStatic(unity("Object"), "Destroy", {o}, "Object");
}

static bool keep(Bone& bone, Object* t) {
    if (!il::alive(t)) return false;
    bone.object.set(t);
    bone.at = vec(t, "get_localPosition"), bone.facing = quat(t, "get_localRotation");
    return true;
}

static Object* hipsOf(Object* avatar) {
    Object* t = il::get<Object*>(avatar, "RightHandContainer", nullptr);
    for (int i = 0; i < 12 && il::alive(t); i++, t = il::call(t, "get_parent"))
        if (nameOf(t) == "mixamorig:Hips") return t;
    return nullptr;
}

static bool keepSide(int side, Object* chest) {
    std::string lead = side == Left ? "mixamorig:Left" : "mixamorig:Right";
    Object* t = find(chest, lead + "Shoulder");
    if (!keep(arms.shoulder[side], t)) return false;
    for (int i = 0; i < PartCount; i++) {
        t = find(i == Thumb1 ? arms.part[side][Hand].object.object : t, lead + partNames[i]);
        if (!keep(arms.part[side][i], t)) return false;
    }
    return true;
}

static bool keepBones(Object* avatar) {
    Object* t = hipsOf(avatar);
    if (!keep(arms.hips, t)) return false;
    for (int i = 0; i < TrunkCount; i++)
        if (t = find(t, std::string("mixamorig:") + trunkNames[i]); !keep(arms.trunk[i], t)) return false;
    return keepSide(Left, t) && keepSide(Right, t);
}

static void write(Bone& bone, Q facing) { put(bone.object.object, "set_localRotation", facing); }

static void writeBones() {
    put(arms.hips.object.object, "set_localPosition", V{0, 0, -0.005f});
    write(arms.hips, {});
    for (int i = 0; i < TrunkCount; i++) write(arms.trunk[i], unit(trunkRest[i]));
    for (int side = 0; side < 2; side++) {
        put(arms.shoulder[side].object.object, "set_localPosition", turn(inverse(unit(trunkRest[Spine])), V{0, 0, 0.005f}));
        write(arms.shoulder[side], unit(shoulderRest[side]));
        for (int i = 0; i < PartCount; i++) write(arms.part[side][i], pose[side].part[i]);
    }
}

static bool bonesAlive() {
    if (!il::alive(arms.avatar.object) || !il::alive(arms.hips.object.object)) return false;
    for (auto& b : arms.trunk)
        if (!il::alive(b.object.object)) return false;
    for (int side = 0; side < 2; side++) {
        if (!il::alive(arms.shoulder[side].object.object)) return false;
        for (auto& b : arms.part[side])
            if (!il::alive(b.object.object)) return false;
    }
    return true;
}

static V seenBy(Object* t, const char* how, V at) { return il::value(il::call(t, how, {&at}, "Vector3"), V{}); }

static void measure() {
    Object *eye = lens.place.object, *root = transformOf(set.root.object), *hand = arms.part[Right][Hand].object.object;
    if (!reach.wanted || !il::alive(eye) || !root) return;
    V at = seenBy(eye, "InverseTransformPoint", seenBy(root, "TransformPoint", reach.want));
    float apart = length(at - reach.mouth);
    if (apart >= reach.closest) return;
    reach.closest = apart, reach.at = at;
    reach.handOff = length(seenBy(eye, "InverseTransformPoint", vec(hand, "get_position")) - reach.hand);
}

static void tellReach() {
    static bool told[ModelCount];
    if (reach.closest > 1 || told[look.model]) return;
    told[look.model] = true;
    float real = 100 / viewSize, half = tangent();
    logf("use: %s came %.1f cm from the mouth, %.1f cm below and %.1f cm ahead of the eye, hand off by %.1f cm, view %.0f degrees, near plane %.3f", fileOf(look.model), reach.closest * real, -reach.at.y * real, reach.at.z * real, reach.handOff * real,
         2 * std::atan(half) / turnsToRadians, il::value(il::call(lens.lens.object, "get_nearClipPlane"), 0.f));
}

static void onLateUpdate(Object* self, Method* method) {
    original(self, method);
    if (!arms.placed || self != arms.avatar.object || !bonesAlive()) return;
    writeBones();
    measure();
    static bool told;
    if (!told) told = true, logf("use: arms follow the animation");
}

static void restoreBone(Bone& bone) {
    if (!il::alive(bone.object.object)) return;
    put(bone.object.object, "set_localPosition", bone.at);
    put(bone.object.object, "set_localRotation", bone.facing);
}

static void restoreArms(bool armsTaken) {
    if (arms.taken) {
        restoreBone(arms.hips);
        for (auto& b : arms.trunk) restoreBone(b);
        for (int side = 0; side < 2; side++) {
            restoreBone(arms.shoulder[side]);
            for (auto& b : arms.part[side]) restoreBone(b);
        }
        if (!armsTaken && il::alive(arms.avatar.object)) {
            if (!arms.wasVisible) il::call(arms.avatar.object, "SetVisibility", {&arms.wasVisible});
            put(arms.body.object, "set_localPosition", arms.bodyAt);
            put(arms.body.object, "set_localRotation", arms.bodyFacing);
        }
    }
    arms.taken = arms.placed = false;
}

static void forgetArms() {
    arms.hips.object.set(nullptr);
    for (auto& b : arms.trunk) b.object.set(nullptr);
    for (int side = 0; side < 2; side++) {
        arms.shoulder[side].object.set(nullptr);
        for (auto& b : arms.part[side]) b.object.set(nullptr);
    }
    arms.avatar.set(nullptr), arms.body.set(nullptr);
}

static bool takeArms() {
    Object* avatar = il::singleton(avatarClass());
    if (!avatar) avatar = arms.avatar.object;
    Object* body = transformOf(avatar);
    if (!original || !body || !keepBones(avatar)) return false;
    arms.avatar.set(avatar), arms.body.set(body);
    arms.wasVisible = il::get<bool>(avatar, "<IsVisible>k__BackingField", false);
    arms.bodyAt = vec(body, "get_localPosition"), arms.bodyFacing = quat(body, "get_localRotation");
    arms.taken = true;
    return true;
}

static void keepShowing() {
    bool on = true;
    if (!il::get<bool>(arms.avatar.object, "<IsVisible>k__BackingField", false)) il::call(arms.avatar.object, "SetVisibility", {&on});
    put(arms.body.object, "set_localPosition", V{});
    put(arms.body.object, "set_localRotation", Q{});
}

static Object* sourceNamed(Object* root, const char* path) {
    Object* t = find(root, path);
    return t ? objectOf(t) : nullptr;
}

static Object* playerOf(Object* object) {
    Object* player = il::alive(object) ? il::call(object, "GetComponent", {il::typeOf(il::cls("ScheduleOne.Audio", "AudioSourceController"))}, "Type") : nullptr;
    return il::alive(player) ? player : nullptr;
}

static void learnSound(Sound sound, Object* object) {
    if (!il::alive(object) || library.sounds[sound].object) return;
    library.sounds[sound].set(object);
    library.volume[sound] = il::value(il::call(playerOf(object), "get_VolumeMultiplier"), 1.f);
}

static void learnProduct(Object* animation) {
    Object* root = transformOf(animation);
    std::string name = nameOf(root);
    if (name == "WeedConsumeAnimation") {
        learnSound(SoundLighter, sourceNamed(root, "Lighter source"));
        learnSound(SoundBurn, sourceNamed(root, "Ignite smoke"));
        Object *exhale = find(root, "Container/Exhale"), *wisp = find(root, "Container/Joint/Smoke"), *joint = find(root, "Container/Joint/Joint");
        if (exhale) library.exhale.set(objectOf(exhale)), library.exhaleFacing = quat(find(root, "Container"), "get_localRotation") * quat(exhale, "get_localRotation");
        if (wisp) library.wisp.set(objectOf(wisp));
        Object* renderer = joint ? il::call(joint, "GetComponent", {il::typeOf(unity("MeshRenderer"))}, "Type") : nullptr;
        if (il::alive(renderer)) library.donor.set(il::call(renderer, "get_sharedMaterial"));
    } else if (name == "CocaineConsumeAnimation") {
        learnSound(SoundCut, sourceNamed(root, "Cut line"));
        learnSound(SoundSnort, sourceNamed(root, "Consume sound"));
    } else if (name == "ShroomConsumeAnimation") learnSound(SoundEat, sourceNamed(root, "Container/Audio Source"));
}

static std::vector<Object*> loaded(const char* ns, const char* name) {
    Class* c = il::cls(ns, name);
    return c ? il::array(il::callStatic(unity("Resources"), "FindObjectsOfTypeAll", {il::typeOf(c)}, "Type")) : std::vector<Object*>{};
}

static void learn() {
    library.tries++;
    for (Object* animation : loaded("ScheduleOne.Product", "ProductConsumeAnimation"))
        if (il::alive(animation)) learnProduct(animation);
    for (Object* can : loaded("ScheduleOne.Equipping", "Equippable_Cuke")) {
        if (!il::alive(can)) continue;
        learnSound(SoundOpen, objectOf(il::get<Object*>(can, "OpenSound", nullptr)));
        learnSound(SoundSlurp, objectOf(il::get<Object*>(can, "SlurpSound", nullptr)));
    }
    for (Object* flask : loaded("ScheduleOne.StationFramework", "BoilingFlask")) {
        Object* boil = il::alive(flask) ? objectOf(il::get<Object*>(flask, "BoilSound", nullptr)) : nullptr;
        if (boil && boil != objectOf(flask)) learnSound(SoundBubble, boil), library.volume[SoundBubble] = 0.9f;
    }
    int sounds = 0;
    for (int i = 0; i < SoundCough; i++) sounds += library.sounds[i].object != nullptr;
    library.ready = library.donor.object && library.exhale.object && library.wisp.object && sounds == SoundCough;
    if (library.ready || library.tries == 5) logf("use: library %s, material %d, smoke %d, sounds %d of %d", library.ready ? "ok" : "partial", library.donor.object != nullptr, library.exhale.object && library.wisp.object, sounds, (int)SoundCough);
}

bool hooked() { return original != nullptr; }

bool prepare() {
    static bool tried;
    Object* avatar = il::singleton(avatarClass());
    if (!tried && avatar) {
        tried = true;
        original = (LateFn)il::swapMethod(il::method(il::classOf(avatar), "LateUpdate", 0), (void*)onLateUpdate);
        logf("use: arm hook %s", original ? "ok" : "failed, drugs work without hands");
    }
    if (!library.ready && library.tries < 5) learn();
    return tried;
}

static void colour(Object* material, const char* name, V c, float alpha) {
    float value[4] = {c.x, c.y, c.z, alpha};
    il::call(material, "SetColor", {il::str(name), value}, "String,Color");
}

static void clearFinish(Object* material, const Finish& f, int queue) {
    colour(material, "_BaseColor", f.color, f.alpha);
    static const std::pair<const char*, float> numbers[] = {{"_Surface", 1.f}, {"_Blend", 0.f}, {"_SrcBlend", 1.f}, {"_DstBlend", 10.f}, {"_ZWrite", 0.f}, {"_AlphaClip", 0.f}};
    for (auto [name, value] : numbers) il::call(material, "SetFloat", {il::str(name), &value}, "String,Single");
    for (const char* word : {"_SURFACE_TYPE_TRANSPARENT", "_ALPHAPREMULTIPLY_ON"}) il::call(material, "EnableKeyword", {il::str(word)}, "String");
    bool off = false;
    il::call(material, "set_renderQueue", {&queue});
    il::call(material, "SetShaderPassEnabled", {il::str("ShadowCaster"), &off});
}

static void dull(Object* material) {
    float none = 0;
    for (const char* name : {"_SpecularHighlights", "_EnvironmentReflections"}) il::call(material, "SetFloat", {il::str(name), &none}, "String,Single");
    for (const char* word : {"_SPECULARHIGHLIGHTS_OFF", "_ENVIRONMENTREFLECTIONS_OFF"}) il::call(material, "EnableKeyword", {il::str(word)}, "String");
}

static Object* materialOf(const Finish& f, int queue = 3000) {
    if (!il::alive(library.donor.object)) return nullptr;
    Object* made = models::material(library.donor.object, f.image, f.color.x, f.color.y, f.color.z, f.metal, f.gloss + 0.0005f * (f.alpha < 0.99f) + 0.001f * (f.light > 0));
    if (!made) return nullptr;
    if (f.alpha < 0.99f) clearFinish(made, f, queue);
    if (f.gloss <= 0) dull(made);
    if (f.light > 0) {
        colour(made, "_EmissionColor", f.color * (2.2f * f.light), 1);
        il::call(made, "EnableKeyword", {il::str("_EMISSION")}, "String");
    }
    return made;
}

static int layer() {
    int found = il::value(il::callStatic(unity("LayerMask"), "NameToLayer", {il::str("Viewmodel")}), -1);
    return found >= 0 ? found : 8;
}

static Object* newRoot() {
    Object* parent = il::call(arms.body.object, "get_parent");
    if (!il::alive(parent)) return nullptr;
    Object* made = il::create(unity("GameObject"));
    bool ok = false, world = false;
    il::call(made, ".ctor", {il::str("leet use")}, "String", &ok);
    Object* t = ok ? transformOf(made) : nullptr;
    if (!t) return nullptr;
    il::call(t, "SetParent", {parent, &world}, "Transform,Boolean");
    put(t, "set_localPosition", -vec(parent, "get_localPosition"));
    put(t, "set_localRotation", Q{});
    set.root.set(made);
    return t;
}

static Object* cloneInto(Object* source, Object* parent) {
    if (!il::alive(source) || !il::alive(parent)) return nullptr;
    bool world = false;
    Object* made = il::callStatic(unity("Object"), "Instantiate", {source, parent, &world}, "Object,Transform,Boolean");
    setActive(made, true);
    return il::alive(made) ? made : nullptr;
}

static Object* particlesOf(Object* object) {
    Object* p = il::alive(object) ? il::call(object, "GetComponent", {il::typeOf(unity("ParticleSystem"))}, "Type") : nullptr;
    return il::alive(p) ? p : nullptr;
}

static void smoke(il::Held& particles, bool& running, bool on, V at, const Q* facing) {
    if (!il::alive(particles.object)) return;
    Object* t = transformOf(particles.object);
    put(t, "set_localPosition", at);
    if (facing) put(t, "set_localRotation", *facing);
    if (on != running) il::call(particles.object, on ? "Play" : "Stop");
    running = on;
}

static void takeSmoke(il::Held& to, Object* source, Object* parent) {
    to.set(particlesOf(cloneInto(source, parent)));
    if (to.object) il::call(to.object, "Stop");
}

static Object* skinned(Object* parent) {
    Object* mesh = models::mesh(skin.mesh);
    auto materials = mesh ? drugs::materialsFor(skin) : std::vector<Object*>{};
    if (materials.empty()) return nullptr;
    materials.resize(models::submeshes(skin.mesh), materials.back());
    return models::attach(parent, "leet product", mesh, materials, layer());
}

static Object* propFor(Model model) {
    il::Held& prop = set.props[model];
    if (prop.object) return il::alive(prop.object) ? prop.object : nullptr;
    if (model == look.model && !skin.mesh.empty()) {
        prop.set(skinned(transformOf(set.root.object)));
        if (set.shown[model] = prop.object != nullptr; prop.object) return prop.object;
        logf("use: %s could not be drawn, using the plain prop", skin.mesh.c_str());
        skin = {};
    }
    std::vector<Object*> materials;
    for (const Finish& f : finishOf(model, look)) materials.push_back(materialOf(f, model == Fog ? 2990 : 3000));
    std::string file = meshOf(model, look);
    Object* mesh = models::mesh(file);
    if (!mesh || materials.empty() || !materials[0]) return nullptr;
    materials.resize(models::submeshes(file), materials.back());
    prop.set(models::attach(transformOf(set.root.object), std::string("leet ") + fileOf(model), mesh, materials, layer()));
    set.shown[model] = prop.object != nullptr;
    return prop.object;
}

static void place(Object* object, const Place& at, V size) {
    Object* t = transformOf(object);
    put(t, "set_localPosition", at.at);
    put(t, "set_localRotation", at.facing);
    put(t, "set_localScale", size);
}

static void placeWorn(Object* prop, const Prop& p) {
    Fit fit = fitOf(skin.mesh);
    place(prop, p.place * Place{fit.at * viewSize, fit.facing}, within(p.stretch, fit.facing) * (viewSize * fit.size));
}

static void showProps(const Scene& s) {
    bool wanted[ModelCount] = {};
    for (int i = 0; i < s.count; i++) {
        Object* prop = propFor(s.props[i].model);
        if (!prop) continue;
        wanted[s.props[i].model] = true;
        bool worn = s.props[i].model == look.model && !skin.mesh.empty();
        if (worn) placeWorn(prop, s.props[i]);
        else place(prop, s.props[i].place, s.props[i].stretch * viewSize);
    }
    for (int m = 0; m < ModelCount; m++) {
        if (wanted[m] == set.shown[m] || !set.props[m].object) continue;
        setActive(set.props[m].object, wanted[m]);
        set.shown[m] = wanted[m];
    }
}

static bool makeLiquid() {
    if (set.liquid.object) return il::alive(set.liquid.object) && il::alive(set.liquidMesh.object);
    Object *mesh = il::create(unity("Mesh")), *points = il::newArray(unity("Vector3"), liquidVertices), *index = il::newArray(il::cls("System", "Int32"), liquidIndices);
    Object* material = materialOf(liquidFinish(look), 2990);
    bool ok = false;
    il::call(mesh, ".ctor", {}, nullptr, &ok);
    if (!ok || !points || !index || !material) return false;
    set.liquidMesh.set(mesh), set.liquidArray.set(points);
    il::call(mesh, "MarkDynamic");
    il::call(mesh, "set_vertices", {points});
    liquidTriangles((int*)((char*)index + 0x20));
    il::call(mesh, "set_triangles", {index});
    set.liquid.set(models::attach(transformOf(set.root.object), "leet drink", mesh, {material}, layer()));
    set.wet = true;
    return set.liquid.object != nullptr;
}

static void showLiquid(const Liquid& l) {
    if (l.shown && makeLiquid()) {
        liquidShape(l, (V*)((char*)set.liquidArray.object + 0x20));
        il::call(set.liquidMesh.object, "set_vertices", {set.liquidArray.object});
        il::call(set.liquidMesh.object, "RecalculateNormals");
        il::call(set.liquidMesh.object, "RecalculateBounds");
        place(set.liquid.object, l.place, V{1, 1, 1} * viewSize);
    }
    if (!set.liquid.object || set.wet == l.shown) return;
    setActive(set.liquid.object, l.shown);
    set.wet = l.shown;
}

void eye(Object* playerCamera) {
    Object* found = il::get<Object*>(playerCamera, "Camera", nullptr);
    if (!il::alive(found) || found == lens.lens.object) return;
    lens.lens.set(found), lens.place.set(transformOf(found));
}

float tangent() {
    float degrees = il::alive(lens.lens.object) ? il::value(il::call(lens.lens.object, "get_fieldOfView"), 80.f) : 80.f;
    return std::tan(std::clamp(degrees, 20.f, 120.f) / 2 * turnsToRadians);
}

static void seeClose(bool on) {
    if (on == (lens.usualNear > 0)) return;
    bool alive = il::alive(lens.lens.object);
    if (on && !alive) return;
    float plane = on ? closeNear : lens.usualNear;
    if (on) {
        lens.usualNear = il::value(il::call(lens.lens.object, "get_nearClipPlane"), 0.f);
        if (lens.usualNear <= closeNear || lens.usualNear > 0.2f) return void(lens.usualNear = 0);
    } else lens.usualNear = 0;
    if (alive) il::call(lens.lens.object, "set_nearClipPlane", {&plane});
}

static void clearSet() {
    destroy(set.root.object);
    if (set.liquidMesh.object) destroy(set.liquidMesh.object);
    for (il::Held* h : {&set.root, &set.liquid, &set.liquidMesh, &set.liquidArray, &set.wisp, &set.exhale}) h->set(nullptr);
    for (auto& p : set.props) p.set(nullptr);
    std::fill(std::begin(set.shown), std::end(set.shown), false);
    set.wisping = set.exhaling = set.wet = false;
}

bool begin(const Look& next, const drugs::Model* model) {
    end(false);
    look = next, skin = model ? *model : drugs::Model{};
    bool ok = takeArms();
    Object* root = ok ? newRoot() : nullptr;
    if (root) takeSmoke(set.wisp, library.wisp.object, root), takeSmoke(set.exhale, library.exhale.object, root);
    static bool told;
    if (!told || !ok) told = true, logf("use: %s", !ok ? "no arms found, playing without hands" : root ? "arms and props ready" : "props have no place, playing with hands only");
    if (ok) seeClose(true);
    else restoreArms(false);
    return ok;
}

void show(const Scene& s, V mouth) {
    if (!arms.taken || !bonesAlive()) return;
    keepShowing();
    static const Rig rig = standardRig();
    Scene hands = s;
    for (int side = 0; side < 2; side++) {
        if (!s.shown[side]) hands.grip[side].at = {side ? 0.05f : -0.05f, -0.16f, 0.02f}, hands.grip[side].facing = yz({0, 1, 0}, {0, 0, 1}), hands.elbow[side] = {side ? 0.1f : -0.1f, -0.2f, 0};
        pose[side] = solve(rig, (Side)side, hands.grip[side], hands.elbow[side]);
    }
    if (!arms.placed) writeBones();
    arms.placed = true;
    reach.wanted = s.shown[Right], reach.want = s.end, reach.mouth = mouth, reach.hand = handOf(rig, Right, hands.grip[Right]).at;
    if (!il::alive(set.root.object)) return;
    showProps(s);
    showLiquid(s.liquid);
    smoke(set.wisp, set.wisping, s.wisp > 0.3f, s.tip, nullptr);
    smoke(set.exhale, set.exhaling, s.exhale > 0.15f, s.mouth, &library.exhaleFacing);
}

void sound(Sound which) {
    if (which == SoundCough) return voice::cough(lens.lens.object);
    if (which == SoundSigh) return voice::sigh(lens.lens.object);
    Object* source = library.sounds[which].object;
    bool loops = which == SoundBubble;
    Object* parent = loops ? transformOf(set.root.object) : arms.taken ? il::call(arms.body.object, "get_parent") : nullptr;
    Object* made = cloneInto(source, parent);
    if (!made) return;
    float later = loops ? 2.5f : 8;
    if (Object* player = playerOf(made)) {
        il::call(player, "set_VolumeMultiplier", {&library.volume[which]});
        il::call(player, "Play");
    }
    il::callStatic(unity("Object"), "Destroy", {made, &later}, "Object,Single");
}

static void unhide() {
    if (il::alive(held.object.object)) put(held.object.object, "set_localScale", held.size);
    held.object.set(nullptr);
}

void hide(Object* equippable) {
    Object* t = transformOf(equippable);
    if (t == held.object.object) return;
    unhide();
    if (!t) return;
    held.object.set(t);
    held.size = vec(t, "get_localScale");
    put(t, "set_localScale", V{});
}

void end(bool armsTaken) {
    tellReach();
    reach = {};
    seeClose(false);
    restoreArms(armsTaken);
    forgetArms();
    clearSet();
    unhide();
}

void leave() {
    end(false);
    voice::leave();
    lens.lens.set(nullptr), lens.place.set(nullptr);
    library.donor.set(nullptr), library.wisp.set(nullptr), library.exhale.set(nullptr);
    for (auto& s : library.sounds) s.set(nullptr);
    library.ready = false, library.tries = 0;
}
}
