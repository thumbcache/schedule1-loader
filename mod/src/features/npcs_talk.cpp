#include "npcs_internal.hpp"
#include <utility>

namespace npcs {
struct Offer { Id person; il::Held choice; std::function<void()> picked; };
static std::vector<std::unique_ptr<Offer>> offers;
static il::Held chosen;
struct Extra { il::Held npc, choice; bool picked = false; };
static std::vector<std::unique_ptr<Extra>> extras;
static bool hooked;

using CallbackFn = void (*)(Object*, Object*, Method*);
static CallbackFn originalCallback;

static Object* pickedChoice(Object* controller, const std::string& label) {
    static const std::string prefix = "GENERIC_CHOICE_";
    if (label.rfind(prefix, 0) != 0 || label.size() > prefix.size() + 3) return nullptr;
    auto shown = il::list(il::get<Object*>(controller, "_shownChoices", nullptr));
    size_t index = (size_t)std::atoi(label.c_str() + prefix.size());
    return index < shown.size() ? shown[index] : nullptr;
}

static void onChoice(Object* self, Object* label, Method* m) {
    if (Object* choice = offers.empty() && extras.empty() ? nullptr : pickedChoice(self, il::text(label))) {
        for (auto& o : offers)
            if (o->choice.object == choice) chosen.set(choice);
        for (auto& e : extras)
            if (e->choice.object == choice) e->picked = true;
    }
    originalCallback(self, label, m);
}

static void hook() {
    static bool tried;
    if (tried) return;
    tried = true;
    Method* m = il::method(il::cls("ScheduleOne.Dialogue", "DialogueController"), "ChoiceCallback", 1);
    hooked = m && il::detour(il::code(m), (void*)onChoice, (void**)&originalCallback);
    logf("npcs: talk hook %s", hooked ? "ok" : "failed");
}

static Object* controllerOf(Object* npc) {
    bool hidden = true;
    Object* found = il::call(npc, "GetComponentInChildren", {il::typeOf(il::cls("ScheduleOne.Dialogue", "DialogueController")), &hidden}, "Type");
    return il::alive(found) ? found : nullptr;
}

static void forgetOffers(Id person) {
    std::erase_if(offers, [&](auto& o) {
        if (person && o->person != person) return false;
        o->choice.set(nullptr);
        return true;
    });
}

void forgetTalk() { forgetOffers(0), chosen.set(nullptr); }

static bool line(il::Held& made, Object* controller, const std::string& text, int priority) {
    made.set(il::create(il::nested(il::cls("ScheduleOne.Dialogue", "DialogueController"), "DialogueChoice")));
    if (!made.object) return false;
    il::call(made.object, ".ctor");
    il::write(made.object, "Enabled", true);
    il::call(made.object, "set_ChoiceText", {il::str(text)});
    il::call(controller, "AddDialogueChoice", {made.object, &priority});
    return true;
}

static void offer(Person& p, Object* controller, const Choice& choice, int priority) {
    auto o = std::make_unique<Offer>();
    o->person = p.id, o->picked = choice.picked;
    if (line(o->choice, controller, choice.text, priority)) offers.push_back(std::move(o));
}

bool addChoice(Object* npc, const std::string& text) {
    hook();
    Object* controller = hooked && il::alive(npc) ? controllerOf(npc) : nullptr;
    auto e = std::make_unique<Extra>();
    if (!controller || !line(e->choice, controller, text, 1)) return false;
    e->npc.set(npc);
    extras.push_back(std::move(e));
    return true;
}

bool choicePicked(Object* npc) {
    for (auto& e : extras)
        if (e->npc.object == npc && std::exchange(e->picked, false)) return true;
    return false;
}

void dropChoices() {
    for (auto& e : extras) e->npc.set(nullptr), e->choice.set(nullptr);
    extras.clear();
}

static void greet(Object* controller, const std::string& line) {
    Class* type = il::nested(il::cls("ScheduleOne.Dialogue", "DialogueController"), "GreetingOverride");
    il::Held greeting;
    greeting.set(il::create(type));
    if (!greeting.object) return;
    il::call(greeting.object, ".ctor");
    il::call(greeting.object, "set_Greeting", {il::str(line)});
    il::write(greeting.object, "ShouldShow", true);
    il::call(controller, "AddGreetingOverride", {greeting.object});
    greeting.set(nullptr);
}

void speak(Person& p) {
    if (p.speech.sent || now - p.born < 0.6f) return;
    p.speech.sent = true;
    hook();
    Object* controller = controllerOf(p.npc.object);
    if (!controller) return;
    forgetOffers(p.id);
    il::call(il::get<Object*>(controller, "Choices", nullptr), "Clear");
    il::call(il::get<Object*>(controller, "GreetingOverrides", nullptr), "Clear");
    if (!p.speech.set) return;
    greet(controller, p.speech.line);
    int priority = 100;
    if (hooked)
        for (auto& c : p.speech.choices) offer(p, controller, c, priority--);
}

static void talkOn(Id id) {
    Person* p = find(id);
    if (!p || !p->ready || p->over || p->speech.sent || !p->speech.set) return;
    p->born = std::min(p->born, now - 1);
    speak(*p);
    bool exit = true;
    if (Object* controller = controllerOf(p->npc.object)) il::call(controller, "StartGenericDialogue", {&exit});
}

void answerChoices() {
    if (!chosen.object) return;
    Id person = 0;
    std::function<void()> picked;
    for (auto& o : offers)
        if (o->choice.object == chosen.object) person = o->person, picked = o->picked;
    chosen.set(nullptr);
    if (picked) picked();
    if (person) talkOn(person);
}

bool talk(Id id, const std::string& line, const std::vector<Choice>& choices) {
    Person* p = find(id);
    if (!p || p->over) return false;
    p->speech = {line, choices, true, false};
    return true;
}
void silence(Id id) {
    if (Person* p = find(id)) p->speech = {{}, {}, false, false};
}
bool say(Id id, const std::string& line, float seconds) {
    Person* p = find(id);
    Object* handler = p && p->ready && !p->over ? il::call(p->npc.object, "get_DialogueHandler") : nullptr;
    if (!il::alive(handler)) return false;
    il::call(handler, "ShowRawWorldspaceText", {il::str(line), &seconds});
    return true;
}
}
