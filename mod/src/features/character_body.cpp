#include "character_library.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace character {
struct ColorEntry { Object* name; Tint tint; };

static std::string textOf(Object* o, const char* field) { return il::text(il::get<Object*>(o, field, nullptr)); }

static void readMarks(Object* appearance, Marks& marks) {
    Object* all = il::get<Object*>(appearance, "AdditionalAvatarObjects", nullptr);
    if (!all) return;
    size_t count = std::min<size_t>(*(size_t*)((char*)all + 0x18), 64);
    auto* entries = (Packed*)((char*)all + 0x20);
    for (size_t i = 0; i < count; i++) {
        std::string id = il::text(entries[i].id);
        Object* colors = entries[i].colors;
        if (id.empty()) continue;
        bool faded = known(faceDetails, id) && colors && *(size_t*)((char*)colors + 0x18);
        marks[id] = faded ? ((ColorEntry*)((char*)colors + 0x20))->tint.a : 1;
    }
}

Look readLook(Object* a, const Extras& extras) {
    Look l;
    l.gender = il::get(a, "Gender", 1), l.weight = il::get(a, "Weight", 0.4f);
    l.skin = il::get(a, "SkinColor", l.skin), l.hairColor = il::get(a, "HairColor", l.hairColor), l.eyes = il::get(a, "EyeballColor", l.eyes);
    l.hair = textOf(a, "HairStyleId"), l.face = textOf(a, "FaceId"), l.beard = textOf(a, "FacialHairId");
    l.pupil = il::get(a, "PupilDilation", l.pupil), l.upperLid = il::get(a, "UpperEyelidPosition", l.upperLid), l.lowerLid = il::get(a, "LowerEyelidPosition", l.lowerLid);
    l.browScale = il::get(a, "EyebrowScale", l.browScale), l.browThickness = il::get(a, "EyebrowThickness", l.browThickness);
    l.browHeight = il::get(a, "EyebrowHeight", l.browHeight), l.browAngle = il::get(a, "EyebrowAngle", l.browAngle);
    readMarks(a, l.marks);
    if (std::string detail = textOf(a, "FacialDetailId"); !detail.empty()) l.marks[detail] = il::get(a, "FacialDetailIntensity", 0.5f);
    l.extras = extras;
    clamp(l);
    return l;
}

static void writeMarks(Object* a, const Look& l) {
    Marks had;
    readMarks(a, had);
    for (auto& [id, strength] : had)
        if (!l.marks.count(id) || known(faceDetails, id) || id == "chesthair") il::call(a, "RemoveAvatarObject", {il::str(id)});
    il::setRef(a, "FacialDetailId", il::str(""));
    bool detailUsed = false;
    for (auto& [id, strength] : l.marks) {
        bool detail = known(faceDetails, id);
        if (detail && !detailUsed) {
            detailUsed = true;
            il::setRef(a, "FacialDetailId", il::str(id));
            il::write(a, "FacialDetailIntensity", strength);
            continue;
        }
        if (!detail && id != "chesthair" && had.count(id)) continue;
        Tint dark{0, 0, 0, strength}, hair = l.hairColor;
        Packed p;
        if (packed(id, detail ? &dark : id == "chesthair" ? &hair : nullptr, p)) il::call(a, "AddAvatarObject", {&p});
    }
}

Object* writeLook(Object* appearance, const Look& l) {
    Object* a = appearance ? il::call(appearance, "Clone") : nullptr;
    if (!a) return nullptr;
    il::write(a, "Gender", l.gender), il::write(a, "Weight", l.weight);
    il::write(a, "SkinColor", l.skin), il::write(a, "HairColor", l.hairColor), il::write(a, "EyeballColor", l.eyes);
    il::setRef(a, "HairStyleId", il::str(l.hair)), il::setRef(a, "FaceId", il::str(l.face)), il::setRef(a, "FacialHairId", il::str(l.beard));
    il::write(a, "PupilDilation", l.pupil), il::write(a, "UpperEyelidPosition", l.upperLid), il::write(a, "LowerEyelidPosition", l.lowerLid);
    il::write(a, "EyebrowScale", l.browScale), il::write(a, "EyebrowThickness", l.browThickness);
    il::write(a, "EyebrowHeight", l.browHeight), il::write(a, "EyebrowAngle", l.browAngle);
    writeMarks(a, l);
    return il::value(il::call(a, "IsValid"), false) ? a : nullptr;
}

