#include "character_library.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "outfits.hpp"
#include <algorithm>
#include <cmath>

namespace character {
struct Studio {
    il::Held creator, container, screen, avatar, state;
    Vec3 middle, toCamera;
    float zoom = 0, sinceApply = 9, wide = 0;
    int applied = -1, outfit = -1;
    bool dressed = false, active = false;
};
static Studio studio;

static Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }
static Object* objectOf(Object* o) { return il::alive(o) ? il::call(o, "get_gameObject") : nullptr; }
static Vec3 placeOf(Object* o) { return il::value(il::call(transformOf(o), "get_position"), Vec3{}); }
static void setActive(Object* gameObject, bool on) {
    if (il::alive(gameObject)) il::call(gameObject, "SetActive", {&on});
}

bool studioActive() { return studio.active; }
bool studioLost() { return studio.active && il::alive(studio.state.object) && !il::value(il::call(studio.state.object, "get_IsActive"), true); }

static bool findStudio() {
    Object* c = il::singleton(il::cls("ScheduleOne.CharacterCreator", "CharacterCreator"));
    if (!c || il::value(il::call(c, "get_IsOpen"), true)) return false;
    Object *container = il::get<Object*>(c, "_container", nullptr), *spot = il::get<Object*>(c, "_cameraPosition", nullptr);
    Object *rig = il::get<Object*>(c, "_avatarContainer", nullptr), *avatar = il::get<Object*>(c, "_avatar", nullptr);
    if (!il::alive(container) || !il::alive(spot) || !il::alive(rig) || !il::alive(avatar)) return false;
    studio.creator.set(c), studio.avatar.set(avatar);
    studio.container.set(objectOf(container));
    studio.state.set(il::get<Object*>(c, "_state", nullptr));
    Object* screen = il::call(transformOf(container), "Find", {il::str("Character Creator Interface")});
    studio.screen.set(objectOf(screen));
    studio.middle = placeOf(rig);
    Vec3 to = placeOf(spot) - studio.middle;
    float length = std::sqrt(to.x * to.x + to.z * to.z);
    if (length < 0.1f || !studio.screen.object) return false;
    studio.toCamera = {to.x / length, 0, to.z / length};
    return true;
}

static void aim(Object* camera) {
    float t = studio.zoom, distance = 3.0f + (0.95f - 3.0f) * t, height = 0.93f + (1.68f - 0.93f) * t, field = 40;
    float seen = 2 * distance * std::tan(field * 0.00872665f), aside = seen * studio.wide;
    Vec3 f{-studio.toCamera.x, 0, -studio.toCamera.z}, right{f.z, 0, -f.x};
    Vec3 at = studio.middle + studio.toCamera * distance + right * aside;
    at.y = studio.middle.y + height;
    float half = std::atan2(f.x, f.z) / 2, none = 0;
    Quat turn{0, std::sin(half), 0, std::cos(half)};
    bool keep = false;
    il::call(camera, "OverrideTransform", {&at, &turn, &none, &keep});
}

bool studioOpen(Object* player, Object* camera) {
    if (studio.active) return true;
    if (!il::alive(player) || !findStudio()) {
        logf("character: the character room was not found");
        studio = {};
        return false;
    }
    setActive(studio.screen.object, false);
    setActive(studio.container.object, true);
    if (il::alive(studio.state.object)) il::call(studio.state.object, "PushToDefaultParent");
    float field = 40, none = 0;
    il::call(camera, "OverrideFOV", {&field, &none});
    studio.zoom = 0, studio.wide = 0.29f, studio.applied = -1, studio.dressed = false, studio.sinceApply = 9;
    studio.active = true;
    aim(camera);
    static bool told;
    if (!told) told = true, logf("character: editor opened");
    return true;
}

static bool clothingFrom(Object* item, Packed& out) {
    Object* boxed = il::call(item, "GetSerializedAvatarObject");
    if (boxed) out = *(Packed*)il::unbox(boxed);
    return out.id != nullptr;
}

