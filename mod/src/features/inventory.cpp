#include "arrest_core.hpp"
#include "game.hpp"
#include "hook.hpp"
#include "item_drop.hpp"
#include "inventory_slot.hpp"
#include "module.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <fstream>
#include <map>
#include <mutex>

namespace inv {
static constexpr int backSize = 24, clothingSlots = 10;

struct Pack {
    std::vector<std::unique_ptr<GameSlot>> slots;
    std::vector<std::pair<int, std::string>> lost;
    std::vector<Job> queue;
    std::vector<Recipe> recipes;
    Files files;
    bool ready = false, host = false, saves = false;
    Stored snapshot;
    bool saving = false;
    std::string savePath;
};
static Pack& pack = *new Pack;
static il::Held& localPlayer = *new il::Held;
static il::Held& localInventory = *new il::Held;
static std::atomic<bool> open{false}, openable{false};
static std::atomic<bool> wanted{false};
static bool fromBox, boxSeen;
static float sinceView, sinceMixes, sinceWrite, sinceNumbered, sinceRetry, loadWait;
static bool dirty, changed, unnumbered;
static int retries;

static Class* cInventory() { return il::cls("ScheduleOne.PlayerScripts", "PlayerInventory"); }
static Class* cItemSlot() { return il::cls("ScheduleOne.ItemFramework", "ItemSlot"); }
static Object* saveManager() { return il::singleton(il::cls("ScheduleOne.Persistence", "SaveManager")); }
static Object* loadManager() { return il::singleton(il::cls("ScheduleOne.Persistence", "LoadManager")); }
static Object* storageMenu() { return il::singleton(il::cls("ScheduleOne.UI", "StorageMenu")); }

static bool boxOpen() {
    Object* menu = storageMenu();
    return menu && il::get<bool>(menu, "<IsOpen>k__BackingField", false);
}

static bool tutorial() {
    return il::value(il::callStatic(il::cls("ScheduleOne.DevUtilities", "GameManager"), "get_IS_TUTORIAL"), false);
}

static Object* freshSlot() {
    Object* slot = il::create(cItemSlot());
    bool ok = false;
    il::call(slot, ".ctor", {}, nullptr, &ok);
    return ok ? slot : nullptr;
}

static bool searched() {
    Object* screen = il::singleton(il::cls("ScheduleOne.UI", "BodySearchScreen"));
    return screen && il::get<bool>(screen, "<IsOpen>k__BackingField", false);
}

static bool makeSlots() {
    pack.slots.clear();
    for (int i = 0; i < backSize; i++) {
        Object* slot = freshSlot();
        if (!slot) return false;
        pack.slots.push_back(std::make_unique<GameSlot>(slot));
    }
    return true;
}

using Owned = std::vector<std::unique_ptr<GameSlot>>;
static void collect(Owned& owned, Slots& out, const std::vector<Object*>& objects) {
    for (Object* o : objects) {
        owned.push_back(std::make_unique<GameSlot>(o));
        out.push_back(owned.back().get());
    }
}

static std::vector<Object*> hotbar(Object* inventory) {
    std::vector<Object*> out;
    Class* cash = il::cls("ScheduleOne.Money", "CashSlot");
    for (Object* s : il::list(il::get<Object*>(inventory, "hotbarSlots", nullptr)))
        if (s && !il::isA(s, cash) && out.size() < 8) out.push_back(s);
    return out;
}

static std::vector<Object*> clothing(Object* player) {
    std::vector<Object*> out;
    Object* wear = il::get<Object*>(player, "Clothing", nullptr);
    if (!il::alive(wear)) return out;
    for (int i = 0; i < clothingSlots; i++)
        if (Object* s = il::call(wear, "GetClothingSlot", {&i})) out.push_back(s);
    return out.size() == clothingSlots ? out : std::vector<Object*>{};
}

static std::vector<Object*> boxSlots() {
    std::vector<Object*> out;
    if (!boxOpen()) return out;
    for (Object* ui : il::array(il::get<Object*>(storageMenu(), "SlotsUIs", nullptr)))
        if (il::alive(ui))
            if (Object* s = il::get<Object*>(ui, "<assignedSlot>k__BackingField", nullptr)) out.push_back(s);
    return out;
}

static Slots backSlots() {
    Slots out;
    for (int i = 0; i < (int)pack.slots.size(); i++)
        if (std::none_of(pack.lost.begin(), pack.lost.end(), [&](auto& l) { return l.first == i; })) out.push_back(pack.slots[i].get());
    return out;
}

bool backpack(std::vector<Object*>& slots, bool usable) {
    if (!pack.ready) return false;
    Slots open = backSlots();
    for (auto& s : pack.slots)
        if (!usable || std::find(open.begin(), open.end(), s.get()) != open.end()) slots.push_back(s->slot.object);
    dirty = true;
    return true;
}

struct Reach {
    Owned owned;
    Sets sets;
    Slots carried() const {
        Slots out = sets.area[Bar];
        for (Slot* s : backSlots()) out.push_back(s);
        return out;
    }
};

struct ClosedSlot : GameSlot {
    bool canGive() const override { return false; }
    bool canTake() const override { return false; }
};
static ClosedSlot& closedSlot = *new ClosedSlot;

static Reach reach() {
    Reach r;
    for (auto& s : pack.slots) r.sets.area[Back].push_back(s.get());
    for (auto& [index, json] : pack.lost)
        if (index >= 0 && index < backSize) r.sets.area[Back][index] = &closedSlot;
    if (localInventory.object) collect(r.owned, r.sets.area[Bar], hotbar(localInventory.object));
    if (il::alive(localPlayer.object)) collect(r.owned, r.sets.area[Wear], clothing(localPlayer.object));
    collect(r.owned, r.sets.area[Box], boxSlots());
    if (!pack.host)
        for (int area : {Wear, Box})
            for (Slot* s : r.sets.area[area]) static_cast<GameSlot*>(s)->expectEcho();
    return r;
}

std::string itemText(Object* item) {
    bool pretty = false;
    return il::text(il::call(il::call(item, "GetItemData"), "GetJson", {&pretty}));
}

static std::string hotbarText() {
    std::string out;
    for (Object* s : hotbar(localInventory.object)) {
        Object* item = il::get<Object*>(s, "<ItemInstance>k__BackingField", nullptr);
        out += keyOf(item) + "*" + std::to_string(countOf(item)) + ",";
    }
    return out;
}

static std::string now() {
    char text[32];
    time_t t = time(nullptr);
    strftime(text, sizeof text, "%Y-%m-%d %H:%M:%S", localtime(&t));
    return text;
}

static bool capture(Stored& s) {
    if (!pack.ready || !localInventory.object) return false;
    s = {};
    s.player = pack.files.player;
    s.hotbar = hotbarText();
    s.when = now();
    s.items = pack.lost;
    for (int i = 0; i < backSize; i++) {
        Object* item = pack.slots[i]->item();
        if (!item) continue;
        std::string text = itemText(item);
        if (text.empty()) {
            logf("inventory: item %s could not be written", idOf(item).c_str());
            return false;
        }
        s.items.push_back({i, text});
    }
    for (auto& job : pack.queue) s.queue.push_back({job.id, job.left});
    for (auto& text : drops::owed()) s.items.push_back({-1, text});
    if (pack.host) s.drops = drops::save(), s.ages = drops::ages();
    return true;
}

static std::string stampNow() { return pack.savePath.empty() ? "" : stampOf(readText(wide(pack.savePath) + L"\\Time.json")); }

static void beginSave() {
    if (!pack.saves || !pack.host || !capture(pack.snapshot)) return;
    pack.saving = true;
    if (!pack.files.write(pack.snapshot, true)) say("The backpack could not be saved. Check the disk.");
}

static void watchSave() {
    if (!pack.saving) return;
    Object* manager = saveManager();
    if (!manager || il::get<bool>(manager, "<IsSaving>k__BackingField", true)) return;
    pack.saving = false;
    pack.snapshot.stamp = stampNow();
    if (pack.files.write(pack.snapshot, false)) {
        pack.files.dropPending();
        logf("inventory saved, %d items, stamp %s", (int)pack.snapshot.items.size(), pack.snapshot.stamp.c_str());
    } else say("The backpack could not be saved. Check the disk.");
}

static void friendSave(float dt) {
    if (pack.host || !pack.saves) return;
    sinceWrite += dt;
    sinceNumbered += dt;
    Stored s;
    if (changed && sinceWrite > 2 && capture(s)) {
        changed = false;
        sinceWrite = 0;
        unnumbered = pack.files.write(s, true);
    }
    if (unnumbered && sinceNumbered > 60 && capture(s)) {
        sinceNumbered = 0;
        if (pack.files.write(s, false)) unnumbered = false, pack.files.dropPending();
    }
}

Object* itemFrom(const std::string& text) {
    Object* item = il::callStatic(il::cls("ScheduleOne.Persistence", "ItemDeserializer"), "LoadItem", {il::str(text)});
    return item && definitionOf(item) && countOf(item) > 0 ? item : nullptr;
}

static bool putBack(int index, const std::string& text) {
    Object* item = itemFrom(text);
    if (!item) return false;
    Item held = keep(item);
    GameSlot* slot = index >= 0 && index < backSize ? pack.slots[index].get() : nullptr;
    if (!slot || slot->held()) {
        slot = nullptr;
        for (auto& s : pack.slots)
            if (!s->held()) {
                slot = s.get();
                break;
            }
    }
    if (!slot) return false;
    slot->put(held);
    return slot->count() == countOf(item);
}

static void retryLost() {
    std::vector<std::pair<int, std::string>> still;
    for (auto& [index, text] : pack.lost)
        if (!putBack(index, text)) still.push_back({index, text});
    if (still.size() != pack.lost.size()) dirty = true;
    pack.lost = still;
}

static void readRecipeFile() {
    std::vector<std::string> problems;
    pack.recipes = readRecipes(readText(gameDir() + L"leet-assets\\recipes.txt"), &problems);
    for (auto& p : problems) logf("recipes.txt: %s is not valid and was skipped", p.c_str());
    logf("inventory recipes: %d", (int)pack.recipes.size());
}

static void loadPack() {
    Object* loader = loadManager();
    pack.savePath = pack.host ? il::text(il::call(loader, "get_LoadedGameFolderPath")) : "";
    int seed = il::value(il::callStatic(il::cls("ScheduleOne.DevUtilities", "GameManager"), "get_Seed"), 0);
    std::string player = il::text(il::call(localPlayer.object, "get_PlayerCode"));
    pack.saves = !tutorial() && seed != 0 && !player.empty();
    if (!makeSlots()) {
        logf("inventory: slots could not be created");
        return;
    }
    if (pack.saves) {
        pack.files.open("world-" + std::to_string(seed), player);
        std::string stamp = stampNow(), bar = hotbarText();
        int pick = choose(pack.files.all, stamp, bar);
        if (pick >= 0) {
            Stored s = pack.files.all[pick];
            bool exact = pack.host && s.stamp == stamp && s.hotbar == bar;
            for (auto& [index, text] : s.items)
                if (!putBack(index, text)) pack.lost.push_back({index, text});
            for (auto& [id, left] : s.queue)
                if (left > 0) pack.queue.push_back({id, left});
            if (pack.host) drops::load(s.drops, s.ages);
            logf("inventory loaded: file %d of %s, %d items, %d unknown, %s", s.number, s.when.c_str(), (int)s.items.size(), (int)pack.lost.size(), exact ? "matches the save" : "closest match");
            s.stamp = stamp;
            if (s.number > 0 && pack.files.hasPending() && pack.files.write(s, false)) pack.files.dropPending();
            if (pack.host && !exact && (!s.items.empty() || !s.drops.empty())) say("This save and the backpack file are from different moments. The closest backpack was loaded.");
        } else logf("inventory: no file for this world yet");
    } else logf("inventory: not saved in this world (tutorial or unknown world)");
    drops::enter(pack.saves);
    readRecipeFile();
    pack.ready = true;
    dirty = true;
}

static bool worldReady() {
    Object* loader = loadManager();
    return loader && il::get<bool>(loader, "<IsGameLoaded>k__BackingField", false) && !il::get<bool>(loader, "<IsLoading>k__BackingField", true) &&
           il::value(il::call(localPlayer.object, "get_PlayerLoaded"), false);
}

static Cell lostCell(const std::string& text) {
    Cell c;
    size_t a = text.find("\"ID\":\""), b = a == std::string::npos ? a : text.find('"', a + 6);
    c.name = b == std::string::npos ? "Unknown item" : text.substr(a + 6, b - a - 6);
    c.key = "?";
    c.category = "Unknown item";
    c.detail = "Kept safe until its mod is back";
    c.count = 1;
    c.frozen = c.lost = true;
    return c;
}

static std::string nameOf(Object* def) { return il::text(il::call(def, "get_Name")); }

static void fillRecipes(View& v, const Slots& carried) {
    for (auto& r : pack.recipes) {
        Object* def = definitionById(r.id);
        if (!def) continue;
        RecipeView out{r.id, nameOf(def), "", iconOf(nullptr, def), r.amount, possible(r, carried), r.seconds, false, {}};
        out.locked = !il::value(il::call(def, "get_IsUnlocked"), true);
        bool known = true;
        for (auto& p : r.parts) {
            Object* part = definitionById(p.id);
            known &= part != nullptr;
            if (part) out.parts.push_back({nameOf(part), p.amount, total(carried, p.id)});
        }
        if (known) v.recipes.push_back(out);
    }
    for (auto& job : pack.queue) {
        const Recipe* r = recipeOf(pack.recipes, job.id);
        Object* def = r ? definitionById(job.id) : nullptr;
        v.queue.push_back({def ? nameOf(def) : job.id, def ? iconOf(nullptr, def) : "", r ? job.waiting : "Recipe is missing", job.left, r ? std::min(1.f, job.elapsed / r->seconds) : 0});
    }
}

static std::vector<MixView> readMixes() {
    std::vector<MixView> out;
    Object* manager = il::singleton(il::cls("ScheduleOne.Product", "ProductManager"));
    for (Object* recipe : il::list(il::get<Object*>(manager, "_mixRecipes", nullptr))) {
        if (!il::alive(recipe)) continue;
        std::vector<std::string> names;
        for (Object* part : il::list(il::get<Object*>(recipe, "Ingredients", nullptr))) {
            auto items = il::list(il::get<Object*>(part, "Items", nullptr));
            if (!items.empty() && il::alive(items[0])) names.push_back(nameOf(items[0]));
        }
        Object* product = il::get<Object*>(recipe, "Product", nullptr);
        Object* item = product ? il::get<Object*>(product, "Item", nullptr) : nullptr;
        if (names.size() >= 2 && il::alive(item)) out.push_back({names[0], names[1], nameOf(item)});
    }
    return out;
}

static std::string unsafe() {
    if (!pack.ready) return "The backpack is still loading.";
    if (pack.saving) return "Saving. Try again in a moment.";
    Object* health = il::get<Object*>(localPlayer.object, "Health", nullptr);
    if (il::alive(health) && !il::value(il::call(health, "get_IsAlive"), true)) return "You are knocked out.";
    if (il::value(il::call(localPlayer.object, "get_IsArrested"), false)) return "You are under arrest.";
    if (searched()) return "You are being searched.";
    return "";
}

std::string whyNotNow() { return unsafe(); }

void carriedChanged() {
    changed = dirty = true;
    if (pack.saving && capture(pack.snapshot)) pack.files.write(pack.snapshot, true);
}

static void publish() {
    static std::vector<MixView> mixes;
    Reach r = reach();
    View v;
    v.ready = pack.ready;
    v.busy = pack.saving;
    v.box = !r.sets.area[Box].empty();
    if (v.box) v.boxTitle = il::text(il::call(il::get<Object*>(storageMenu(), "TitleLabel", nullptr), "get_text"));
    v.player = il::text(il::call(localPlayer.object, "get_PlayerName"));
    for (int a = 0; a < AreaCount; a++)
        for (Slot* s : r.sets.area[a]) v.area[a].push_back(cellOf(static_cast<GameSlot*>(s)->item()));
    for (auto& [index, text] : pack.lost)
        if (index >= 0 && index < (int)v.area[Back].size()) v.area[Back][index] = lostCell(text);
    fillRecipes(v, r.carried());
    if (sinceMixes > 5) sinceMixes = 0, mixes = readMixes();
    v.mixes = mixes;
    show(std::move(v));
}

static void work(float dt) {
    if (!pack.ready || pack.saving || pack.queue.empty() || !unsafe().empty()) return;
    Job& job = pack.queue.front();
    const Recipe* recipe = recipeOf(pack.recipes, job.id);
    if (recipe && job.elapsed + dt < recipe->seconds) {
        job.elapsed += dt;
        return;
    }
    bool done = advance(pack.queue, dt, [&](const std::string& id) -> std::string {
        Object* def = recipe ? definitionById(id) : nullptr;
        if (!def) return "This item is not in the game";
        if (!il::value(il::call(def, "get_IsUnlocked"), true)) return "Not unlocked yet";
        int one = 1;
        Item output = keep(il::call(def, "GetDefaultInstance", {&one}));
        Reach r = reach();
        Slots to = backSlots();
        for (Slot* s : r.sets.area[Bar]) to.push_back(s);
        switch (craft(*recipe, output, r.carried(), to)) {
            case Craft::Done: return "";
            case Craft::Missing: return "Waiting for ingredients";
            case Craft::Full: return "No room for the item";
            default: return "The game refused the item";
        }
    });
    dirty = true;
    changed |= done;
}

static std::string spill(const Item& item) { return drops::place((Object*)item.get()); }

static std::string pocket(Object* cash) {
    Object* bank = il::singleton(il::cls("ScheduleOne.Money", "MoneyManager"));
    float amount = cashOf(cash);
    if (!bank || amount <= 0 || !isCash(il::get<Object*>(localInventory.object, "<cashInstance>k__BackingField", nullptr))) return "Your cash is not ready yet.";
    bool yes = true, ok = false;
    il::call(bank, "ChangeCashBalance", {&amount, &yes, &yes}, nullptr, &ok);
    changed = dirty = true;
    return ok ? "" : "Your cash is not ready yet.";
}

static std::string give(Object* item) {
    if (isCash(item)) return pocket(item);
    Reach r = reach();
    std::string problem = receive(keep(item), countOf(item), r.carried());
    if (problem.empty()) changed = dirty = true;
    return problem;
}

static bool fits(Object* item) {
    if (isCash(item)) return localInventory.object != nullptr;
    Reach r = reach();
    return room(keep(item), r.carried()) >= countOf(item);
}

static void toss(bool stack) {
    Object* bar = il::get<Object*>(localInventory.object, "hotbarSlots", nullptr);
    int index = il::get<int>(localInventory.object, "_equippedSlotIndex", -1);
    auto all = il::list(bar);
    if (index < 0 || index >= (int)all.size() || index >= 8) return;
    GameSlot slot(all[index]);
    if (!slot.item() || !unsafe().empty()) return;
    std::string problem = dropFrom(slot, stack ? slot.count() : 1, spill);
    if (!problem.empty()) weapons::say(problem);
    else changed = dirty = true;
}

static std::string moveCash(const Action& action, const Sets& sets) {
    Object* bank = il::singleton(il::cls("ScheduleOne.Money", "MoneyManager"));
    Object* wallet = il::get<Object*>(localInventory.object, "<cashInstance>k__BackingField", nullptr);
    if (!bank || !isCash(wallet)) return "Your cash is not ready yet.";
    static std::chrono::steady_clock::time_point last;
    auto time = std::chrono::steady_clock::now();
    if (!pack.host && time - last < std::chrono::seconds(1)) return action.verb == Verb::TakeAll ? "" : "Wait a moment before moving cash again.";
    const Slots& box = sets.area[Box];
    float moved = 0;
    if (action.verb == Verb::PutCash) {
        float amount = std::min((float)action.amount, std::floor(cashOf(wallet)));
        if (amount <= 0) return "You have no cash to put in.";
        std::vector<float> held;
        for (Slot* s : box) {
            Object* item = static_cast<GameSlot*>(s)->item();
            held.push_back(!s->canTake() || (item && !isCash(item)) ? -1 : cashOf(item));
        }
        auto parts = spreadCash(amount, held);
        for (size_t i = 0; i < box.size(); i++) moved -= putCash(*static_cast<GameSlot*>(box[i]), parts[i]);
    } else
        for (int i = 0; i < (int)box.size(); i++)
            if (action.verb == Verb::TakeAll || i == action.from.index) moved += takeCash(*static_cast<GameSlot*>(box[i]), action.amount == 1);
    bool yes = true;
    if (moved) last = time, il::call(bank, "ChangeCashBalance", {&moved, &yes, &yes});
    if (moved) logf("inventory: cash %+.0f", moved);
    if (action.verb == Verb::PutCash && !moved) return "There is no room for cash here.";
    return action.verb == Verb::TakeCash && !moved ? "That cash cannot be taken." : "";
}

static bool settling(const Sets& sets, const Ref& ref) {
    if ((ref.area != Wear && ref.area != Box) || ref.index < 0 || ref.index >= (int)sets.area[ref.area].size()) return false;
    return static_cast<GameSlot*>(sets.area[ref.area][ref.index])->settling;
}

static void obey() {
    Orders orders = takeOrders();
    if (orders.close) wanted = false;
    if (orders.toss) toss(orders.toss > 1);
    if (orders.moves.empty() && orders.crafts.empty() && orders.drops.empty()) return;
    dirty = true;
    std::string stop = unsafe();
    if (!stop.empty()) return say(stop);
    changed = true;
    for (auto& action : orders.moves) {
        Reach r = reach();
        bool cash = action.verb == Verb::TakeCash || action.verb == Verb::PutCash;
        if (cash || action.verb == Verb::TakeAll)
            if (std::string problem = moveCash(action, r.sets); !problem.empty()) say(problem);
        if (cash) continue;
        if (settling(r.sets, action.from) || settling(r.sets, action.to)) {
            say("Wait a moment and try again.");
            continue;
        }
        if (std::string problem = perform(action, r.sets, spill); !problem.empty()) say(problem);
    }
    for (auto& [id, count] : orders.crafts) {
        if (!recipeOf(pack.recipes, id)) continue;
        if (!pack.queue.empty() && pack.queue.back().id == id) pack.queue.back().left = std::min(99, pack.queue.back().left + count);
        else if (pack.queue.size() < 8) pack.queue.push_back({id, count});
        else say("The queue is full.");
    }
    for (int i : orders.drops)
        if (i >= 0 && i < (int)pack.queue.size()) pack.queue.erase(pack.queue.begin() + i);
}

static void hideGame(bool hide) {
    static il::Held& hidden = *new il::Held;
    static il::Held& hiddenBox = *new il::Held;
    bool no = false, yes = true;
    Object* hud = il::singleton(il::cls("ScheduleOne.UI", "HUD"));
    Object* canvas = hud ? il::get<Object*>(hud, "canvas", nullptr) : nullptr;
    if (hide && il::alive(canvas) && il::value(il::call(canvas, "get_enabled"), false)) {
        il::call(canvas, "set_enabled", {&no});
        hidden.set(canvas);
    }
    if (!hide && hidden.object) {
        if (il::alive(hidden.object)) il::call(hidden.object, "set_enabled", {&yes});
        hidden.set(nullptr);
    }
    Object* box = boxOpen() ? il::get<Object*>(storageMenu(), "Canvas", nullptr) : nullptr;
    if (hide && il::alive(box) && il::value(il::call(box, "get_enabled"), false)) {
        il::call(box, "set_enabled", {&no});
        hiddenBox.set(box);
    }
    if (!hide && hiddenBox.object) {
        if (box == hiddenBox.object) il::call(box, "set_enabled", {&yes});
        hiddenBox.set(nullptr);
    }
}

static void steer(const Frame& frame) {
    bool box = boxOpen();
    int others = il::value(il::call(frame.camera, "get_ActiveUIElementCount"), 1);
    bool typing = il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_IsTyping"), true);
    bool fine = unsafe().empty() || pack.saving;
    openable = pack.ready && fine && !open && others == 0 && !typing && !frame.paused;
    if (!box) boxSeen = false;
    if (!open && box && !boxSeen && options.containers && fine) wanted = fromBox = boxSeen = true;
    if (open && fromBox && !box) wanted = false;
    if (open && !fine) wanted = false;
    if (open && !wanted && box) il::call(storageMenu(), "Close");
    if (!wanted) fromBox = false;
    if (open != wanted) dirty = true, sinceMixes = 100;
    open = wanted && fine;
    if (!open) wanted = false;
    hideGame(open);
}

using FitFn = bool (*)(Object*, Object*, int, Method*);
using AddFn = void (*)(Object*, Object*, Method*);
using MagazineFn = bool (*)(Object*, Object**, Method*);
using AllFn = Object* (*)(Object*, Method*);
using SearchFn = void (*)(Object*, int, Method*);
using SaveFn = void (*)(Object*, Object*, Method*);
static FitFn originalFit;
static AddFn originalAdd;
static MagazineFn originalMagazine;
static AllFn originalAll;
static SearchFn originalTake, originalRecord;
static SaveFn originalSave;
static int searching;

static bool ours(Object* inventory) { return pack.ready && options.pickup && inventory && inventory == localInventory.object; }

static bool onFit(Object* self, Object* item, int amount, Method* m) {
    if (originalFit(self, item, amount, m)) return true;
    if (!ours(self) || !item || isCash(item)) return false;
    Reach r = reach();
    return room(keep(item), r.carried()) >= amount;
}

static void onAdd(Object* self, Object* item, Method* m) {
    int amount = countOf(item);
    if (!ours(self) || !item || isCash(item) || originalFit(self, item, amount, m)) return originalAdd(self, item, m);
    Reach r = reach();
    int placed = place(keep(item), amount, r.carried());
    if (placed < amount) logf("inventory: %d of %d %s did not fit", amount - placed, amount, idOf(item).c_str());
    changed = dirty = true;
    if (pack.saving && capture(pack.snapshot)) pack.files.write(pack.snapshot, true);
}

static bool onMagazine(Object* self, Object** out, Method* m) {
    if (originalMagazine(self, out, m)) return true;
    if (!pack.ready || !options.reload || !out) return false;
    Object* wantedDefinition = il::get<Object*>(self, "Magazine", nullptr);
    std::string id = il::alive(wantedDefinition) ? il::text(il::get<Object*>(wantedDefinition, "_id", nullptr)) : "";
    if (id.empty()) return false;
    for (Slot* s : backSlots()) {
        Object* item = static_cast<GameSlot*>(s)->item();
        if (!item || countOf(item) <= 0 || idOf(item) != id || !il::isA(item, il::cls("ScheduleOne.Storage", "StorableItemInstance"))) continue;
        *out = item;
        changed = dirty = true;
        return true;
    }
    return false;
}

static Object* onAll(Object* self, Method* m) {
    Object* list = originalAll(self, m);
    if (searching && list && pack.ready && self == localInventory.object)
        for (Slot* s : backSlots()) il::call(list, "Add", {static_cast<GameSlot*>(s)->slot.object});
    return list;
}

static void persist() {
    changed = dirty = true;
    sinceWrite = sinceNumbered = 1000;
    if (pack.saving && capture(pack.snapshot)) pack.files.write(pack.snapshot, true);
}

static std::string itemName(Slot& slot) { return il::text(il::call(static_cast<GameSlot&>(slot).item(), "get_Name")); }

static float takeWallet() {
    Object* bank = il::singleton(il::cls("ScheduleOne.Money", "MoneyManager"));
    float cash = bank ? il::value(il::call(bank, "get_cashBalance"), 0.f) : 0;
    if (cash <= 0) return 0;
    float change = -cash;
    bool yes = true;
    il::call(bank, "ChangeCashBalance", {&change, &yes, &yes});
    return cash;
}

static void dressBasics() {
    Object* wear = il::get<Object*>(localPlayer.object, "Clothing", nullptr);
    if (!il::alive(wear)) return;
    for (auto& id : arrest::basics) {
        Object* def = definitionById(id);
        int type = def ? il::get<int>(def, "Slot", -1) : -1, one = 1;
        Object* slot = type >= 0 ? il::call(wear, "GetClothingSlot", {&type}) : nullptr;
        if (!slot) {
            logf("arrest: basic clothing %s is missing", id.c_str());
            continue;
        }
        GameSlot worn(slot);
        if (!worn.item()) worn.put(keep(il::call(def, "GetDefaultInstance", {&one})));
    }
}

static void listLosses(Object* screen, const std::vector<std::string>& lines) {
    Object* prefab = il::get<Object*>(screen, "PenaltyEntryPrefab", nullptr);
    Object* container = il::get<Object*>(screen, "PenaltyEntryContainer", nullptr);
    if (!il::alive(prefab) || !il::alive(container)) return;
    Object *source = il::call(prefab, "get_gameObject"), *parent = il::call(container, "get_transform");
    Class* label = il::cls("TMPro", "TextMeshProUGUI");
    bool yes = true;
    for (auto& line : lines) {
        Object* copy = il::callStatic(il::cls("UnityEngine", "Object"), "Instantiate", {source, parent}, "Object,Transform");
        if (!il::alive(copy)) return;
        il::call(copy, "SetActive", {&yes});
        Object* text = il::call(copy, "GetComponentInChildren", {il::typeOf(label), &yes}, "Type,Boolean");
        if (il::alive(text)) il::call(text, "set_text", {il::str(line)});
    }
}

static void confiscate(Object* screen) {
    arrest::Taking taking = arrest::takes(rules::now().arrest);
    if (!taking.carried) return;
    if (!pack.ready || !localInventory.object) return logf("arrest: the backpack is not loaded, only the game's search ran");
    Reach r = reach();
    std::vector<arrest::Loss> losses;
    arrest::seize(r.carried(), itemName, {}, losses);
    if (taking.worn) arrest::seize(r.sets.area[Wear], itemName, arrest::basics, losses);
    for (auto& text : drops::forfeit())
        if (Object* item = itemFrom(text)) arrest::add(losses, il::text(il::call(item, "get_Name")), countOf(item));
    float cash = takeWallet();
    if (taking.worn) dressBasics();
    persist();
    listLosses(screen, arrest::notice(losses, cash, 8));
    logf("arrest: took %d kinds of item and %.0f cash", (int)losses.size(), cash);
}

bool saving() { return pack.saving; }

void loseCarried() {
    if (!pack.ready || !localInventory.object || !localPlayer.object) return;
    Reach r = reach();
    int number = 0;
    arrest::Shed shed = arrest::shed(r.carried(), [&](const Item& i) { return drops::spill((Object*)i.get(), number++); });
    persist();
    logf("respawn: %d stacks left where you fell, %d kept", shed.dropped, shed.kept);
}

static void onTake(Object* self, int level, Method* m) {
    searching++;
    originalTake(self, level, m);
    searching--;
    changed = dirty = true;
    confiscate(self);
}

static void onRecord(Object* self, int level, Method* m) {
    searching++;
    originalRecord(self, level, m);
    searching--;
}

static void onSave(Object* self, Object* path, Method* m) {
    bool free = !il::get<bool>(self, "<IsSaving>k__BackingField", true);
    if (free) weapons::savesBefore(), beginSave();
    originalSave(self, path, m);
    if (free && pack.saving && !il::get<bool>(self, "<IsSaving>k__BackingField", false)) {
        pack.saving = false;
        pack.files.dropPending();
    }
}

template <class T> static void hook(const char* label, Method* method, T replacement, T& original) {
    bool ok = il::detour(il::code(method), (void*)replacement, (void**)&original);
    logf("inventory hook %s: %s", label, ok ? "ok" : "failed");
}

static void hooks() {
    static bool tried;
    if (tried) return;
    tried = true;
    hook("save", il::method(il::cls("ScheduleOne.Persistence", "SaveManager"), "Save", 1), onSave, originalSave);
    hook("fit", il::method(cInventory(), "CanItemFitInInventory", 2), onFit, originalFit);
    if (originalFit) hook("pickup", il::method(cInventory(), "AddItemToInventory", 1), onAdd, originalAdd);
    hook("magazine", il::method(il::cls("ScheduleOne.Equipping", "Equippable_RangedWeapon"), "GetMagazine", 1), onMagazine, originalMagazine);
    Class* notice = il::cls("ScheduleOne.UI", "ArrestNoticeScreen");
    hook("search", il::method(cInventory(), "GetAllInventorySlots", 0), onAll, originalAll);
    hook("arrest", il::method(notice, "ConfiscateItems", 1), onTake, originalTake);
    hook("possession", il::method(notice, "RecordPossession", 1), onRecord, originalRecord);
}

static void enter(const Frame&) {
    hooks();
    pack = {};
    wanted = open = fromBox = boxSeen = false;
    loadWait = sinceWrite = sinceNumbered = sinceRetry = 0;
    retries = 0;
    changed = unnumbered = false;
}

static void tick(const Frame& frame) {
    localPlayer.set(frame.player);
    localInventory.set(frame.inventory);
    if (!frame.inventory) return;
    if (!pack.ready) {
        static bool failed;
        if (!worldReady()) loadWait = 0, failed = false;
        else if ((loadWait += frame.dt) > 1 && !failed) {
            pack.host = frame.host;
            loadPack();
            failed = !pack.ready;
        }
        return;
    }
    watchSave();
    drops::tick({frame.dt, pack.host, pack.saving || !unsafe().empty(), frame.paused, frame.player, frame.camera, give, fits});
    changed |= drops::changed();
    sinceView += frame.dt;
    sinceMixes += frame.dt;
    sinceRetry += frame.dt;
    if (!pack.lost.empty() && retries < 6 && sinceRetry > 10) sinceRetry = 0, retries++, retryLost();
    if (!frame.paused) work(frame.dt);
    obey();
    steer(frame);
    friendSave(frame.dt);
    if (open && (dirty || sinceView > 0.15f)) {
        dirty = false;
        sinceView = 0;
        publish();
    }
}

static void leave() {
    watchSave();
    if (!pack.host && pack.ready && pack.saves && (changed || unnumbered)) {
        Stored s;
        if (capture(s) && pack.files.write(s, false)) pack.files.dropPending();
    }
    if (pack.saving) logf("inventory: left while saving, the pending file is kept");
    drops::leave();
    open = openable = wanted = false;
    pack = {};
    localPlayer.set(nullptr);
    localInventory.set(nullptr);
    forgetDefinitions();
    icons::reset();
}

static bool pressed(int vk) {
    if (!demo && vk == options.dropKey && vk != options.key && openable) {
        orderToss((GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0);
        return true;
    }
    if (demo) {
        if (vk != options.key) return false;
        open = true;
        return true;
    }
    if (vk != options.key || !openable) return false;
    openable = false;
    wanted = true;
    return true;
}

bool isOpen() { return open; }
void demoClose() { open = false; }

static void draw() {
    static float shown;
    bool now = open;
    shown += ((now ? 1.f : 0.f) - shown) * std::min(1.f, ImGui::GetIO().DeltaTime * 13);
    if (!now && shown < 0.01f) shown = 0;
    icons::prepare();
    if (shown > 0) screen(shown);
}

static void startDemo() {
    if (!demo) open = getenv("LEET_INVENTORY") != nullptr;
    demo = true;
    demoTick();
}
}

extern const Module inventoryModule;
const Module inventoryModule = {
    .name = "Inventory",
    .load = inv::loadOptions,
    .save = inv::saveOptions,
    .enter = inv::enter,
    .tick = inv::tick,
    .leave = inv::leave,
    .draw = inv::draw,
    .settings = inv::optionRows,
    .covers = inv::isOpen,
    .close = inv::requestClose,
    .key = inv::pressed,
    .demo = inv::startDemo,
};