struct Bone { il::Held real, proxy; std::string name; };
struct Body {
    il::Held appearance;
    std::vector<Bone> bones;
    Extras extras;
    Tint skin;
    int version = -1;
};
static std::map<void*, Body> bodies;

static void release(Body& b) {
    for (auto& bone : b.bones) bone.real.set(nullptr), bone.proxy.set(nullptr);
    b.appearance.set(nullptr);
}

void forgetBodies() {
    for (auto& [key, b] : bodies) release(b);
    bodies.clear();
}

static void dropDead() {
    for (auto it = bodies.begin(); it != bodies.end();) {
        if (il::alive(it->second.appearance.object)) ++it;
        else release(it->second), it = bodies.erase(it);
    }
}

static const char* textureOf(const std::string& id) {
    static const std::map<std::string, const char*> files = {
        {"leet_freckles", "freckles"}, {"leet_moles", "moles"}, {"leet_patches", "patches"}, {"leet_scars", "scars"},
        {"leet_face_cheek", "face_cheek"}, {"leet_face_brow", "face_brow"}, {"leet_face_stitches", "face_stitches"}, {"leet_face_lip", "face_lip"},
        {"leet_muscle_full", "muscle_full"}, {"leet_muscle_arms_legs", "muscle_arms_legs"}, {"leet_muscle_top", "muscle_top"}, {"leet_muscle_arms", "muscle_arms"}};
    auto it = files.find(id);
    return it == files.end() ? nullptr : it->second;
}

static bool readyMark(const std::string& id) {
    const char* file = textureOf(id);
    if (!file) return false;
    bool face = faceMark(id), muscle = id.rfind("leet_muscle", 0) == 0;
    Paint paint{std::string("clothing/skin/") + file + ".png", muscle ? "clothing/skin/muscle_normal.png" : "", face ? 1 : muscle ? -1 : 3, true};
    return cloneObject(face ? "teardrop" : "chesthair", id, paint) != nullptr;
}

static Tint shade(const Tint& s, float r, float g, float b, float a) { return {s.r * r, s.g * g, s.b * b, a}; }
static Tint tintOf(const std::string& id, const Tint& skin, float strength) {
    float light = skin.r * 0.3f + skin.g * 0.59f + skin.b * 0.11f, dim = 0.6f + 0.4f * std::sqrt(light);
    if (id == "leet_freckles") return shade(skin, 0.68f, 0.61f, 0.54f, 0.85f * strength);
    if (id == "leet_moles") return shade(skin, 0.48f, 0.40f, 0.36f, strength);
    if (id == "leet_patches") return {skin.r * 0.15f + 0.79f, skin.g * 0.15f + 0.65f, skin.b * 0.15f + 0.56f, strength};
    return {dim, dim, dim, strength};
}

struct Worn { int layers = 0; bool top = false, bottom = false; };
static Worn wornBy(Object* appearance) {
    Worn w;
    for (Object* o : il::list(il::get<Object*>(appearance, "_appliedObjects", nullptr))) {
        if (!il::alive(o) || textOf(o, "_id").rfind("leet_muscle", 0) == 0) continue;
        for (Object* layer : il::list(il::get<Object*>(o, "_layers", nullptr))) {
            if (!il::alive(layer) || il::get(layer, "_type", 0) != 0) continue;
            int order = il::get<short>(layer, "_layeringOrder", 0);
            w.layers++;
            w.bottom |= order >= 30 && order < 40, w.top |= (order >= 22 && order < 30) || (order >= 40 && order < 60);
            if (order >= 60) w.top = w.bottom = true;
        }
    }
    return w;
}

