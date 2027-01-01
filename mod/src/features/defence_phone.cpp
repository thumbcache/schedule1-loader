#include "defence.hpp"
#include "il2cpp.hpp"

namespace defence {
static il::Held talk, poiMade;
static bool failed;
static std::string marked;

static Class* messaging(const char* name) { return il::cls("ScheduleOne.Messaging", name); }
static Class* unity(const char* name) { return il::cls("UnityEngine", name); }

static Object* conversation() {
    struct Card { Object *name, *npc, *icon; bool hide, relation; };
    if (talk.object || failed) return talk.object;
    failed = true;
    Object* app = il::singleton(il::cls("ScheduleOne.UI.Phone.Messages", "MessagesApp"));
    Object* made = app ? il::create(messaging("MSGConversation")) : nullptr;
    if (!made) return nullptr;
    talk.set(made);
    Card card{il::str("Lookout"), il::str("leet_lookout"), il::get<Object*>(app, "BlankAvatarSprite", nullptr), false, false};
    bool ok = false;
    il::call(made, ".ctor", {&card, nullptr, il::str("leet_lookout")}, nullptr, &ok);
    logf("defence: phone contact %s", ok ? "ok" : "failed");
    if (!ok) return talk.set(nullptr), nullptr;
    Object* manager = il::singleton(messaging("MessagingManager"));
    il::call(manager ? il::get<Object*>(manager, "_senderIdConversationMap", nullptr) : nullptr, "Remove", {il::str("leet_lookout")});
    failed = false;
    return made;
}

void text(const std::string& line) {
    Object* chat = conversation();
    Object* made = chat ? il::create(messaging("Message")) : nullptr;
    int other = 1;
    bool last = true, ok = false, notify = true, network = false;
    float delay = 0;
    il::call(made, ".ctor", {il::str(line), &other, &last}, "String", &ok);
    if (ok) il::call(chat, "SendMessage", {made, &delay, &notify, &network});
}

void notice(const std::string& title, const std::string& line) {
    Object* manager = il::singleton(il::cls("ScheduleOne.UI", "NotificationsManager"));
    Object* phone = il::singleton(il::cls("ScheduleOne.UI.Phone.Messages", "MessagesApp"));
    Object* icon = phone ? il::get<Object*>(phone, "AppIcon", nullptr) : nullptr;
    float time = 6;
    bool sound = true;
    il::call(manager, "SendNotification", {il::str(title), il::str(line), icon, &time, &sound});
}

static void removeMark() {
    if (il::alive(poiMade.object)) il::callStatic(unity("Object"), "Destroy", {poiMade.object}, "Object");
    poiMade.set(nullptr), marked.clear();
}

static Object* poiSource() {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.Property", "Property"), "Properties", &all);
    for (Object* p : il::list(all)) {
        Object* poi = il::alive(p) ? il::get<Object*>(p, "PoI", nullptr) : nullptr;
        if (il::alive(poi)) return poi;
    }
    return nullptr;
}

static bool dressed;
static void dressMark() {
    if (dressed || !il::alive(poiMade.object)) return;
    Object* poi = il::call(poiMade.object, "GetComponent", {il::typeOf(il::cls("ScheduleOne.Map", "POI"))}, "Type");
    Object* ui = il::alive(poi) ? il::call(poi, "get_UI") : nullptr;
    Object* icon = il::alive(ui) ? il::call(poi, "get_IconContainer") : nullptr;
    if (!il::alive(ui)) return;
    dressed = true;
    bool all = true;
    Object* found = il::call(il::alive(icon) ? icon : ui, "GetComponentsInChildren", {il::typeOf(il::cls("UnityEngine.UI", "Image")), &all}, "Type,Boolean");
    auto images = il::array(found);
    float red[4] = {0.867f, 0.286f, 0.286f, 1};
    if (!images.empty() && il::alive(images[0])) il::call(images[0], "set_color", {red});
    logf("defence: map mark has %d pictures", (int)images.size());
}

void mapMark(const Vec3* at, const std::string& name) {
    if (!at) return removeMark();
    if (il::alive(poiMade.object) && marked == name) {
        Vec3 to = *at;
        il::call(il::call(poiMade.object, "get_transform"), "set_position", {&to});
        dressMark();
        return;
    }
    removeMark();
    marked = name;
    Object* source = poiSource();
    Object* copy = source ? il::callStatic(unity("Object"), "Instantiate", {il::call(source, "get_gameObject")}, "Object") : nullptr;
    if (!il::alive(copy)) return logf("defence: the map mark could not be made");
    poiMade.set(copy), dressed = false;
    Vec3 to = *at;
    bool yes = true;
    il::call(il::call(copy, "get_transform"), "set_position", {&to});
    Object* poi = il::call(copy, "GetComponent", {il::typeOf(il::classOf(source))}, "Type");
    if (il::alive(poi)) il::setRef(poi, "DefaultMainText", il::str(name)), il::write(poi, "AutoUpdatePosition", true), il::call(poi, "SetMainText", {il::str(name)});
    il::call(copy, "SetActive", {&yes});
    logf("defence: map mark %s", il::alive(poi) ? "ok" : "failed");
}

void phoneLeave() {
    poiMade.set(nullptr), marked.clear();
    talk.set(nullptr);
    failed = false;
}
}
