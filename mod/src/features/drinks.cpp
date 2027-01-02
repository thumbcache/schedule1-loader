#include "drinks.hpp"
#include "game.hpp"
#include "goods.hpp"
#include "il2cpp.hpp"
#include "inventory_slot.hpp"
#include "module.hpp"
#include "servers.hpp"
#include "style.hpp"
#include "swig.hpp"
#include "toll.hpp"
#include "toss.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>

namespace drinks {
static std::atomic<int> barKey{'N'}, holding{-1};
static std::atomic<bool> holdsDrink{false}, holdsEmpty{false}, demoOn{false};
static std::atomic<DWORD> heldSince{0};
static std::mutex lock;
static std::shared_ptr<const View> shared = std::make_shared<View>();
static std::vector<Order> orders;
static std::vector<std::string> known;
static bool pressed;
static float sinceItems, sinceShelf;

void show(View next) {
    auto fresh = std::make_shared<const View>(std::move(next));
    std::lock_guard g(lock);
    shared = fresh;
}
std::shared_ptr<const View> view() {
    std::lock_guard g(lock);
    return shared;
}
void order(Order next) {
    std::lock_guard g(lock);
    orders.push_back(std::move(next));
}
std::vector<Order> takeOrders() {
    std::lock_guard g(lock);
    return std::exchange(orders, {});
}

static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-drinks.ini"; }

static void load() {
    declareItems();
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);) {
        if (line.rfind("key=", 0) == 0 && line.size() == 5 && line[4] >= 'A' && line[4] <= 'Z') barKey = line[4];
        if (line.rfind("known=", 0) == 0 && cocktailOf(line.substr(6))) known.push_back(line.substr(6));
    }
}

static void save() {
    std::ofstream f(file());
    f << "key=" << (char)barKey.load() << '\n';
    std::lock_guard g(lock);
    for (auto& id : known) f << "known=" << id << '\n';
}

static void learn(const std::string& id) {
    {
        std::lock_guard g(lock);
        if (std::find(known.begin(), known.end(), id) != known.end()) return;
        known.push_back(id);
    }
    save();
}

std::vector<std::string> learned() {
    std::lock_guard g(lock);
    return known;
}