static std::map<std::string, Tint> wanted(Object* appearance, const Extras& e, const Tint& skin) {
    std::map<std::string, Tint> out;
    Worn w = wornBy(appearance);
    for (Object* o : il::list(il::get<Object*>(appearance, "_appliedObjects", nullptr)))
        if (il::alive(o) && !faceMark(textOf(o, "_id")) && ownMark(textOf(o, "_id"))) w.layers--;
    int body = 0;
    for (auto& [id, strength] : e.marks) {
        if (!faceMark(id) && w.layers + body >= 8) continue;
        out[id] = tintOf(id, skin, strength), body += !faceMark(id);
    }
    if (e.definition < 0.02f) return out;
    if (w.layers + body >= 8) return out;
    out[w.top && w.bottom ? "leet_muscle_arms" : w.top ? "leet_muscle_arms_legs" : w.bottom ? "leet_muscle_top" : "leet_muscle_full"] = shade(skin, 1.0864f, 1.0864f, 1.0864f, e.definition);
    return out;
}

static void applyMarks(Object* appearance, const Extras& e, const Tint& skin, bool repaintAll) {
    auto want = wanted(appearance, e, skin);
    bool yes = true;
    for (Object* o : il::list(il::get<Object*>(appearance, "_appliedObjects", nullptr))) {
        std::string id = il::alive(o) ? textOf(o, "_id") : "";
        if (!ownMark(id) && id.rfind("leet_muscle", 0)) continue;
        if (!repaintAll && want.erase(id)) continue;
        il::call(appearance, "RemoveNakedObject", {o, &yes});
    }
    for (auto& [id, tint] : want) {
        Packed p;
        if (readyMark(id) && packed(id, &tint, p)) il::call(appearance, "ApplyNakedObject", {&p, &yes});
    }
}

static Vec3 scaleOf(const std::string& bone, const Extras& e) {
    float m = e.build > 0 ? e.build : e.build * 0.55f;
    auto grow = [&](float build, float own = 0, float value = 0) { return 1 + build * m + own * (value > 0 ? value : value * 0.6f); };
    auto even = [](float v) { return Vec3{v, 1, v}; };
    auto ends = [&](const char* tail) { return bone == std::string("Left") + tail || bone == std::string("Right") + tail; };
    if (ends("Shoulder")) return {grow(0.34f, 0.14f, e.shoulders), grow(0.20f, 0.12f, e.shoulders), grow(0.34f, 0.14f, e.shoulders)};
    if (ends("Arm")) return {grow(0.78f, 0.25f, e.arms), 1, grow(0.72f, 0.25f, e.arms)};
    if (ends("ForeArm")) return even(grow(0.46f, 0.16f, e.arms));
    if (ends("Hand")) return even(grow(0.08f));
    if (ends("UpLeg")) return even(grow(0.26f, 0.16f, e.legs));
    if (ends("Leg")) return {grow(0.30f, 0.14f, e.legs), 1, grow(0.34f, 0.14f, e.legs)};
    if (bone == "Spine2") return {grow(0.30f, 0.10f, e.chest) + 0.05f * e.shoulders, 1, grow(0.30f, 0.16f, e.chest)};
    if (bone == "Spine1") return {grow(0.17f, 0.05f, e.chest), 1, grow(0.12f, 0.05f, e.chest)};
    if (bone == "Spine") return {grow(0.03f), 1, 1};
    if (bone == "Neck") return {grow(0.36f), 1, grow(0.30f)};
    if (bone == "Hips") return even(grow(0.05f, 0.02f, e.legs));
    return {1, 1, 1};
}

static bool shaped(const Extras& e) { return e.build || e.shoulders || e.arms || e.chest || e.legs; }

static Object* makeProxy(Object* real, const std::string& name) {
    Object* made = il::create(il::cls("UnityEngine", "GameObject"));
    bool ok = false, world = false;
    il::call(made, ".ctor", {il::str("leet " + name)}, "String", &ok);
    Object* t = ok ? il::call(made, "get_transform") : nullptr;
    if (t) il::call(t, "SetParent", {real, &world}, "Transform,Boolean");
    return t;
}

static bool makeBones(Body& b, Object* appearance) {
    if (!b.bones.empty()) return true;
    auto meshes = il::array(il::get<Object*>(appearance, "_bodyMeshes", nullptr));
    if (meshes.empty() || !il::alive(meshes[0])) return false;
    for (Object* real : il::array(il::call(meshes[0], "get_bones"))) {
        if (!il::alive(real)) continue;
        std::string name = il::text(il::call(real, "get_name"));
        if (name.rfind("mixamorig:", 0)) continue;
        name = name.substr(10);
        Vec3 one = scaleOf(name, {.build = 1, .shoulders = 1, .arms = 1, .chest = 1, .legs = 1, .marks = {}});
        if (one.x == 1 && one.y == 1 && one.z == 1) continue;
        Object* proxy = makeProxy(real, name);
        if (!proxy) continue;
        Bone& bone = b.bones.emplace_back();
        bone.real.set(real), bone.proxy.set(proxy), bone.name = name;
    }
    static bool told;
    if (!told) told = true, logf("character: %d body parts can be shaped", (int)b.bones.size());
    return !b.bones.empty();
}

