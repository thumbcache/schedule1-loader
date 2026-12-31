#include "attach_bench.hpp"
#include "attach_items.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "inventory.hpp"
#include "inventory_slot.hpp"
#include "module.hpp"
#include "servers.hpp"
#include "style.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>

namespace attach::bench {
std::atomic<int> openKey{'H'};
std::atomic<bool> demoOn{false};
static std::atomic<bool> opened{false}, atHand{false};
static std::mutex lock;
static std::shared_ptr<const View> shared = std::make_shared<View>();
static std::optional<Wish> wanted;
static std::string lookId, said;
static bool saidGood = true;
static stage::Pose lookPose;
static int revision;

std::shared_ptr<const View> view() {
    std::lock_guard g(lock);
    return shared;
}
void show(View next) {
    auto fresh = std::make_shared<const View>(std::move(next));
    std::lock_guard g(lock);
    shared = fresh;
}
void order(const Wish& wish) {
    std::lock_guard g(lock);
    wanted = wish;
}
void look(const std::string& id, const stage::Pose& pose) {
    std::lock_guard g(lock);
    lookId = id, lookPose = pose;
}

bool isOpen() { return opened; }
void open() { opened = true; }
void close() { opened = false; }
bool key(int vk) {
    if (vk != openKey || opened || (!atHand && !demoOn)) return false;
    open();
    return true;
}

static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-attach.ini"; }
void load() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);)
        if (line.rfind("key=", 0) == 0 && line.size() == 5 && line[4] >= 'A' && line[4] <= 'Z') openKey = line[4];
}
void save() { std::ofstream(file()) << "key=" << (char)openKey.load() << '\n'; }

