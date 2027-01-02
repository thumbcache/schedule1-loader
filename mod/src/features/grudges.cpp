#include "grudges.hpp"
#include "fights_vault.hpp"
#include "grudges_core.hpp"
#include "il2cpp.hpp"
#include "module.hpp"
#include "npcs.hpp"
#include "police.hpp"
#include "raid_road.hpp"
#include "style.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <utility>

namespace grudges {
struct Met {
    il::Held npc;
    std::string id;
    float reacted = -1e9f, aimed = -1, next = 0;
    bool offered = false;
};
static auto& met = *new std::vector<std::unique_ptr<Met>>;
static auto& book = *new Book;
static auto& crimes = *new std::vector<Vec3>;
static auto& hits = *new std::vector<std::pair<Object*, bool>>;
static nights::Vault vault{L"leet-grudges.ini", "grudges"};
static std::atomic<bool> on{true}, dirty{false};
static bool inWorld, hosting;
static Object* mine;
static float clockNow;

static std::filesystem::path optionFile() { return std::filesystem::path(gameDir()) / L"leet-grudges-options.ini"; }
static void load() {
    std::ifstream f(optionFile());
    for (std::string line; std::getline(f, line);)
        if (line == "on=0") on = false;
}

static float dice() {
    static std::mt19937 rng(std::random_device{}());
    return float(rng() >> 8) / 16777216.f;
}
static bool yes(Object* o, const char* name) { return il::value(il::call(o, name), false); }
static Object* part(Object* o, const char* getter) {
    Object* p = il::alive(o) ? il::call(o, getter) : nullptr;
    return il::alive(p) ? p : nullptr;
}
static int dayNow() { return il::value(il::call(il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager")), "get_ElapsedDays"), 0); }

static bool townsperson(Object* npc) {
    static Class* const not_[] = {il::cls("ScheduleOne.Police", "PoliceOfficer"), il::cls("ScheduleOne.Economy", "Dealer"), il::cls("ScheduleOne.Economy", "Supplier"), il::cls("ScheduleOne.Employees", "Employee"), il::cls("ScheduleOne.Cartel", "CartelGoon")};
    if (!il::alive(npc) || npcs::kindOf(npc) != npcs::Kind::Game) return false;
    return std::none_of(std::begin(not_), std::end(not_), [&](Class* c) { return c && il::isA(npc, c); });
}
static std::string idOf(Object* npc) { return il::text(il::call(npc, "get_ID")); }

static Met* meet(Object* npc) {
    for (auto& m : met)
        if (m->npc.object == npc) return m.get();
    if (!townsperson(npc)) return nullptr;
    std::string id = idOf(npc);
    if (id.empty()) return nullptr;
    auto m = std::make_unique<Met>();
    m->npc.set(npc), m->id = id;
    met.push_back(std::move(m));
    return met.back().get();
}

static void remember(Object* npc, Deed what) {
    Met* m = meet(npc);
    if (!m) return;
    wrong(book, m->id, what, dayNow());
    m->reacted = clockNow;
    logf("grudges: %s will remember, %d, anger %.0f", m->id.c_str(), (int)what, book.people[m->id].anger);
}

using HurtFn = void (*)(Object*, Object*, Method*);
static HurtFn originalHurt;
static void onHurt(Object* self, Object* player, Method* m) {
    if (inWorld && on && player && player == mine && hits.size() < 16)
        if (Object* npc = il::get<Object*>(self, "_npc", nullptr)) hits.push_back({npc, false});
    originalHurt(self, player, m);
}
static void hook() {
    static bool tried;
    if (std::exchange(tried, true)) return;
    Method* m = il::method(il::cls("ScheduleOne.NPCs", "NPCHealth"), "NotifyAttackedByPlayer", 1);
    logf("grudges: hook %s", m && il::detour(il::code(m), (void*)onHurt, (void**)&originalHurt) ? "ok" : "failed");
}

void seen(const crime::Report& what) {
    if (!inWorld || !on || crimes.size() >= 8 || what.kind == crime::Kind::GangFight || what.kind == crime::Kind::Raid) return;
    if (what.who && std::to_string(what.who) != crime::codeOf(mine)) return;
    crimes.push_back(what.at);
}

static std::vector<Object*> people() {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.NPCs", "NPCManager"), "NPCRegistry", &all);
    return il::list(all);
}

static void witnesses(const std::vector<Object*>& all) {
    for (Vec3 at : std::exchange(crimes, {})) {
        std::vector<std::pair<float, Object*>> around;
        for (Object* n : all)
            if (il::alive(n) && yes(n, "get_IsConscious") && !yes(n, "get_isInBuilding"))
                if (float d = road::flat(road::spotOf(n), at); d < 16 && townsperson(n)) around.push_back({d, n});
        std::sort(around.begin(), around.end());
        for (size_t i = 0; i < around.size() && i < 5; i++) remember(around[i].second, i == 0 && around[0].first < 6 ? Deed::Robbed : Deed::Saw);
    }
}

static void wounds() {
    static auto& last = *new std::map<std::string, float>;
    for (auto& [npc, unused] : std::exchange(hits, {})) {
        if (!il::alive(npc)) continue;
        Met* m = meet(npc);
        if (!m) continue;
        bool down = !yes(npc, "get_IsConscious");
        float& before = last.try_emplace(m->id, -99.f).first->second;
        if (!down && clockNow - before < 20) continue;
        before = clockNow;
        remember(npc, down ? Deed::Downed : Deed::Hurt);
    }
}

static bool call(Object* npc, const char* behaviour, const char* start, bool enable) {
    Object *all = part(npc, "get_Behaviour"), *one = all ? il::get<Object*>(all, behaviour, nullptr) : nullptr;
    bool ok = false;
    if (!il::alive(one)) return false;
    il::call(one, start, {il::call(mine, "get_NetworkObject")}, nullptr, &ok);
    if (ok && enable) il::call(one, "Enable_Server", {}, nullptr, &ok);
    return ok;
}

static bool phone(Object* npc) {
    Object* actions = part(npc, "get_Actions");
    Object* why = il::create(il::cls("ScheduleOne.Law", "Assault"));
    if (!actions || !why) return false;
    il::Held kept;
    kept.set(why);
    bool ok = false;
    il::call(why, ".ctor"), il::call(actions, "SetCallPoliceBehaviourCrime", {why});
    il::call(actions, "CallPolice_Networked", {il::call(mine, "get_NetworkObject")}, nullptr, &ok);
    kept.set(nullptr);
    return ok;
}

static bool busy(Object* npc) {
    Object* all = part(npc, "get_Behaviour");
    if (!all) return true;
    for (const char* name : {"CombatBehaviour", "FleeBehaviour", "CoweringBehaviour", "CallPoliceBehaviour", "RagdollBehaviour", "UnconsciousBehaviour", "DeadBehaviour", "GenericDialogueBehaviour"}) {
        Object* one = il::get<Object*>(all, name, nullptr);
        if (il::alive(one) && il::get<bool>(one, "<Enabled>k__BackingField", false)) return true;
    }
    return false;
}

static void react(Met& m, const Memory& memory) {
    Object* npc = m.npc.object;
    Person p;
    p.brave = il::value(il::call(npc, "get_Aggression"), 0.f);
    Mood mood = moodOf(memory, p, crime::stars() > 0, dice());
    if (mood == Mood::None) return;
    m.reacted = clockNow;
    float time = 4;
    if (Object* talk = part(npc, "get_DialogueHandler")) il::call(talk, "ShowRawWorldspaceText", {il::str(lineFor(mood, memory.worst, int(dice() * 3))), &time}, "String,Single");
    bool ok = true;
    if (mood == Mood::Wary)
        if (Object* actions = part(npc, "get_Actions")) il::call(actions, "FacePlayer", {mine});
    if (mood == Mood::Scared) ok = call(npc, "FleeBehaviour", "SetEntityToFlee", true);
    if (mood == Mood::Fight) ok = call(npc, "CombatBehaviour", "SetTargetAndEnable_Server", false);
    if (mood == Mood::Police) ok = phone(npc);
    logf("grudges: %s, mood %d, %s", m.id.c_str(), (int)mood, ok ? "ok" : "failed");
}

static void aimed(Met& m) {
    Object* answers = part(m.npc.object, "get_Responses");
    if (!answers) return;
    float when = il::get<float>(answers, "_timeOnLastAimedAt", 0);
    if (m.aimed >= 0 && when > m.aimed + 0.01f && clockNow - m.next > 0) m.next = clockNow + 30, remember(m.npc.object, Deed::Aimed);
    m.aimed = when;
}

static void apologies() {
    for (auto& m : met) {
        if (!il::alive(m->npc.object)) continue;
        auto it = book.people.find(m->id);
        bool owes = it != book.people.end() && it->second.anger >= noticeable;
        if (owes && !m->offered) m->offered = npcs::addChoice(m->npc.object, "About last time. Take this and we are even.");
        if (!m->offered || !npcs::choicePicked(m->npc.object)) continue;
        float time = 4;
        std::string answer = "It is fine. I had forgotten about it.";
        if (owes) {
            int price = priceOf(it->second);
            Object* money = il::singleton(il::cls("ScheduleOne.Money", "MoneyManager"));
            if (il::value(il::call(money, "get_cashBalance"), 0.f) < price) answer = "You do not even have $" + std::to_string(price) + ".";
            else game::addCash((float)-price), sorry(book, m->id), answer = "$" + std::to_string(price) + ". Fine. We are even, for now.";
        }
        if (Object* talk = part(m->npc.object, "get_DialogueHandler")) il::call(talk, "ShowRawWorldspaceText", {il::str(answer), &time}, "String,Single");
    }
}

static void tick(const Frame& f) {
    static float wait, slow;
    if (dirty.exchange(false)) std::ofstream(optionFile()) << "on=" << on << '\n';
    if (!inWorld || !il::alive(f.player) || f.paused || f.dt <= 0) return;
    hook();
    mine = f.player, clockNow += f.dt;
    if (!on) return void((hits.clear(), crimes.clear()));
    if ((wait += f.dt) < 0.4f) return;
    slow += wait, wait = 0;
    pass(book, dayNow());
    if (!hits.empty()) wounds();
    apologies();
    if (slow < 0.8f && crimes.empty()) return;
    slow = 0;
    std::erase_if(met, [](auto& m) {
        if (il::alive(m->npc.object)) return false;
        m->npc.set(nullptr);
        return true;
    });
    auto all = people();
    if (!crimes.empty()) witnesses(all);
    Vec3 me = road::spotOf(f.player);
    bool quiet = crime::suspects().empty() || yes(f.player, "get_IsArrested");
    for (Object* n : all) {
        if (!il::alive(n) || road::flat(road::spotOf(n), me) > 22) continue;
        Met* m = meet(n);
        if (!m) continue;
        aimed(*m);
        auto it = book.people.find(m->id);
        if (quiet || it == book.people.end() || it->second.anger < noticeable || clockNow - m->reacted < 90) continue;
        if (road::flat(road::spotOf(n), me) > 9 || !yes(n, "get_IsConscious") || yes(n, "get_isInBuilding") || busy(n) || !crime::sees(n, me)) continue;
        react(*m, it->second);
    }
}

static void enter(const Frame& f) {
    hosting = f.host, inWorld = true, clockNow = 0;
    if (!hosting || !vault.loaded) book = {};
}
static void leave() {
    inWorld = false, mine = nullptr;
    for (auto& m : met) m->npc.set(nullptr);
    met.clear(), hits.clear(), crimes.clear(), book = {}, vault.close();
}

void worldOpened(const std::string& key, unsigned long long worldTime) {
    book = {};
    vault.open(key, worldTime, [](const std::string& text) { return unpack(text, book); });
    logf("grudges: %d people remember you", (int)book.people.size());
}
void beforeSave(const std::string& key, unsigned long long stamp, unsigned long long worldTime) { vault.before(key, stamp, worldTime, pack(book)); }
void afterSave(const std::string& key, unsigned long long worldTime) { vault.after(key, worldTime); }

static void settings() {
    bool now = on;
    if (ui::gameTick("People remember what you did to them", now)) on = now, dirty = true;
    ui::hintText("Robbed, hurt or threatened people recognise you: some keep away, some call the police, some hit back. They forget after some days, or you pay them when you talk.");
}
}

extern const Module grudgesModule;
const Module grudgesModule{.name = "People remember", .load = grudges::load, .enter = grudges::enter, .tick = grudges::tick, .leave = grudges::leave, .settings = grudges::settings};