static void useProxies(Body& b, Object* mesh) {
    Object* bones = il::alive(mesh) ? il::call(mesh, "get_bones") : nullptr;
    if (!bones) return;
    auto** slots = (Object**)((char*)bones + 0x20);
    size_t count = *(size_t*)((char*)bones + 0x18);
    bool changed = false;
    for (size_t i = 0; i < count; i++)
        for (auto& bone : b.bones)
            if (slots[i] && il::nativePtr(slots[i]) == il::nativePtr(bone.real.object)) il::put(bones, i, bone.proxy.object), changed = true;
    if (changed) il::call(mesh, "set_bones", {bones});
}

static void applyShape(Body& b, Object* appearance, const Extras& e) {
    if (b.bones.empty() && !shaped(e)) return;
    if (!makeBones(b, appearance)) return;
    for (auto& bone : b.bones) {
        if (!il::alive(bone.proxy.object)) continue;
        Vec3 scale = scaleOf(bone.name, e);
        il::call(bone.proxy.object, "set_localScale", {&scale});
    }
    for (Object* mesh : il::array(il::get<Object*>(appearance, "_bodyMeshes", nullptr))) useProxies(b, mesh);
    useProxies(b, il::get<Object*>(appearance, "_faceMesh", nullptr));
    Class* skinned = il::cls("ScheduleOne.Core.Avatar", "SkinnedAvatarAttachment");
    for (Object* o : il::list(il::get<Object*>(appearance, "_appliedObjects", nullptr)))
        for (Object* attachment : il::alive(o) ? il::array(il::get<Object*>(o, "_attachments", nullptr)) : std::vector<Object*>{})
            if (il::alive(attachment) && il::isA(attachment, skinned))
                for (Object* mesh : il::array(il::get<Object*>(attachment, "_skinnedMeshes", nullptr))) useProxies(b, mesh);
}

static void applyHeight(Object* avatar, float height) {
    Object* t = il::call(avatar, "get_transform");
    Vec3 now = il::value(il::call(t, "get_localScale"), Vec3{1, 1, 1}), want{height, height, height};
    if (std::fabs(now.x - height) > 0.0005f || std::fabs(now.y - height) > 0.0005f) il::call(t, "set_localScale", {&want});
}

static Extras softened(Extras e) {
    e.build *= 0.5f, e.arms *= 0.5f;
    e.height = 1, e.shoulders = e.chest = e.legs = 0;
    std::erase_if(e.marks, [](auto& m) { return faceMark(m.first); });
    return e;
}

void applyBody(Object* avatar, const Extras& given, bool firstPerson) {
    Object* appearance = il::alive(avatar) ? il::call(avatar, "get_Appearance") : nullptr;
    if (!il::alive(appearance) || !il::get<Object*>(appearance, "_appliedNakedAppearance", nullptr)) return;
    Object* applied = il::get<Object*>(appearance, "_appliedObjects", nullptr);
    auto found = bodies.find(il::nativePtr(appearance));
    if (!applied || (given.plain() && found == bodies.end())) return;
    dropDead();
    Extras e = firstPerson ? softened(given) : given;
    Body& b = bodies[il::nativePtr(appearance)];
    b.appearance.set(appearance);
    if (!firstPerson) applyHeight(avatar, e.height);
    Tint skin = il::get(appearance, "_appliedSkinColor", Tint{});
    bool repaint = !(skin == b.skin) || e.definition != b.extras.definition || e.marks != b.extras.marks;
    if (!repaint && e == b.extras && il::get(applied, "_version", 0) == b.version) return;
    applyMarks(appearance, e, skin, repaint);
    applyShape(b, appearance, e);
    b.extras = e, b.skin = skin, b.version = il::get(applied, "_version", 0);
}
}
