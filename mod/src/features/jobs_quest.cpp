#include "il2cpp.hpp"
#include "jobs.hpp"

namespace jobs {
enum { Inactive, Active, Completed };
struct Step { il::Held entry; int state = Inactive; std::string text; Point at; };
struct Shown {
    il::Held holder, quest;
    std::vector<Step> steps;
    std::string title;
    int id = 0;
};
struct Old { il::Held holder; DWORD since; };
static Shown shown;
static std::vector<Old> old;
static int failed;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }

static Object* emptyObject(const char* name, Object* parent) {
    Object* made = il::create(unity("GameObject"));
    if (made) il::call(made, ".ctor", {il::str(name)}, "String");
    if (!il::alive(made)) return nullptr;
    bool no = false;
    il::call(made, "SetActive", {&no});
    if (parent) il::call(transformOf(made), "SetParent", {parent, &no}, "Transform,Boolean");
    return made;
}

static void destroy(Object* o) {
    if (il::alive(o)) il::callStatic(unity("Object"), "Destroy", {o}, "Object");
}

static bool freshText(Object* owner) {
    Object* text = il::create(il::cls("ScheduleOne.Localization", "SmartLocalizedString"));
    if (!text) return false;
    il::call(text, ".ctor");
    return il::setRef(owner, "_localizedTitle", text);
}

static void setText(Object* owner, const char* field, const std::string& value) {
    Object* text = il::get<Object*>(owner, field, nullptr);
    if (!text) return;
    il::setRef(text, "_stringSource", nullptr);
    il::setRef(text, "_output", il::str(value));
    il::write(text, "_outputInitialized", true);
}

static bool copyLook(Object* quest, Object* donor) {
    for (const char* field : {"onQuestBegin", "onQuestEnd", "onActiveState", "onTrackChange", "onComplete", "onInitialComplete", "IconPrefab", "PoIPrefab", "Entries"}) {
        Object* value = il::get<Object*>(donor, field, nullptr);
        if (!value || !il::setRef(quest, field, value)) return logf("jobs: quest part missing: %s", field), false;
    }
    il::write(quest, "TrackOnBegin", true);
    il::write(quest, "AutoStartFirstEntry", true);
    il::write(quest, "PlayQuestCompleteSound", true);
    il::write(quest, "AutoCompleteOnAllEntriesComplete", false);
    il::write(quest, "autoInitialize", false);
    il::write(quest, "CompletionXP", 0);
    il::write(quest, "ExpiryVisibility", il::get<int>(donor, "ExpiryVisibility", 0));
    return true;
}

static Object* component(Object* object, const char* type) {
    bool hidden = true;
    Object* found = il::call(object, "GetComponentInChildren", {il::typeOf(il::cls("ScheduleOne.Quests", type)), &hidden}, "Type,Boolean");
    return il::alive(found) ? found : nullptr;
}

static Object* takeEntry(Object* donor, Object* holder) {
    Object* entry = component(donor, "QuestEntry");
    if (!entry || !freshText(entry)) return nullptr;
    bool no = false;
    il::call(transformOf(entry), "SetParent", {transformOf(holder), &no}, "Transform,Boolean");
    il::setRef(entry, "PoILocation", transformOf(entry));
    il::write(entry, "AutoComplete", false);
    il::write(entry, "CompleteParentQuest", false);
    il::write(entry, "AutoCreatePoI", true);
    return entry;
}

static bool fill(const Job& job, Object* source, Object* shelf) {
    Object* holder = shown.holder.object;
    Object* quest = il::call(holder, "AddComponent", {il::typeOf(il::cls("ScheduleOne.Quests", "Quest"))}, "Type");
    if (!il::alive(quest) || !freshText(quest)) return false;
    shown.quest.set(quest);
    Object* description = il::create(il::cls("ScheduleOne.Localization", "SmartLocalizedString"));
    il::call(description, ".ctor");
    il::setRef(quest, "_localizedDescription", description);
    setText(quest, "_localizedDescription", offerText(job));
    Object* entries = nullptr;
    shown.steps.resize(stagesOf(job.kind));
    for (auto& step : shown.steps) {
        Object* donor = il::callStatic(unity("Object"), "Instantiate", {source, transformOf(shelf)}, "Object,Transform");
        if (!il::alive(donor)) return false;
        if (!entries) {
            if (!copyLook(quest, component(donor, "Quest"))) return false;
            entries = il::get<Object*>(quest, "Entries", nullptr);
            il::call(entries, "Clear");
        }
        step.entry.set(takeEntry(donor, holder));
        if (!step.entry.object) return false;
        il::call(entries, "Add", {step.entry.object});
    }
    return true;
}

