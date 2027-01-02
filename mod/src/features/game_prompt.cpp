#include "game_prompt.hpp"
#include "camera.hpp"
#include "camera_cast.hpp"
#include "club_door.hpp"
#include <utility>

namespace gameprompt {
static nights::Prompt& sign = *new nights::Prompt;
static bool shown;
static auto& mouse = *new il::Held;
static auto& line = *new il::Held;

static void ring(float fill) {
    Object* hud = fill > 0 ? il::singleton(il::cls("ScheduleOne.UI", "HUD")) : nullptr;
    if (hud) il::call(hud, "ShowRadialIndicator", {&fill});
}

static Object* leftMouse() {
    if (il::alive(mouse.object)) return mouse.object;
    static bool looked;
    Class* type = std::exchange(looked, true) ? nullptr : il::cls("ScheduleOne.UI.Input", "InputPromptsBindingData");
    Object* all = type ? il::callStatic(il::cls("UnityEngine", "Resources"), "FindObjectsOfTypeAll", {il::typeOf(type)}, "Type") : nullptr;
    for (Object* o : il::array(all))
        if (il::alive(o) && il::text(il::get<Object*>(o, "ControlPath", nullptr)) == "<Mouse>/leftButton") mouse.set(o);
    if (type) logf("prompt: the game's left mouse sign %s", mouse.object ? "found" : "missing");
    return mouse.object;
}

bool show(const Frame& f, const std::string& text, float fill) {
    if (text.empty() || f.paused || !il::alive(f.camera)) {
        if (shown) sign.show(false), shown = false;
        return true;
    }
    if (!il::alive(sign.root.object) && !sign.make("leet prompt", {0, -50, 0}, {0.3f, 0.3f, 0.02f}, 3)) return false;
    Object *eye = camera::transformOf(f.camera), *t = camera::transformOf(sign.root.object);
    use::Q turn = camera::quat(eye, "get_rotation");
    camera::put(t, "set_position", camera::vec(eye, "get_position") + use::turn(turn, {0, 0, 0.55f})), camera::put(t, "set_rotation", turn);
    sign.say(text);
    if (!shown) sign.show(true), shown = true;
    ring(fill);
    return true;
}

void step(const Frame& f, const std::string& text, bool click, float fill) {
    struct Paint { float r = 1, g = 1, b = 1, a = 1; };
    static std::string now;
    show(f, "", 0);
    Object* canvas = text.empty() || f.paused || f.covered || !il::alive(f.camera) ? nullptr : il::singleton(il::cls("ScheduleOne.UI", "InteractionCanvas"));
    if (!canvas) return;
    if (text != now || !line.object) now = text, line.set(il::str(text));
    Object *eye = camera::transformOf(f.camera), *icon = click ? leftMouse() : nullptr;
    use::V at = camera::vec(eye, "get_position") + use::turn(camera::quat(eye, "get_rotation"), {0, 0, 0.55f});
    Paint words = il::get(canvas, "DefaultMessageColor", Paint{}), tint = icon ? il::get(icon, "SpriteColor", Paint{}) : Paint{};
    Object *sprite = icon ? il::get<Object*>(icon, "Sprite", nullptr) : nullptr, *label = icon ? il::get<Object*>(icon, "SpriteLabel", nullptr) : nullptr;
    Vec2 size = icon ? il::get(icon, "SpriteSize", Vec2{32, 32}) : Vec2{32, 32};
    float dots = icon ? il::get(icon, "SpritePixelMultiplier", 1.f) : 1;
    bool back = icon && il::get(icon, "EnableSpriteBackdrop", false), ok = false;
    size.x *= 1.5f, size.y *= 1.5f;
    il::call(canvas, "EnableInteractionDisplay", {&at, line.object, &words, sprite, &tint, label ? label : il::str(""), &dots, &size, &back}, nullptr, &ok);
    static bool told;
    if (!std::exchange(told, true)) logf("prompt: step line %s", ok ? "shown" : "failed");
    ring(fill);
}
void clear() { sign.remove(), line.set(nullptr), shown = false; }
}