static Object* inventoryOf() { return il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerInventory")); }
static Object* itemIn(Object* slot) { return slot ? il::call(slot, "get_ItemInstance") : nullptr; }
static int valueOf(Object* item) { return il::get<int>(item, "Value", 0); }

static std::vector<Object*> hotbar() {
    Object* inventory = inventoryOf();
    return inventory ? il::list(il::get<Object*>(inventory, "hotbarSlots", nullptr)) : std::vector<Object*>{};
}

static std::vector<Object*> carried() {
    auto slots = hotbar();
    inv::backpack(slots);
    return slots;
}

static int indexOf(const std::string& id) {
    const Bottle* b = bottleOf(id);
    return b ? int(b - bottles().data()) : -1;
}

static unsigned glassesIn(const std::vector<Object*>& slots) {
    unsigned found = 0;
    for (Object* slot : slots)
        if (Object* item = itemIn(slot))
            if (const goods::Good* g = goods::goodOf(weapons::idOf(item)); g && !g->tray()) found |= 1u << g->glass;
    return found;
}

static void publish() {
    std::map<int, int> left;
    for (Object* slot : carried())
        if (Object* item = itemIn(slot))
            if (int i = indexOf(weapons::idOf(item)); i >= 0 && valueOf(item) > 0) left[i] += valueOf(item);
    View v;
    for (auto [i, n] : left) v.shelf.push_back({i, n});
    v.glasses = glassesIn(carried());
    v.matched = weapons::contentOpen();
    Object* any = weapons::findDefinition(houseMixes()[0].id);
    int one = 1;
    Object* item = any ? il::call(any, "GetDefaultInstance", {&one}) : nullptr;
    v.room = item && il::value(il::call(inventoryOf(), "CanItemFitInInventory", {item, &one}), false);
    {
        std::lock_guard g(lock);
        v.known = known;
    }
    show(std::move(v));
}

static unsigned colourOf(const Recipe& r) {
    float sum[3] = {}, all = 0;
    for (auto [part, amount] : r.parts)
        for (int i = 0; i < 3; i++) sum[i] += (partInfo[part].color >> (16 - 8 * i) & 255) * amount * partInfo[part].body, all += i ? 0 : amount * partInfo[part].body;
    return all > 0 ? unsigned(sum[0] / all) << 16 | unsigned(sum[1] / all) << 8 | unsigned(sum[2] / all) : 0xC99A4A;
}

static bool finished(const std::string& id, int value) {
    if (bottleOf(id)) return value <= 0;
    return cocktailOf(id) && unpackValue(value).sips == 0;
}

static bool take(const std::vector<Object*>& slots, int bottle, int amount, bool really) {
    bool internal = false;
    int gone = -1;
    for (Object* slot : slots) {
        Object* item = itemIn(slot);
        if (!item || amount <= 0 || indexOf(weapons::idOf(item)) != bottle) continue;
        int have = valueOf(item), use = std::min(have, amount), change = -use;
        amount -= use;
        if (!really || !use) continue;
        il::call(item, "ChangeValue", {&change});
        if (have == use) il::call(slot, "ChangeQuantity", {&gone, &internal});
    }
    return amount <= 0;
}

static std::string serve(const Order& o) {
    Result r = judge(o.mix);
    if (!weapons::allow(r.recipe->id)) return "";
    auto slots = carried();
    if (!(glassesIn(slots) >> o.mix.glass & 1)) return std::string("You need a ") + glassInfo[o.mix.glass].name + " for that. The gas station and the boutique sell glasses.";
    std::map<int, int> used;
    for (auto [bottle, amount] : o.used) used[bottle] += std::max(amount, 0);
    for (auto [bottle, amount] : used)
        if (!take(slots, bottle, amount, false)) return "You do not have enough left for that.";
    int one = 1, value = packValue(r);
    Object* def = weapons::findDefinition(r.recipe->id);
    Object* item = def ? il::call(def, "GetDefaultInstance", {&one}) : nullptr;
    if (!item) return "That drink is not available.";
    il::write(item, "Value", value);
    void* pinned = il::pin(item);
    bool fits = il::value(il::call(inventoryOf(), "CanItemFitInInventory", {item, &one}), false);
    if (fits) {
        for (auto [bottle, amount] : used) take(slots, bottle, amount, true);
        il::call(inventoryOf(), "AddItemToInventory", {item});
        if (r.known) learn(r.recipe->id);
    }
    il::unpin(pinned);
    static bool told;
    if (!told) logf("drinks: served %s, value %d, %s", r.recipe->id, value, fits ? "ok" : "no room");
    told = true;
    return fits ? "" : "Your hotbar is full.";
}

static bool clicked(const Frame& f) {
    int primary = 0;
    bool now = !f.covered && !f.paused && f.focused && il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "GetButton", {&primary}), false);
    bool edge = now && !pressed;
    pressed = now;
    return edge;
}

static Object* heldAgain(const std::string& id) {
    Object* inventory = inventoryOf();
    auto usable = [&](Object* item) { return item && weapons::idOf(item) == id && !finished(id, valueOf(item)); };
    if (Object* item = inventory ? il::call(inventory, "get_EquippedItem") : nullptr; usable(item)) return item;
    for (Object* slot : carried())
        if (Object* item = itemIn(slot); usable(item)) return item;
    return nullptr;
}

static int swallowed(const std::string& id) {
    int change = -1;
    Object* item = heldAgain(id);
    if (item) il::call(item, "ChangeValue", {&change});
    static bool told;
    if (!told) logf("drinks: drank from %s, %d left", id.c_str(), item ? valueOf(item) : -1);
    told = true;
    if (!item) return -1;
    return bottleOf(id) ? valueOf(item) : unpackValue(valueOf(item)).sips;
}

