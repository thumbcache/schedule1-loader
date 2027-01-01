#include "hud_line.hpp"
#include "il2cpp.hpp"
#include <map>
#include <mutex>

namespace hudline {
struct Wish { std::string text; DWORD at = 0; bool shown = false; };
static std::mutex guard;
static std::map<std::string, Wish>& wishes = *new std::map<std::string, Wish>;

struct Line { il::Held object, label; std::string text; };
static std::map<std::string, Line>& lines = *new std::map<std::string, Line>;

static Object* part(Object* o, Class* type) {
    bool hidden = true;
    Object* found = il::alive(o) && type ? il::call(o, "GetComponentInChildren", {il::typeOf(type), &hidden}, "Type") : nullptr;
    return il::alive(found) ? found : nullptr;
}
static void destroy(Object* o) {
    if (il::alive(o)) il::callStatic(il::cls("UnityEngine", "Object"), "Destroy", {o}, "Object");
}
static void drop(Line& l) {
    destroy(l.object.object);
    l.object.set(nullptr), l.label.set(nullptr);
}

static bool make(const std::string& id, Line& l) {
    Object* compass = il::singleton(il::cls("ScheduleOne.UI.Compass", "CompassManager"));
    Object* source = compass ? il::get<Object*>(compass, "_curfewActiveWarning", nullptr) : nullptr;
    Object* t = il::alive(source) ? il::call(source, "get_transform") : nullptr;
    Object* parent = il::alive(t) ? il::call(t, "get_parent") : nullptr;
    if (!il::alive(parent)) return false;
    Object* copy = il::callStatic(il::cls("UnityEngine", "Object"), "Instantiate", {source, parent}, "Object,Transform");
    if (!il::alive(copy)) return false;
    l.object.set(copy);
    il::call(copy, "set_name", {il::str("leet line " + id)});
    for (Class* type : {il::cls("UnityEngine.Localization.Components", "LocalizeStringEvent"), il::cls("ScheduleOne.Localization", "SmartLocalizeStringEvent")})
        if (Object* words = part(copy, type)) il::callStatic(il::cls("UnityEngine", "Object"), "DestroyImmediate", {words}, "Object");
    Object* label = part(copy, il::cls("TMPro", "TextMeshProUGUI"));
    if (!label) return drop(l), false;
    l.label.set(label), l.text.clear();
    logf("hud: line for %s copied from the curfew line", id.c_str());
    return true;
}

static bool show(const std::string& id, const std::string& text) {
    Line& l = lines[id];
    if (!il::alive(l.object.object) || !il::alive(l.label.object)) {
        drop(l);
        if (!make(id, l)) return false;
    }
    if (l.text != text) il::call(l.label.object, "set_text", {il::str(text)}), l.text = text;
    bool on = true;
    if (!il::value(il::call(l.object.object, "get_activeSelf"), false)) il::call(l.object.object, "SetActive", {&on});
    return true;
}

bool want(const std::string& id, const std::string& text) {
    std::lock_guard g(guard);
    Wish& w = wishes[id];
    w.text = text, w.at = GetTickCount();
    return w.shown;
}

bool any() { return !lines.empty(); }

void tick() {
    static DWORD failed;
    std::map<std::string, Wish> now;
    {
        std::lock_guard g(guard);
        std::erase_if(wishes, [](auto& w) { return GetTickCount() - w.second.at > 400; });
        now = wishes;
    }
    std::erase_if(lines, [&](auto& l) {
        if (now.count(l.first)) return false;
        drop(l.second);
        return true;
    });
    for (auto& [id, w] : now) {
        bool made = (!failed || GetTickCount() - failed > 2000) && show(id, w.text);
        if (!made && (!failed || GetTickCount() - failed > 2000)) failed = GetTickCount(), lines.erase(id);
        std::lock_guard g(guard);
        if (auto it = wishes.find(id); it != wishes.end()) it->second.shown = made;
    }
}
}
