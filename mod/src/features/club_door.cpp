#include "club_door.hpp"
#include "servers.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>
#include <mutex>

namespace nights {
static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }
static Object* add(Object* o, Class* type) { return type ? il::call(o, "AddComponent", {il::typeOf(type)}, "Type") : nullptr; }

void Travel::go(Vec3 where) {
    if (busy()) return;
    to = where, left = 1.6f;
}
void Travel::tick(float dt) {
    if (!busy()) return;
    float before = left, after = std::max(0.f, before - dt);
    left = after;
    if (before > 0.9f && after <= 0.9f) game::teleport(to);
}
void Travel::curtain() const {
    float m = left, dark = m <= 0 ? 0 : m > 1.1f ? (1.6f - m) * 2 : m < 0.6f ? m / 0.6f : 1;
    if (dark > 0) ImGui::GetBackgroundDrawList()->AddRectFilled({0, 0}, ImGui::GetIO().DisplaySize, IM_COL32(0, 0, 0, int(255 * std::min(1.f, dark))));
}

static int layerFor() {
    Object* manager = il::singleton(il::cls("ScheduleOne.Interaction", "InteractionManager"));
    int mask = manager ? il::value(il::call(manager, "get_InteractionMask"), 0) : 0;
    for (int i = 0; i < 31; i++)
        if (mask >> i & 1) return i;
    return 0;
}

bool Prompt::make(const char* called, Vec3 where, Vec3 wide, float far_) {
    remove();
    name = called, at = where, size = wide, reach = far_;
    Object* o = il::create(unity("GameObject"));
    bool ok = false, off = false, on = true;
    il::call(o, ".ctor", {il::str(name)}, "String", &ok);
    if (!ok) return false;
    root.set(o);
    int layer = layerFor();
    il::call(o, "SetActive", {&off});
    il::call(o, "set_layer", {&layer});
    il::call(transformOf(o), "set_position", {&at});
    Object *box = add(o, unity("BoxCollider")), *part = add(o, il::cls("ScheduleOne.Interaction", "InteractableObject"));
    if (!il::alive(box) || !il::alive(part)) return remove(), false;
    il::call(box, "set_size", {&size});
    il::call(box, "set_isTrigger", {&on});
    il::write(part, "MaxInteractionRange", reach);
    il::setRef(part, "displayLocationCollider", box);
    interact.set(part);
    say("Use");
    il::call(o, "SetActive", {&on});
    bool awake = il::value(il::call(part, "get_enabled"), false);
    if (!awake) logf("nights: %s was switched off by the game", name.c_str());
    return awake;
}
void Prompt::say(const std::string& line) {
    if (line == text || !il::alive(interact.object)) return;
    text = line;
    il::call(interact.object, "SetMessage", {il::str(line)}, "String");
}

static double seconds() { return (double)GetTickCount64() / 1000; }

static std::mutex offerLock;
static std::string& offer = *new std::string;
static float offerTime;

static bool aimedAt(const Prompt& p, const Frame& f) {
    if (f.paused || !f.focused || talking(f)) return false;
    Object* eye = transformOf(f.camera);
    Vec3 from = il::value(il::call(eye, "get_position"), Vec3{}), way = il::value(il::call(eye, "get_forward"), Vec3{}), head = feet(f) + Vec3{0, 1.5f, 0};
    float away = 0;
    if (!eye || !rayBox(&from.x, &way.x, &p.at.x, &p.size.x, 0.12f, away) || away > 9) return false;
    Vec3 off = from + way * away - head;
    return std::sqrt(off.x * off.x + off.y * off.y + off.z * off.z) < p.reach;
}

static bool sameSpot(const Prompt& p, Object* other) {
    Vec3 off = il::value(il::call(transformOf(other), "get_position"), Vec3{}) - p.at;
    return std::hypot(off.x, off.z) < std::max({0.8f, p.size.x / 2, p.size.z / 2});
}

static std::string inFront(const Prompt& p, const Frame& f, Object* other) {
    if (il::alive(other)) return il::text(il::call(other, "get_name"));
    struct { float point[3], normal[3]; uint32_t face; float away, spare[2]; int32_t body, rest[4]; } hit{};
    Object* eye = transformOf(f.camera);
    Vec3 from = il::value(il::call(eye, "get_position"), Vec3{}), way = il::value(il::call(eye, "get_forward"), Vec3{});
    float length = 4;
    Object* manager = il::singleton(il::cls("ScheduleOne.Interaction", "InteractionManager"));
    int mask = manager ? il::value(il::call(manager, "get_InteractionMask"), 0) : 0, triggers = 2;
    if (!il::value(il::callStatic(unity("Physics"), "Raycast", {&from, &way, &hit, &length, &mask, &triggers}, "Vector3,Vector3,RaycastHit,Single,Int32,QueryTriggerInteraction"), false)) return "nothing";
    Object* body = il::callStatic(unity("Object"), "FindObjectFromInstanceID", {&hit.body});
    std::string found = il::alive(body) ? il::text(il::call(body, "get_name")) : "unknown";
    return found == p.name ? "nothing, but something is in the hand" : found;
}