static substances::Vessel vesselOf(const std::string& id) {
    using substances::Vessel;
    if (const Bottle* b = bottleOf(id)) return b->part != Beer ? Vessel::Flask : std::string(b->model) == "beer_can" ? Vessel::Can : Vessel::Bottle;
    Glass glass = cocktailOf(id)->glass;
    return glass == Shot ? Vessel::Shot : glass == Goblet ? Vessel::Stem : Vessel::Tumbler;
}

static void drink(Object* item, const std::string& id) {
    if (substances::consuming()) return;
    const Bottle* b = bottleOf(id);
    if (b && !b->drinkable()) return weapons::say(std::string("Press ") + (char)barKey.load() + " to mix with it.");
    int value = valueOf(item);
    if (finished(id, value)) return;
    substances::Swallow s{doseOf(id, value), vesselOf(id)};
    s.left = b ? value : unpackValue(value).sips, s.full = b ? b->servings : glassInfo[cocktailOf(id)->glass].sips;
    s.abv = abvOf(id, value);
    s.colour = b ? partInfo[b->part].color : colourOf(*cocktailOf(id));
    s.sealed = b && b->part == Beer && value == b->servings;
    s.take = [id] { return swallowed(id); };
    substances::drink(s);
}

static bool handsFree(const Frame& f) {
    return !il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_IsTyping"), true) && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 0) == 0;
}

static void hold(const Frame& f) {
    static void* last;
    Object* inventory = inventoryOf();
    Object* item = inventory ? il::call(inventory, "get_EquippedItem") : nullptr;
    std::string id = item ? weapons::idOf(item) : "";
    bool cocktail = cocktailOf(id) != nullptr;
    bool click = clicked(f);
    int bottle = indexOf(id);
    bool ready = (bottle >= 0 || cocktail) && handsFree(f);
    holding = ready ? bottle : -1;
    bool empty = (bottle >= 0 || cocktail) && finished(id, valueOf(item));
    if (empty && !holdsEmpty) heldSince = GetTickCount();
    holdsEmpty = ready && empty;
    holdsDrink = ready && !empty && (cocktail || bottles()[bottle].drinkable());
    if (empty) holding = -1;
    if (bottle < 0 && !cocktail) return last = nullptr, holdsEmpty = false, void();
    Object* equippable = il::call(inventory, "get_Equippable");
    if (void* now = il::nativePtr(equippable); now != last) last = now, heldSince = GetTickCount();
    updateHeld(equippable, id, valueOf(item));
    if (holdsDrink && !finished(id, valueOf(item))) {
        substances::Dose next = doseOf(id, valueOf(item));
        toll::holding(&next);
    }
    if (click && ready && empty && !substances::consuming() && GetTickCount() - heldSince > 500) {
        const Bottle* b = bottleOf(id);
        bool can = b && std::string(b->model) == "beer_can", internal = false;
        Object* slot = il::call(inventory, "get_equippedSlot");
        int one = -1;
        if (slot && toss::away(f, equippable, !can)) il::call(slot, "ChangeQuantity", {&one, &internal});
        return;
    }
    if (click && ready && !empty && GetTickCount() - heldSince > 250) drink(item, id);
}

static void menu() {
    static DWORD last;
    if (GetTickCount() - last < 150) return;
    last = GetTickCount();
    registerDrinks();
}

static void enter(const Frame&) { sinceItems = sinceShelf = 9, pressed = false; }

static void tick(const Frame& f) {
    hold(f);
    for (auto& o : takeOrders()) {
        std::string problem = serve(o);
        if (!problem.empty()) weapons::say(problem);
        sinceShelf = 9;
    }
    sinceItems += f.dt, sinceShelf += f.dt;
    if (barOpen() && sinceShelf > 0.5f) sinceShelf = 0, publish();
    if (!barOpen()) sinceShelf = 9;
    if (sinceItems < 0.5f) return;
    sinceItems = 0;
    registerDrinks();
    stockDrinks(weapons::contentOpen());
}

static void leave() {
    closeBar();
    holding = -1, holdsDrink = holdsEmpty = false;
    forgetShops();
}

static bool key(int vk) {
    if (vk != barKey || (holding < 0 && !demoOn)) return false;
    openBar(holding);
    return true;
}