static Object* outfitOf(Object* player) {
    std::vector<Object*> worn;
    bool trying = outfits::trial(worn);
    Object* appearance = trying ? nullptr : il::call(il::get<Object*>(player, "Avatar", nullptr), "get_Appearance");
    if (appearance) worn = il::list(il::get<Object*>(appearance, "_wornObjects", nullptr));
    Object* outfit = il::callStatic(il::cls("UnityEngine", "ScriptableObject"), "CreateInstance", {il::typeOf(il::cls("ScheduleOne.Core.Avatar", "Outfit"))}, "Type");
    Object* all = il::newArray(il::cls("ScheduleOne.Core.Avatar", "SerializedAvatarObject"), worn.size());
    if (!outfit || !all) return nullptr;
    il::setRef(outfit, "AvatarObjects", all);
    int count = 0;
    for (Object* o : worn)
        if (Packed p; trying ? clothingFrom(o, p) : packedFrom(o, p)) ((Packed*)((char*)all + 0x20))[count++] = p;
    il::stored(all, count * sizeof(Packed));
    return count == (int)worn.size() ? outfit : nullptr;
}

static void dress(Object* player, Object* appearance, bool clothes) {
    studio.dressed = clothes, studio.outfit = outfits::trialRevision();
    if (!clothes) return void(il::call(appearance, "RemoveOutfit"));
    il::Held outfit;
    outfit.set(outfitOf(player));
    if (!outfit.object) return logf("character: clothes could not be read");
    il::call(appearance, "ApplyOutfit", {outfit.object}, "Outfit");
    il::callStatic(il::cls("UnityEngine", "Object"), "Destroy", {outfit.object}, "Object");
    outfit.set(nullptr);
}

void studioTick(Object* player, Object* camera, const Look& look, int revision, const View& view, float dt) {
    if (!studio.active || !il::alive(studio.creator.object) || !il::alive(studio.avatar.object)) return;
    il::write(studio.creator.object, "_rigTargetY", view.turn);
    float next = studio.zoom + (view.zoom - studio.zoom) * std::min(1.f, dt * 9);
    if (std::fabs(next - studio.zoom) > 0.0004f) studio.zoom = next, aim(camera);
    Object* appearance = il::call(studio.avatar.object, "get_Appearance");
    if (!il::alive(appearance)) return;
    studio.sinceApply += dt;
    bool first = studio.applied < 0;
    if (revision != studio.applied && studio.sinceApply > 0.07f) {
        studio.sinceApply = 0, studio.applied = revision;
        Object* mine = writeLook(il::call(player, "get_CurrentAppearance"), look);
        Object* naked = mine ? il::call(mine, "GenerateNakedAppearance") : nullptr;
        bool ok = false;
        if (naked) il::call(appearance, "ApplyNakedAppearance", {naked}, nullptr, &ok);
        if (first) logf("character: preview %s", ok ? "ok" : "failed");
    }
    if (first || studio.dressed != view.clothes || studio.outfit != outfits::trialRevision()) dress(player, appearance, view.clothes);
    applyBody(studio.avatar.object, look.extras);
}

void studioClose(Object* camera, bool interrupted) {
    if (!studio.active) return;
    if (il::alive(studio.creator.object)) il::write(studio.creator.object, "_rigTargetY", 0.f);
    if (il::alive(studio.state.object)) il::call(studio.state.object, "RemoveFromDefaultParent");
    setActive(studio.container.object, false);
    setActive(studio.screen.object, true);
    if (il::alive(camera)) {
        float none = 0;
        bool yes = true, look = !interrupted;
        Object* me = nullptr;
        il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "Local", &me);
        Object* health = il::alive(me) ? il::get<Object*>(me, "Health", nullptr) : nullptr;
        bool dead = il::alive(health) && !il::value(il::call(health, "get_IsAlive"), true);
        if (!dead) il::call(camera, "StopTransformOverride", {&none, &look, &yes});
        il::call(camera, "StopFOVOverride", {&none});
    }
    for (il::Held* h : {&studio.creator, &studio.container, &studio.screen, &studio.avatar, &studio.state}) h->set(nullptr);
    studio = {};
}
}
