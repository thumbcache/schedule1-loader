#include "garage.hpp"
#include <map>

namespace garage {
static Object* storageOf(Object* vehicle) {
    Object* storage = il::alive(vehicle) ? il::get<Object*>(vehicle, "Storage", nullptr) : nullptr;
    return il::alive(storage) ? storage : nullptr;
}

static int slotsOf(Object* vehicle) {
    Object* storage = storageOf(vehicle);
    return storage ? (int)il::list(il::get<Object*>(storage, "<ItemSlots>k__BackingField", nullptr)).size() : 0;
}

bool hiddenSlot(Object* vehicle, int slot) { return slotHidden(carOf(vehicle).at(Work::Stash), slotsOf(vehicle), slot); }

using LookFn = bool (*)(Object*, Method*);
static LookFn originalLook;

static Object* openSlots(Object* all, int stash) {
    auto slots = il::list(all);
    Object* made = il::create(il::classOf(all));
    bool ok = false;
    if (made) il::call(made, ".ctor", {}, nullptr, &ok);
    for (int i = 0; ok && i < (int)slots.size(); i++)
        if (!slotHidden(stash, (int)slots.size(), i)) il::call(made, "Add", {slots[i]}, nullptr, &ok);
    return ok ? made : nullptr;
}

static bool onLook(Object* self, Method* m) {
    static constexpr const char* field = "<ItemSlots>k__BackingField";
    Object* vehicle = il::get<Object*>(self, "<CurrentSearchedVehicle>k__BackingField", nullptr);
    int stash = il::alive(vehicle) ? carOf(vehicle).at(Work::Stash) : 0;
    Object* storage = stash ? storageOf(vehicle) : nullptr;
    il::Held all, open;
    all.set(storage ? il::get<Object*>(storage, field, nullptr) : nullptr);
    if (all.object) open.set(openSlots(all.object, stash));
    if (!open.object) return all.set(nullptr), originalLook(self, m);
    il::setRef(storage, field, open.object);
    bool found = originalLook(self, m);
    il::setRef(storage, field, all.object);
    logf("garage: a car with a hidden space was searched, %s", found ? "something was found" : "nothing was found");
    all.set(nullptr), open.set(nullptr);
    return found;
}

void hookSearch() {
    static bool tried;
    if (tried) return;
    tried = true;
    Method* m = il::method(il::cls("ScheduleOne.NPCs.Behaviour", "CheckpointBehaviour"), "DoesVehicleContainIllicitItems", 0);
    logf("garage: search hook %s", il::detour(il::code(m), (void*)onLook, (void**)&originalLook) ? "ok" : "failed");
}

void trunkText(Object* vehicle, const Car& car) {
    Object* storage = storageOf(vehicle);
    int hidden = storage ? hiddenSlots(car.at(Work::Stash), slotsOf(vehicle)) : 0;
    if (!storage) return;
    static const std::string mark = "Hidden from officers: ";
    std::string now = il::text(il::get<Object*>(storage, "StorageEntitySubtitle", nullptr));
    bool ours = now.rfind(mark, 0) == 0;
    std::string want = hidden == 1 ? mark + "the last slot" : mark + "the last " + std::to_string(hidden) + " slots";
    if (hidden ? now == want || (!now.empty() && !ours) : !ours) return;
    il::setRef(storage, "StorageEntitySubtitle", il::str(hidden ? want : ""));
}
}
