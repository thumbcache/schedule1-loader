#include "drugs.hpp"
#include "il2cpp.hpp"
#include "weapons.hpp"
#include <algorithm>

namespace drugs {
struct Context { bool on = false, loose = false, making = false; Look look, spare; };
static Context context;
static bool ready;

const Look* pending() { return context.on ? &context.look : nullptr; }
void resetMixing() { context = {}; }

static void aim(const std::string& product, const std::string& mixer) {
    context.on = ready && !product.empty() && !mixer.empty() && allowed();
    context.look = context.on ? mixed(product, mixer) : Look{};
    if (context.on && context.look.family == Family::Plain) context.look = entered(product, mixer);
}

static void aim(Object* operation) {
    Object *product = il::get<Object*>(operation, "ProductID", nullptr), *mixer = il::get<Object*>(operation, "IngredientID", nullptr);
    aim(il::text(product), il::text(mixer));
}

static bool sameEffects(const std::vector<Object*>& a, const std::vector<Object*>& b) {
    return a.size() == b.size() && std::all_of(a.begin(), a.end(), [&](Object* o) { return std::find(b.begin(), b.end(), o) != b.end(); });
}

static Object* known(Object* manager, int type, Object* effects, const Look& want) {
    auto wanted = il::list(effects);
    for (Object* d : il::list(il::get<Object*>(manager, "AllProducts", nullptr))) {
        if (!il::alive(d) || lookOf(idOf(d)).family != want.family || (keepsLook(want.family) && lookOf(idOf(d)).art != want.art) || il::value(il::call(d, "get_DrugType"), -1) != type) continue;
        if (sameEffects(il::list(il::get<Object*>(d, "Properties", nullptr)), wanted)) return d;
    }
    return nullptr;
}

using KnownFn = Object* (*)(Object*, int, Object*, Method*);
static KnownFn originalKnown;
static Object* onKnown(Object* self, int type, Object* effects, Method* m) {
    Object* first = context.on && context.look.family != Family::Plain ? nullptr : originalKnown(self, type, effects, m);
    if (!context.on || (context.look.family == Family::Plain && (!first || lookOf(idOf(first)).family == Family::Plain))) return first;
    Object* found = known(self, type, effects, context.look);
    if (!found && context.spare.family != Family::Plain) found = known(self, type, effects, context.spare);
    return found || !context.loose ? found : originalKnown(self, type, effects, m);
}

using OutputFn = bool (*)(Object*, Object**, Method*);
static OutputFn originalOutput;
static bool onOutput(Object* self, Object** out, Method* m) {
    Context before = context;
    aim(self);
    context.loose = before.loose, context.making = before.making;
    context.spare = context.on && context.making && context.look.family == Family::Plain ? entered(il::text(il::get<Object*>(self, "ProductID", nullptr)), il::text(il::get<Object*>(self, "IngredientID", nullptr)), true) : Look{};
    bool result = originalOutput(self, out, m);
    context = before;
    return result;
}

using StationFn = void (*)(Object*, Method*);
static StationFn originalCreate;
static bool everyoneModded() {
    Object* players = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &players);
    return weapons::contentOpen() || il::list(players).size() < 2;
}
static void onCreate(Object* self, Method* m) {
    Context before = context;
    context.loose = !everyoneModded(), context.making = true;
    originalCreate(self, m);
    context = before;
}

static std::string idFrom(Object* station, const char* getter) {
    Object* definition = station ? il::call(station, getter) : nullptr;
    return definition ? idOf(definition) : "";
}

static StationFn originalPreview;
static void onPreview(Object* self, Method* m) {
    Object* station = il::get<Object*>(self, "<Station>k__BackingField", nullptr);
    if (il::alive(station)) aim(idFrom(station, "GetProduct"), idFrom(station, "GetMixer"));
    originalPreview(self, m);
    context = {};
}

static StationFn originalUnknown;
static void onUnknown(Object* self, Method* m) {
    Object* station = il::get<Object*>(self, "<Station>k__BackingField", nullptr);
    Object* operation = il::alive(station) ? il::get<Object*>(station, "<CurrentMixOperation>k__BackingField", nullptr) : nullptr;
    if (operation) aim(operation);
    originalUnknown(self, m);
    context = {};
}

using NameFn = Object* (*)(Object*, Object*, Object*, Object*, Method*);
static NameFn originalName;
static Object* onName(Object* self, Object* product, Object* mixer, Object* name, Method* m) {
    aim(il::text(product), il::text(mixer));
    Object* id = originalName(self, product, mixer, name, m);
    if (context.on && context.look.family != Family::Plain) logf("drugs: new mix %s", il::text(id).c_str());
    context = {};
    return id;
}

using IdFn = Object* (*)(Object*, Method*);
static IdFn originalId;
static Object* onId(Object* name, Method* m) {
    Object* id = originalId(name, m);
    if (!context.on || context.look.family == Family::Plain) return id;
    std::string base = prefixOf(context.look) + il::text(id), free = base;
    for (int n = 2; n < 100 && weapons::findDefinition(free); n++) free = base + std::to_string(n);
    return il::str(free);
}

using UniqueFn = Object* (*)(Object*, Object*, int, Method*);
static UniqueFn originalUnique;
static Object* onUnique(Object* self, Object* effects, int type, Method* m) {
    if (!context.on || context.look.family == Family::Plain) return originalUnique(self, effects, type, m);
    bool vial = context.look.family == Family::Vial;
    const Look look{context.look.family, std::max(context.look.art, 0)};
    const Art& a = variant(look);
    for (const char* name : {vial ? "Liquid Acid" : a.first, vial ? "Clear Drops" : a.second})
        if (Object* s = il::str(name); !il::value(il::call(self, "IsProductNameTaken", {s}), true)) return s;
    return originalUnique(self, effects, type, m);
}

template <class F> static bool hook(Class* c, const char* name, int count, F replacement, F& original) {
    Method* m = c ? il::method(c, name, count) : nullptr;
    bool ok = m && il::detour(il::code(m), (void*)replacement, (void**)&original);
    if (!ok) logf("drugs: hook %s failed", name);
    return ok;
}

static bool hookSafety(Class* station) {
    Method* m = il::method(station, "RpcLogic___TryCreateOutputItems_2166136261", 0);
    return m && il::detour(il::code(m), (void*)onCreate, (void**)&originalCreate);
}

void hookMixing() {
    static bool tried;
    if (tried) return;
    tried = true;
    Class* manager = il::cls("ScheduleOne.Product", "ProductManager");
    Class* screen = il::cls("ScheduleOne.UI.Stations", "MixingStationInterface");
    if (!hookSafety(il::cls("ScheduleOne.ObjectScripts", "MixingStation"))) return logf("drugs: mixing hooks failed, new mixes are off");
    int done = hook(manager, "GetKnownProduct", 2, onKnown, originalKnown);
    done += hook(il::cls("ScheduleOne.ObjectScripts", "MixOperation"), "IsOutputKnown", 1, onOutput, originalOutput);
    done += hook(screen, "UpdatePreview", 0, onPreview, originalPreview);
    done += hook(screen, "CheckForUnknownMix", 0, onUnknown, originalUnknown);
    done += hook(manager, "FinishAndNameMix", 3, onName, originalName);
    done += hook(manager, "CreateProductIdFromName", 1, onId, originalId);
    done += hook(manager, "GenerateUniqueName", 2, onUnique, originalUnique);
    ready = done == 7;
    logf("drugs: %d of 7 mixing hooks%s", done, ready ? "" : ", new mixes are off");
}
}