static std::string titleOf(const Job& j) {
    bool timed = (j.kind == Kind::Delivery && j.stage == Deliver) || j.kind == Kind::Repo || (j.kind == Kind::Hunt && j.stage == CatchThem) || (j.kind == Kind::Race && j.stage == Running);
    return kindNames[(int)j.kind] + (timed ? " (" + clock(j.left) + ")" : std::string());
}

static void refresh(const Job& job, bool first) {
    Object* quest = shown.quest.object;
    bool changed = false, no = false;
    for (int i = 0; i < (int)shown.steps.size(); i++) {
        Step& s = shown.steps[i];
        std::string text = entryText(job, i);
        Job there = job;
        there.stage = i;
        Point at = goal(there);
        if (first || flat(at, s.at) > 0.1f) {
            Vec3 to{at.x, at.y + 1, at.z};
            il::call(s.entry.object, "SetPoILocation", {&to});
            s.at = at;
        }
        if (text != s.text) {
            setText(s.entry.object, "_localizedTitle", s.text = text);
            if (!first) il::call(s.entry.object, "UpdateEntryUI");
            changed = true;
        }
        int state = i < job.stage ? Completed : i == job.stage ? Active : Inactive;
        if (!first && state != s.state) il::call(s.entry.object, "SetState", {&state, &no});
        if (!first) s.state = state;
    }
    if (std::string title = titleOf(job); title != shown.title) {
        setText(quest, "_localizedTitle", shown.title = title);
        changed = true;
    }
    if (changed && !first) il::call(quest, "UpdateHUDUI");
}

static bool begin() {
    Object* quest = shown.quest.object;
    bool yes = true, no = false, ok = false;
    il::call(shown.holder.object, "SetActive", {&yes});
    il::call(quest, "InitializeQuest", {il::str("")}, "String", &ok);
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.Quests", "Quest"), "Quests", &all);
    bool hidden = false;
    il::call(all, "Remove", {quest}, nullptr, &hidden);
    if (!hidden) logf("jobs: the quest stays in the game's list, saves are still safe");
    if (ok) il::call(quest, "Begin", {&no}, "Boolean", &ok);
    return ok;
}

static bool build(const Job& job) {
    Object* manager = il::singleton(il::cls("ScheduleOne.Quests", "QuestManager"));
    Object* prefab = manager ? il::get<Object*>(manager, "DeaddropCollectionPrefab", nullptr) : nullptr;
    Object* parent = manager ? il::get<Object*>(manager, "QuestContainer", nullptr) : nullptr;
    if (!il::alive(prefab) || !il::alive(parent)) return false;
    Object* shelf = emptyObject("leet shelf", parent);
    shown.holder.set(emptyObject("leet job", parent));
    bool ok = shelf && shown.holder.object && fill(job, il::call(prefab, "get_gameObject"), shelf);
    if (ok) refresh(job, true), ok = begin();
    if (ok) shown.steps[0].state = Active;
    destroy(shelf);
    return ok;
}

static void sweep(bool all) {
    std::erase_if(old, [&](Old& o) {
        if (!all && GetTickCount() - o.since < 15000) return false;
        destroy(o.holder.object);
        o.holder.set(nullptr);
        return true;
    });
}

static void drop() {
    if (shown.holder.object) {
        old.push_back({{}, GetTickCount()});
        old.back().holder.set(shown.holder.object);
    }
    shown.holder.set(nullptr), shown.quest.set(nullptr);
    for (auto& s : shown.steps) s.entry.set(nullptr);
    shown = {};
}

void showQuest(const Job& job) {
    sweep(false);
    if (job.id == shown.id) {
        if (shown.id && il::alive(shown.quest.object)) refresh(job, false);
        return;
    }
    if (shown.id) endQuest(false);
    if (!job.id || failed >= 3) return;
    bool ok = build(job);
    logf("jobs: quest entry for job %d %s", job.id, ok ? "ok" : "failed");
    if (!ok) failed++, drop(), sweep(true);
    shown.id = job.id;
}

void endQuest(bool won) {
    Object* quest = shown.quest.object;
    bool no = false;
    if (il::alive(quest)) il::call(quest, won ? "Complete" : "Fail", {&no}, "Boolean");
    drop();
}

void clearQuest() {
    drop();
    for (auto& o : old) o.holder.set(nullptr);
    old.clear();
    failed = 0;
}
}