static Object* inventoryOf() { return il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerInventory")); }
static Object* money() { return il::singleton(il::cls("ScheduleOne.Money", "MoneyManager")); }
static float cash() { return money() ? il::value(il::call(money(), "get_cashBalance"), 0.f) : 0; }

static std::vector<Object*> slots() {
    Object* inventory = inventoryOf();
    auto all = inventory ? il::list(il::get<Object*>(inventory, "hotbarSlots", nullptr)) : std::vector<Object*>{};
    inv::backpack(all, true);
    return all;
}

static void publish() {
    static std::map<std::string, Numbers> known;
    auto all = slots();
    auto stacks = stacksIn(all);
    View v;
    for (int i = 0; i < (int)stacks.size(); i++) {
        const Stack& s = stacks[i];
        std::string gun = gunOf(s.id);
        if (partOf(s.id)) v.owned[s.id] += s.count;
        if (s.locked || s.count != 1 || !std::any_of(parts().begin(), parts().end(), [&](auto& p) { return fits(gun, p); })) continue;
        Object* def = weapons::findDefinition(gun);
        if (!def) continue;
        weapons::shape(gun);
        if (!known.count(gun)) known[gun] = bareNumbers(gun);
        v.guns.push_back({i, s.id, il::text(il::call(def, "get_Name")), inv::iconOf(nullptr, def), s.value, known[gun]});
    }
    v.cash = cash(), v.revision = revision, v.note = said, v.good = saidGood;
    show(std::move(v));
}

static void pay(float price) {
    if (price <= 0) return;
    float change = -price;
    bool yes = true;
    il::call(money(), "ChangeCashBalance", {&change, &yes, &yes});
}

static std::string carryOut(const Wish& w) {
    auto all = slots();
    auto stacks = stacksIn(all);
    if (w.slot < 0 || w.slot >= (int)stacks.size() || stacks[w.slot].id != w.from) return "That gun is not there any more";
    if (!weapons::contentOpen() || !weapons::allow("leet_part_reddot")) return "Custom items are off right now, see the mod settings";
    if (!weapons::findDefinition(w.to)) return "That did not work, nothing was changed";
    Plan p = plan(stacks, w.slot, read(w.to), rulesOf(w.to), cash());
    if (!p.problem.empty()) return p.problem;
    if (!attach::apply(all, p)) return "That did not work, nothing was changed";
    pay(p.price);
    if (Object* inventory = inventoryOf()) il::call(inventory, "Reequip");
    inv::carriedChanged();
    return "";
}

static void obey() {
    std::optional<Wish> w;
    {
        std::lock_guard g(lock);
        w = std::exchange(wanted, std::nullopt);
    }
    if (!w) return;
    std::string problem = carryOut(*w);
    said = problem.empty() ? "Done" : problem, saidGood = problem.empty();
    revision++;
    publish();
}

static bool atBench() {
    Object* hands = il::singleton(il::cls("ScheduleOne.Interaction", "InteractionManager"));
    Object* seen = hands ? il::call(hands, "get_HoveredInteractableObject") : nullptr;
    bool hidden = true;
    if (!il::alive(seen)) return false;
    return il::alive(il::call(seen, "GetComponentInParent", {il::typeOf(il::cls("ScheduleOne.ObjectScripts", "PackagingStation")), &hidden}, "Type,Boolean"));
}

static bool standing(const ::Frame& f) {
    Object* health = il::get<Object*>(f.player, "Health", nullptr);
    return il::alive(health) && il::value(il::call(health, "get_IsAlive"), false) && !il::value(il::call(f.player, "get_IsArrested"), false);
}

void tick(const ::Frame& f) {
    static float sinceLook, sinceShelf;
    static bool was;
    if ((sinceLook += f.dt) > 0.2f) sinceLook = 0, atHand = !f.covered && !f.paused && weapons::contentOpen() && atBench();
    if (opened && !standing(f)) close();
    if (opened != was) {
        was = opened;
        if (was) said.clear(), sinceShelf = 9, look("", {});
        else stage::close();
    }
    obey();
    if (!was) return;
    if ((sinceShelf += f.dt) > 0.4f) sinceShelf = 0, publish();
    std::string id;
    stage::Pose pose;
    {
        std::lock_guard g(lock);
        id = lookId, pose = lookPose;
    }
    if (!id.empty()) stage::show(id, pose, f.dt);
}

void leave() {
    close();
    atHand = false;
    stage::close();
    std::lock_guard g(lock);
    wanted.reset();
}

static void hint() {
    if (!atHand || opened) return;
    ImGuiIO& io = ImGui::GetIO();
    ui::G = servers::uiScale(io.DisplaySize.y);
    std::string text = std::string(1, (char)openKey.load()) + " to work on your guns";
    ImVec2 size = ui::measure(text.c_str(), 14), at{(io.DisplaySize.x - size.x) / 2, io.DisplaySize.y * 0.6f};
    ImDrawList* d = ImGui::GetForegroundDrawList();
    d->AddText(ui::semi, ui::em(14), {at.x + ui::G, at.y + ui::G}, ui::tone(0, 0.7f), text.c_str());
    d->AddText(ui::semi, ui::em(14), at, ui::tone(0xFFFFFF), text.c_str());
}

static void demoTick() {
    static std::vector<Stack> bags{{"leet_rifle", 1, 30}, {"leet_part_reddot", 1, 0}, {"leet_part_scope4", 1, 0}, {"leet_part_suppressor", 2, 0}, {"leet_part_magazine", 1, 0}, {"m1911~r000000", 1, 7}, {}, {}};
    std::optional<Wish> w;
    {
        std::lock_guard g(lock);
        w = std::exchange(wanted, std::nullopt);
    }
    View v;
    v.cash = 1450;
    if (w) {
        Plan p = plan(bags, w->slot, read(w->to), {30 + effectOf(w->to).magazine, "m1911mag", 7}, v.cash);
        for (auto& c : p.changes) bags[c.slot] = c.to;
        said = p.problem.empty() ? "Done" : p.problem, saidGood = p.problem.empty(), revision++;
        logf("bench demo: %s to %s, %s", w->from.c_str(), w->to.c_str(), said.c_str());
    }
    for (int i = 0; i < (int)bags.size(); i++) {
        const Stack& s = bags[i];
        std::string gun = gunOf(s.id);
        if (partOf(s.id)) v.owned[s.id] += s.count;
        Numbers n;
        n.magazine = gun == "m1911" ? 7 : 30, n.damage = 42, n.range = 60, n.minSpread = 1.5f, n.maxSpread = 7, n.aimTime = 0.25f, n.reload = 0.8f;
        if (skinOf(gun)) v.guns.push_back({i, s.id, gun == "m1911" ? "M1911" : "Battle Rifle", "", s.value, n});
    }
    v.revision = revision, v.note = said, v.good = saidGood;
    show(std::move(v));
}

void demo() {
    char text[8] = "";
    GetEnvironmentVariableA("LEET_BENCH", text, sizeof text);
    if (!*text || demoOn) return;
    demoOn = true;
    open();
}

void draw() {
    if (demoOn) demoTick();
    hint();
    if (opened) screen(*view());
}

void settings() {
    static const std::string letters = "HGUYJL";
    std::vector<std::string> names;
    for (char c : letters) names.push_back(std::string(1, c));
    int at = (int)letters.find((char)openKey.load());
    if (ui::gameDropdown("Open the gun workbench", names, at, 90) && at >= 0) openKey = letters[at], save();
    ui::hintText("Look at a packaging station and press this key to work on your guns.");
}
}
