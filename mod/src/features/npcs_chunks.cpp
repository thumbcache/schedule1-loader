#include "npcs_internal.hpp"
#include <map>

namespace npcs {
static constexpr float side = 60, nearby = 45, distant = 85;
struct Loss { Vec3 at; float until; };
static std::vector<Loss> losses;
static std::map<void*, float> fallen;

Chunk chunkOf(Vec3 at) { return {(int)std::floor(at.x / side), (int)std::floor(at.z / side)}; }

void lose(Vec3 at, int minutes) {
    if (minutes > 0) losses.push_back({at, now + minutes * 60.f});
}

int missing(const std::vector<Vec3>& around) {
    std::erase_if(losses, [](const Loss& l) { return now >= l.until; });
    int count = 0;
    for (auto& l : losses) count += std::any_of(around.begin(), around.end(), [&](Vec3 p) { return flat(p, l.at) < 130; });
    return count;
}

std::map<Chunk, int> crowds() {
    std::map<Chunk, int> out;
    for (auto& p : everybody())
        if (!p->dropped) out[chunkOf(placeOf(p->id))]++;
    for (auto& l : losses) out[chunkOf(l.at)]++;
    return out;
}

static void cull(Person& p, int mode) {
    if (mode == p.culled) return;
    p.culled = mode;
    Object* avatar = part(p, "get_Avatar");
    Object* animation = avatar ? il::get<Object*>(avatar, "Animation", nullptr) : nullptr;
    Object* animator = il::alive(animation) ? il::get<Object*>(animation, "_animator", nullptr) : nullptr;
    if (il::alive(animator)) il::call(animator, "set_cullingMode", {&mode});
}

void fullDetail(Person& p) { cull(p, 0); }

float ease(Person& p) {
    float away = 0;
    nearestPlayer(spot(p.npc.object), &away);
    cull(p, away > nearby ? 1 : 0);
    return away > distant ? 3.f : away > nearby ? 2.f : 1.f;
}

static bool leftAlone(Object* npc) {
    static Class* const kinds[] = {il::cls("ScheduleOne.NPCs", "SpecialCustomer"), il::cls("ScheduleOne.Police", "PoliceOfficer"), il::cls("ScheduleOne.Cartel", "CartelGoon")};
    return std::any_of(std::begin(kinds), std::end(kinds), [&](Class* k) { return k && il::isA(npc, k); });
}

static void comeBack(Object* npc, Object* health, int minutes) {
    void* key = il::nativePtr(npc);
    if (!key) return;
    if (!il::get<bool>(health, "<IsDead>k__BackingField", false) && !il::get<bool>(health, "<IsKnockedOut>k__BackingField", false)) return void(fallen.erase(key));
    float since = fallen.try_emplace(key, now).first->second, away = 0;
    if (now - since < minutes * 60.f || !il::get<bool>(health, "_canRevive", false)) return;
    nearestPlayer(spot(npc), &away);
    if (away < 40) return;
    il::call(health, "Revive");
    fallen.erase(key);
    logf("npcs: %s is back after %d minutes", il::text(il::call(npc, "get_ID")).c_str(), minutes);
}

void townTick(int minutes) {
    static float next;
    if (minutes <= 0 || (now < next && next - now < 6)) return;
    next = now + 5;
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.NPCs", "NPCManager"), "NPCRegistry", &all);
    for (Object* npc : il::list(all)) {
        if (!il::alive(npc) || leftAlone(npc)) continue;
        if (Object* health = il::call(npc, "get_Health"); il::alive(health)) comeBack(npc, health, minutes);
    }
}

void forgetChunks() { losses.clear(), fallen.clear(); }
}
