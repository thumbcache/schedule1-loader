#include "character_library.hpp"
#include "il2cpp.hpp"
#include "models.hpp"

namespace character {
static il::Held shelf;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Class* library() { return il::cls("ScheduleOne.Avatar", "AvatarObjectLibrary"); }

Object* avatarObject(const std::string& id) {
    Object* all = nullptr;
    if (id.empty() || !il::getStatic(library(), "_avatarObjects", &all) || !all) return nullptr;
    Object* key = il::str(id);
    if (!il::value(il::call(all, "ContainsKey", {key}), false)) return nullptr;
    Object* found = il::call(all, "get_Item", {key});
    return il::alive(found) ? found : nullptr;
}

static Object* shelfTransform() {
    if (!il::alive(shelf.object)) {
        Object* holder = il::create(unity("GameObject"));
        bool ok = false, no = false;
        il::call(holder, ".ctor", {il::str("leet characters")}, "String", &ok);
        if (!ok) return nullptr;
        il::call(holder, "SetActive", {&no});
        il::callStatic(unity("Object"), "DontDestroyOnLoad", {holder});
        shelf.set(holder);
    }
    return il::call(shelf.object, "get_transform");
}

Object* clonePrefab(Object* component, const std::string& name) {
    Object* source = il::alive(component) ? il::call(component, "get_gameObject") : nullptr;
    Object* parent = source ? shelfTransform() : nullptr;
    if (!parent) return nullptr;
    Object* copy = il::callStatic(unity("Object"), "Instantiate", {source, parent}, "Object,Transform");
    if (!il::alive(copy)) return nullptr;
    il::call(copy, "set_name", {il::str(name)});
    models::keep(copy);
    Object* same = il::call(copy, "GetComponent", {il::typeOf(il::classOf(component))}, "Type");
    return il::alive(same) ? same : nullptr;
}

static Object* paintLayer(Object* donor, const Paint& paint) {
    Object* layer = il::callStatic(unity("Object"), "Instantiate", {donor}, "Object");
    Object* texture = paint.texture.empty() ? nullptr : models::texture(paint.texture);
    if (!il::alive(layer) || (!paint.texture.empty() && !texture)) return nullptr;
    models::keep(layer);
    if (texture) il::setRef(layer, "_texture", texture);
    if (paint.replaceNormal) il::setRef(layer, "_normal", paint.normal.empty() ? nullptr : models::dataTexture(paint.normal));
    if (paint.order) il::write<short>(layer, "_layeringOrder", (short)paint.order);
    return layer;
}

Object* cloneObject(const std::string& donorId, const std::string& id, const Paint& paint) {
    if (Object* there = avatarObject(id)) return there;
    static std::map<std::string, bool> failed;
    if (failed[id]) return nullptr;
    Object* donor = avatarObject(donorId);
    if (!donor) return nullptr;
    failed[id] = true;
    auto layers = il::list(il::get<Object*>(donor, "_layers", nullptr));
    bool painted = !paint.texture.empty() || paint.replaceNormal || paint.order;
    if (painted && layers.empty()) return nullptr;
    Object* made = clonePrefab(donor, id);
    if (!made) return nullptr;
    if (painted) {
        Object* layer = paintLayer(layers[0], paint);
        int first = 0;
        bool ok = false;
        if (layer) il::call(il::get<Object*>(made, "_layers", nullptr), "set_Item", {&first, layer}, nullptr, &ok);
        if (!ok) return logf("character: layer of %s failed", id.c_str()), nullptr;
    }
    il::setRef(made, "_id", il::str(id));
    Object* all = nullptr;
    il::getStatic(library(), "_avatarObjects", &all);
    il::call(all, "Add", {il::str(id), made});
    bool ok = avatarObject(id) != nullptr;
    failed[id] = !ok;
    logf("character: made %s from %s, %s", id.c_str(), donorId.c_str(), ok ? "ok" : "failed");
    return ok ? made : nullptr;
}

bool packedFrom(Object* object, Packed& out) {
    Object* boxed = il::alive(object) ? il::call(object, "Serialize") : nullptr;
    if (!boxed) return false;
    out = *(Packed*)il::unbox(boxed);
    return out.id != nullptr;
}

bool packed(const std::string& id, const Tint* tint, Packed& out) {
    Object* object = avatarObject(id);
    if (!object) return false;
    if (!tint) return packedFrom(object, out);
    Tint color = *tint;
    Object* boxed = il::call(object, "SerializeWithPrimaryColor", {&color});
    if (!boxed) return false;
    out = *(Packed*)il::unbox(boxed);
    return out.id != nullptr;
}
}