bool Prompt::used(const Frame& f, bool here) {
    Object* manager = il::alive(interact.object) ? il::singleton(il::cls("ScheduleOne.Interaction", "InteractionManager")) : nullptr;
    if (!manager) return false;
    int use = 10;
    bool game = here && il::call(manager, "get_InteractedObject") == interact.object, aimed = here && aimedAt(*this, f);
    bool button = il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "GetButton", {&use}), false);
    Object *seen = il::call(manager, "get_HoveredInteractableObject"), *valid = il::call(manager, "get_HoveredValidInteractableObject");
    bool shown = seen == interact.object, other = il::alive(valid) && valid != interact.object && !sameSpot(*this, valid);
    looked = aimed && !shown ? looked + f.dt : 0;
    if (looked > 0.4f && covered.now(seconds())) logf("nights: %s, in front of it: %s", name.c_str(), inFront(*this, f, seen).c_str());
    aimed &= !other;
    if (aimed && looked > 0.25f) {
        std::lock_guard g(offerLock);
        offer = text, offerTime = 0.15f;
    }
    return press.step(game, aimed, button);
}
void Prompt::refused(const std::string& why) {
    if (refusals.now(seconds())) logf("nights: %s refused, %s", name.c_str(), why.c_str());
}
void Prompt::show(bool on) {
    if (il::alive(root.object)) il::call(root.object, "SetActive", {&on});
}
void Prompt::remove() {
    if (il::alive(root.object)) il::callStatic(unity("Object"), "Destroy", {root.object}, "Object");
    root.set(nullptr), interact.set(nullptr);
    text.clear(), press = {}, looked = 0;
}

void drawPrompt() {
    using namespace ui;
    static int frame = -1;
    static std::string line;
    if (std::exchange(frame, ImGui::GetFrameCount()) == ImGui::GetFrameCount()) return;
    {
        std::lock_guard g(offerLock);
        if ((offerTime -= ImGui::GetIO().DeltaTime) <= 0) return;
        line = offer;
    }
    G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    ui::Slot s = ui::slot("door prompt", ui::Place::Lower, {measure(line.c_str(), 16).x + 62 * G, 40 * G}, 78);
    if (!s) return;
    ImDrawList* d = hudBox(s);
    ImVec2 a{s.at.x + 9 * G, s.at.y + 8 * G};
    d->AddRectFilled(a, {a.x + 24 * G, a.y + 24 * G}, tone(0xFFFFFF), 4 * G);
    ImVec2 m = measure("E", 15);
    d->AddText(semi, em(15), {a.x + 12 * G - m.x / 2, a.y + 12 * G - m.y / 2}, tone(0x1E1E1E), "E");
    d->AddText(semi, em(16), {s.at.x + 45 * G, s.at.y + 20 * G - em(16) / 2}, tone(0xFFFFFF), line.c_str());
    endHudBox();
}

static Object* clipNamed(const std::string& name) {
    for (Object* c : il::array(il::callStatic(unity("Resources"), "FindObjectsOfTypeAll", {il::typeOf(unity("AudioClip"))}, "Type")))
        if (il::alive(c) && il::text(il::call(c, "get_name")) == name) return c;
    return nullptr;
}

static Object* speaker(Object* clip, float loud, float closest, float furthest) {
    Object* manager = il::singleton(il::cls("ScheduleOne.Audio", "AudioManager"));
    int kind = 2;
    bool space = true, loop = true;
    Object* made = manager ? il::call(manager, "CreateAudioSourceController", {&kind, clip, &loud, &space}) : nullptr;
    if (!il::alive(made)) return nullptr;
    il::call(made, "SetLoop", {&loop});
    static auto setNear = (void (*)(Object*, float))il::engine("UnityEngine.AudioSource::set_minDistance");
    static auto setFar = (void (*)(Object*, float))il::engine("UnityEngine.AudioSource::set_maxDistance");
    Object* source = il::get<Object*>(made, "_audioSource", nullptr);
    if (il::alive(source) && setNear && setFar) setNear(source, closest), setFar(source, furthest);
    return made;
}

void Music::play(bool on, const char* name, Vec3 at, float loud, float closest, float furthest) {
    if (on && !searched) {
        searched = true;
        clip.set(clipNamed(name));
        logf("nights: music %s %s", name, clip.object ? "ok" : "not found");
    }
    if (on && il::alive(clip.object) && !il::alive(voice.object)) voice.set(speaker(clip.object, loud, closest, furthest)), playing = false;
    if (!il::alive(voice.object) || on == playing) return;
    playing = on;
    if (on) il::call(transformOf(voice.object), "set_position", {&at});
    il::call(voice.object, on ? "Play" : "Stop");
}
void Music::remove() {
    if (playing && il::alive(voice.object)) il::call(voice.object, "Stop");
    clip.set(nullptr), voice.set(nullptr);
    searched = playing = false;
}

Vec3 feet(const Frame& f) { return il::value(il::call(transformOf(f.player), "get_position"), Vec3{}); }
void placeNow(const Frame& f, Vec3 at) {
    game::teleport(at);
    Vec3 root{at.x, at.y + 1, at.z};
    il::call(transformOf(f.player), "set_position", {&root});
}
bool talking(const Frame& f) { return f.covered || il::value(il::call(f.camera, "get_ActiveUIElementCount"), 1) != 0; }
}