static void prompt() {
    float age = (GetTickCount() - heldSince) / 1000.f;
    if ((holding < 0 && !holdsDrink && !holdsEmpty) || age > 5 || barOpen()) return;
    ImGuiIO& io = ImGui::GetIO();
    ui::G = servers::uiScale(io.DisplaySize.y);
    float alpha = std::min({1.f, age * 5, (5 - age) * 2});
    std::string text = holdsEmpty ? "Empty. Click to throw it away" : holdsDrink ? "Click to sip, hold to keep drinking" : "";
    if (holding >= 0) text += (text.empty() ? "" : "     ") + std::string(1, (char)barKey.load()) + " to mix";
    ImVec2 size = ui::measure(text.c_str(), 14);
    ImVec2 at{(io.DisplaySize.x - size.x) / 2, io.DisplaySize.y - 128 * ui::G};
    ImDrawList* d = ImGui::GetForegroundDrawList();
    d->AddText(ui::semi, ui::em(14), {at.x + ui::G, at.y + ui::G}, ui::tone(0, 0.7f * alpha), text.c_str());
    d->AddText(ui::semi, ui::em(14), at, ui::tone(0xFFFFFF, alpha), text.c_str());
}

static std::string demoGlass;
static int demoValue;

static void demoSwallow(const std::string& id) {
    if (id != demoGlass || finished(id, demoValue)) return;
    demoValue--;
    logf("drinks demo: a sip of %s, %d left", id.c_str(), unpackValue(demoValue).sips);
    if (finished(id, demoValue)) demoGlass.clear();
}

static void demoDrink() {
    if (!demoGlass.empty()) substances::consume(doseOf(demoGlass, demoValue), [id = demoGlass] { demoSwallow(id); });
}

static void demoTick() {
    static std::vector<int> left;
    if (left.empty())
        for (auto& b : bottles()) left.push_back(b.servings);
    for (auto& o : takeOrders()) {
        Result r = judge(o.mix);
        for (auto [bottle, amount] : o.used) left[bottle] = std::max(0, left[bottle] - amount);
        if (r.known && std::find(known.begin(), known.end(), r.recipe->id) == known.end()) known.push_back(r.recipe->id);
        logf("drinks demo: %s, quality %d, proof %d, value %d, %s", r.recipe->name, r.quality, r.proof, packValue(r), detail(r.recipe->id, packValue(r)).c_str());
        demoGlass = r.recipe->id, demoValue = packValue(r);
    }
    demoDrink();
    View v;
    char owned[8] = "63";
    GetEnvironmentVariableA("LEET_GLASSES", owned, sizeof owned);
    v.glasses = atoi(owned);
    for (int i = 0; i < (int)left.size(); i++)
        if (left[i] > 0) v.shelf.push_back({i, left[i]});
    v.known = known;
    show(std::move(v));
}

static void draw() {
    if (demoOn) demoTick();
    prompt();
    drawBar();
}

static void settings() {
    static const std::string letters = "NLOPUY";
    std::vector<std::string> names;
    for (char c : letters) names.push_back(std::string(1, c));
    int at = (int)letters.find((char)barKey.load());
    if (ui::gameDropdown("Open the drinks counter", names, at, 90) && at >= 0) barKey = letters[at], save();
    ui::hintText("Hold a bottle and press this key to mix. Click takes a sip, holding the button keeps drinking.");
}

static void demo() {
    char text[16] = "";
    GetEnvironmentVariableA("LEET_DRINKS", text, sizeof text);
    if (!*text || demoOn) return;
    demoOn = true;
    known = {"leet_mix_gin_tonic", "leet_mix_margarita", "leet_mix_old_fashioned", "leet_mix_screwdriver"};
    openBar(5);
    setBot(atoi(text));
}
}

extern const Module drinksModule;
const Module drinksModule{.name = "drinks", .load = drinks::load, .save = drinks::save, .menu = drinks::menu, .enter = drinks::enter, .tick = drinks::tick, .leave = drinks::leave, .draw = drinks::draw, .settings = drinks::settings, .covers = drinks::barOpen, .close = drinks::closeBar, .key = drinks::key, .demo = drinks::demo};
