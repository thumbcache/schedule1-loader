#include "il2cpp.hpp"
#include "jobs.hpp"
#include <utility>

namespace jobs {
struct Line { il::Held talk; int offer = 0; bool failed = false; };
struct Card { Object *name, *npc, *icon; bool hide, relation; };
static Line lines[kinds];
static int asked[kinds], told[kinds];
static std::vector<std::string> picked;

static Class* messaging(const char* name) { return il::cls("ScheduleOne.Messaging", name); }

using ChosenFn = void (*)(Object*, Object*, bool, Method*);
static ChosenFn originalChosen;

static void onChosen(Object* self, Object* response, bool network, Method* m) {
    for (auto& line : lines) {
        if (!self || self != line.talk.object) continue;
        std::string label = il::text(il::get<Object*>(response, "_label", nullptr));
        if (line.offer) picked.push_back(label + " " + std::to_string(line.offer));
        line.offer = 0;
        return originalChosen(self, response, false, m);
    }
    originalChosen(self, response, network, m);
}

static bool hooked() {
    static bool tried, ok;
    if (tried) return ok;
    tried = true;
    ok = il::detour(il::code(il::method(messaging("MSGConversation"), "ResponseChosen", 2)), (void*)onChosen, (void**)&originalChosen);
    logf("jobs: phone replies %s", ok ? "ok" : "failed, use the jobs list");
    return ok;
}

static void keepLocal(const std::string& id) {
    Object* manager = il::singleton(messaging("MessagingManager"));
    Object* known = manager ? il::get<Object*>(manager, "_senderIdConversationMap", nullptr) : nullptr;
    il::call(known, "Remove", {il::str(id)});
}

static Object* talkWith(int k) {
    Line& line = lines[k];
    if (line.talk.object || line.failed) return line.talk.object;
    line.failed = true;
    Object* app = il::singleton(il::cls("ScheduleOne.UI.Phone.Messages", "MessagesApp"));
    Object* talk = app ? il::create(messaging("MSGConversation")) : nullptr;
    if (!talk) return nullptr;
    line.talk.set(talk);
    std::string id = "leet_job_" + std::to_string(k);
    Card card{il::str(contacts[k].name), il::str(id), il::get<Object*>(app, "BlankAvatarSprite", nullptr), false, false};
    bool ok = false;
    il::call(talk, ".ctor", {&card, nullptr, il::str(id)}, nullptr, &ok);
    logf("jobs: phone contact %d %s", k, ok ? "ok" : "failed");
    if (!ok) return line.talk.set(nullptr), nullptr;
    keepLocal(id);
    line.failed = false;
    return talk;
}

static Object* message(const std::string& text) {
    Object* made = il::create(messaging("Message"));
    int other = 1;
    bool last = true, ok = false;
    il::call(made, ".ctor", {il::str(text), &other, &last}, "String", &ok);
    return ok ? made : nullptr;
}

void tell(Kind kind, const std::string& text) {
    Object* talk = talkWith((int)kind);
    Object* made = talk ? message(text) : nullptr;
    float delay = 0;
    bool notify = true, network = false;
    if (made) il::call(talk, "SendMessage", {made, &delay, &notify, &network});
}

static void addReply(Object* all, const char* label, const char* text) {
    Object* reply = il::create(messaging("Response"));
    Object* words = message(text);
    if (!reply || !words) return;
    il::call(reply, ".ctor");
    il::setRef(reply, "_label", il::str(label));
    il::setRef(reply, "_text", il::get<Object*>(words, "_resolvableText", nullptr));
    il::call(all, "Add", {reply});
}

static void askFor(const Offer& o) {
    Object* talk = talkWith((int)o.kind);
    if (!talk) return;
    if (std::exchange(told[(int)o.kind], o.id) != o.id) tell(o.kind, offerText(o));
    if (!hooked()) return;
    Object* all = il::create(il::classOf(il::get<Object*>(talk, "currentResponses", nullptr)));
    if (!all) return;
    il::call(all, ".ctor");
    addReply(all, "take", "I will do it");
    addReply(all, "skip", "Not this time");
    float delay = 0;
    bool network = false;
    il::call(talk, "ShowResponses", {all, &delay, &network});
}

void showOffers(const Board& b) {
    for (int k = 0; k < kinds; k++) {
        Line& line = lines[k];
        const Offer* now = nullptr;
        for (auto& o : b.offers)
            if ((int)o.kind == k && !b.active()) now = &o;
        int id = now ? now->id : 0;
        if (id == asked[k]) continue;
        bool network = false;
        if (line.offer && line.talk.object) il::call(line.talk.object, "ClearResponses", {&network});
        line.offer = asked[k] = id;
        if (now) askFor(*now);
    }
}

bool answered(std::string& out) {
    if (picked.empty()) return false;
    out = picked.front();
    picked.erase(picked.begin());
    return true;
}

void clearPhone() {
    for (int k = 0; k < kinds; k++) lines[k].talk.set(nullptr), lines[k] = {}, asked[k] = told[k] = 0;
    picked.clear();
}
}
