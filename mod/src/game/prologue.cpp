#include "prologue.hpp"
#include "gangs.hpp"
#include "il2cpp.hpp"
#include "party.hpp"
#include "party_core.hpp"
#include "wire.hpp"
#include "common.hpp"
#include <map>
#include <utility>

namespace prologue {
static auto& wire = *new Wire("prologue");
static auto& seen = *new std::map<uint64_t, std::string>;
static auto& told = *new std::string;
static auto& finisher = *new std::string;
static bool grouped, leads, ended;
static int beat;
using EndFn = void (*)(Object*, bool, Method*);
static EndFn originalEnd;

static bool inside() { return il::value(il::callStatic(il::cls("ScheduleOne.DevUtilities", "GameManager"), "get_IS_TUTORIAL"), false); }
static Object* loader() { return il::singleton(il::cls("ScheduleOne.Persistence", "LoadManager")); }
static bool flag(Object* o, const char* getter) { return o && il::value(il::call(o, getter), false); }

static void onEnd(Object* self, bool natural, Method* m) {
    if (grouped && !leads && natural && inside()) wire.ask("done"), party::log("prologue: finished here, the host goes on with everyone");
    originalEnd(self, natural, m);
}

void hook() {
    Method* m = il::method(il::cls("ScheduleOne.DevUtilities", "GameManager"), "EndTutorial", 1);
    bool ok = m && il::detour(il::code(m), (void*)onEnd, (void**)&originalEnd);
    logf("prologue: end hook %s", ok ? "ok" : "failed");
}

static std::string step() {
    Object* quests = nullptr;
    il::getStatic(il::cls("ScheduleOne.Quests", "Quest"), "ActiveQuests", &quests);
    for (Object* quest : il::alive(quests) || quests ? il::list(quests) : std::vector<Object*>{}) {
        Object* entry = il::alive(quest) ? il::call(quest, "GetFirstActiveEntry") : nullptr;
        if (std::string text = il::alive(entry) ? party::plainStep(il::text(il::call(entry, "get_DisplayTitle"))) : ""; !text.empty()) return text;
    }
    return "";
}

static void tell(const std::string& title, const std::string& line) {
    gangs::News n;
    n.title = title, n.line = line;
    gangs::notify(n);
}

void tick(bool inLobby, bool hosting, Name name) {
    grouped = inLobby, leads = hosting;
    if (!inLobby) return wire.clear(), seen.clear(), told.clear(), finisher.clear(), void(ended = false);
    if (++beat % 5) return;
    bool here = inside(), ready = flag(loader(), "get_IsGameLoaded") && !flag(loader(), "get_IsLoading");
    for (auto& [who, line] : wire.asked()) {
        std::string friendName = name(who).empty() ? "Your friend" : name(who);
        if (line == "done" && hosting) finisher = friendName;
        else if (std::string at = party::stepOf(line); !at.empty() && std::exchange(seen[who], at) != at && here && ready) tell(friendName, at);
    }
    if (!here) {
        if (ready) finisher.clear(), seen.clear();
        return told.clear(), void(ended = false);
    }
    if (!ready) return;
    if (std::string now = step(); !now.empty() && std::exchange(told, now) != now) wire.ask("at " + now);
    if (!hosting || finisher.empty() || ended) return;
    Object* game = il::singleton(il::cls("ScheduleOne.DevUtilities", "GameManager"));
    if (!game) return;
    ended = true;
    bool natural = false;
    party::log("prologue: a friend has finished it, the world starts for everyone");
    tell(finisher, "finished the prologue. Everyone goes on together.");
    il::call(game, "EndTutorial", {&natural}, "Boolean");
    finisher.clear();
}
}
