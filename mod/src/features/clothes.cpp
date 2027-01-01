#include "clothes.hpp"
#include "camera_options.hpp"
#include "character.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "inventory_slot.hpp"
#include "module.hpp"
#include "servers.hpp"
#include "style.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>

namespace clothes {
namespace fs = std::filesystem;
enum class Stage { Away, InShop, Leaving, Trying, Returning };

static std::atomic<bool> on{true}, dirty{false}, trying{false}, offered{false}, asked{false}, demoOnly{false};
static std::atomic<int> keyCode{'T'};
static std::mutex lock;
static std::shared_ptr<const View> shared = std::make_shared<View>();
static std::vector<Order>& orders = *new std::vector<Order>;
static Pose posed;

static Stage stage = Stage::Away;
static il::Held shop;
static View& now = *new View;
static Pieces &worn = *new Pieces, &buying = *new Pieces;
static character::Look& look = *new character::Look;
static float waited;

std::shared_ptr<const View> view() {
    std::lock_guard g(lock);
    return shared;
}
void ask(const Order& order) {
    std::lock_guard g(lock);
    orders.push_back(order);
}
Pose pose() {
    std::lock_guard g(lock);
    return posed;
}
void setPose(Pose p) {
    std::lock_guard g(lock);
    posed = p;
}
static void publish() {
    auto fresh = std::make_shared<const View>(now);
    std::lock_guard g(lock);
    shared = fresh;
}

static fs::path file() { return fs::path(gameDir()) / L"leet-clothes.ini"; }
static void load() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);) {
        if (line.rfind("on=", 0) == 0) on = line == "on=1";
        if (line.rfind("key=", 0) == 0) keyCode = std::clamp(std::atoi(line.c_str() + 4), 0, 254);
    }
}
static void save() { std::ofstream(file()) << "on=" << on << "\nkey=" << keyCode << '\n'; }

static bool isOpen(Object* s) { return il::alive(s) && il::value(il::call(s, "get_IsOpen"), false); }
static Object* openShop() {
    Object* all = nullptr;
    Class* kind = il::cls("ScheduleOne.UI.Shop", "ClothingShopInterface");
    il::getStatic(il::cls("ScheduleOne.UI.Shop", "ShopInterface"), "AllShops", &all);
    for (Object* s : il::list(all))
        if (il::alive(s) && il::isA(s, kind) && isOpen(s)) return s;
    return nullptr;
}
static bool searching() {
    Object* events = il::callStatic(il::cls("UnityEngine.EventSystems", "EventSystem"), "get_current");
    Object* chosen = il::alive(events) ? il::call(events, "get_currentSelectedGameObject") : nullptr;
    Object* field = il::alive(chosen) ? il::call(chosen, "GetComponent", {il::typeOf(il::cls("TMPro", "TMP_InputField"))}, "Type") : nullptr;
    return il::alive(field) && il::value(il::call(field, "get_isFocused"), true);
}
static bool typing() { return il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_IsTyping"), true) || searching(); }
static bool free() {
    Object* state = il::callStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "get_LocalPlayerState");
    return state && il::value(il::call(state, "get_IsActive"), false);
}
static float cash() {
    Object* bank = il::singleton(il::cls("ScheduleOne.Money", "MoneyManager"));
    return bank ? il::value(il::call(bank, "get_cashBalance"), 0.f) : 0;
}

static std::vector<Object*> listings() { return il::alive(shop.object) ? il::list(il::get<Object*>(shop.object, "Listings", nullptr)) : std::vector<Object*>{}; }
static Object* itemOf(Object* listing) {
    Object* item = listing ? il::get<Object*>(listing, "Item", nullptr) : nullptr;
    return il::alive(item) && il::isA(item, il::cls("ScheduleOne.Clothing", "ClothingDefinition")) ? item : nullptr;
}
static std::string idOf(Object* item) { return il::text(il::get<Object*>(item, "_id", nullptr)); }
static Object* listingOf(const std::string& id) {
    for (Object* l : listings())
        if (Object* item = itemOf(l); item && idOf(item) == id && il::value(il::call(l, "ShouldShow"), false)) return l;
    return nullptr;
}
static bool stocked(Object* listing) { return !il::get<bool>(listing, "LimitedStock", false) || il::value(il::call(listing, "get_CurrentStockMinusCart"), 0) > 0; }
static bool sellable(Object* listing, Object* item) { return il::value(il::call(item, "get_IsUnlocked"), false) && stocked(listing); }

static std::vector<int> numbers(Object* list) {
    if (!list) return {};
    char* items = *(char**)((char*)list + 0x10);
    int size = *(int*)((char*)list + 0x18);
    return items && size > 0 && size < 32 ? std::vector<int>((int*)(items + 0x20), (int*)(items + 0x20) + size) : std::vector<int>{};
}

static Thing read(Object* listing, Object* item) {
    Thing t;
    t.id = idOf(item), t.name = il::text(il::call(item, "get_Name")), t.icon = inv::iconOf(nullptr, item);
    t.part = il::get<int>(item, "Slot", 0), t.price = il::value(il::call(listing, "get_Price"), 0.f);
    t.colourable = il::get<bool>(item, "Colorable", false), t.colour = il::get<int>(item, "DefaultColor", 0);
    t.sold = sellable(listing, item);
    t.blocks = numbers(il::get<Object*>(item, "SlotsToBlock", nullptr));
    return t;
}

static std::vector<Shade> shades() {
    std::vector<Shade> out;
    Class* names = il::cls("ScheduleOne.Clothing", "ClothingColorExtensions");
    struct Colour { float r, g, b, a; };
    for (int i = 0; i < outfits::colourCount; i++) {
        Colour c = il::value(il::callStatic(names, "GetActualColor", {&i}), Colour{1, 1, 1, 1});
        out.push_back({il::text(il::callStatic(names, "GetLabel", {&i})), c.r, c.g, c.b});
    }
    return out;
}

static bool gather() {
    now = {};
    for (Object* l : listings())
        if (Object* item = itemOf(l); item && il::value(il::call(l, "ShouldShow"), false)) now.all.push_back(read(l, item));
    std::stable_sort(now.all.begin(), now.all.end(), [](const Thing& a, const Thing& b) { return a.price < b.price; });
    now.shades = shades(), now.cash = cash();
    logf("clothes: the fitting room has %d pieces", (int)now.all.size());
    return !now.all.empty();
}

static void wear() {
    outfits::tryPieces(dressed(now.all, worn, now.tried));
    publish();
}

static void giveUp(const char* why) {
    logf("clothes: %s", why);
    trying = false, stage = Stage::Away, waited = 0;
    buying.clear(), now = {}, shop.set(nullptr);
}

static void inShop(Object* found) {
    if (!found) return void(stage = Stage::Away);
    if (!asked.exchange(false)) return;
    shop.set(found), worn.clear(), buying.clear();
    if (!gather() || !outfits::wornPieces(worn)) return weapons::say("The fitting room is not ready yet."), giveUp("the fitting room could not read the shop");
    il::call(found, "Close");
    stage = Stage::Leaving, waited = 0;
}

static void leaving(const Frame& f) {
    if ((waited += f.dt) < 0.3f) return;
    if (free() && character::ownLook(f.player, look) && character::studioOpen(f.player, f.camera)) {
        setPose({}), wear();
        stage = Stage::Trying, trying = true;
        return;
    }
    if (waited < 2) return;
    weapons::say("The fitting room could not be opened.");
    stage = Stage::Returning, waited = 0;
}

static void goBack(const Frame& f, bool buy) {
    buying = buy ? toBuy(now.all, now.tried) : Pieces{};
    trying = false;
    outfits::endTrial();
    character::studioClose(f.camera);
    stage = Stage::Returning, waited = 0;
}

static void obey(const Frame& f) {
    std::vector<Order> all;
    {
        std::lock_guard g(lock);
        all.swap(orders);
    }
    for (auto& o : all) {
        if (stage != Stage::Trying) return;
        if (o.act == Act::Toggle) toggle(now.all, now.tried, o.id), now.last = wearing(now.tried, o.id) ? o.id : "", wear();
        if (o.act == Act::Paint && paint(now.all, now.tried, o.id, o.colour)) wear();
        if (o.act == Act::Bare) now.tried.clear(), now.last.clear(), wear();
        if (o.act == Act::Back || o.act == Act::Cart) goBack(f, o.act == Act::Cart);
    }
}

static void fitting(const Frame& f) {
    if (character::studioLost()) {
        outfits::endTrial();
        character::studioClose(f.camera, true);
        return giveUp("the fitting room closed because the game opened something else");
    }
    Pose p = pose();
    character::studioTick(f.player, f.camera, look, 1, {p.turn, p.zoom, true}, f.dt);
    obey(f);
}

static bool addToCart(const outfits::Piece& p) {
    Object *listing = listingOf(p.id), *cart = il::get<Object*>(shop.object, "Cart", nullptr);
    Object* item = itemOf(listing);
    if (!item || !il::alive(cart) || !sellable(listing, item)) return false;
    bool ok = false;
    int one = 1, colour = p.colour;
    if (colour < 0) return il::call(cart, "AddItem", {listing, &one}, nullptr, &ok), ok;
    il::setRef(shop.object, "_selectedListing", listing);
    il::call(shop.object, "ColorPicked", {&colour}, nullptr, &ok);
    return ok;
}

static void returning(const Frame& f) {
    if ((waited += f.dt) < 0.3f) return;
    if (!il::alive(shop.object) || waited > 3) return giveUp("the shop did not open again");
    if (!isOpen(shop.object)) {
        if (free()) il::call(shop.object, "Open");
        return;
    }
    int added = 0;
    for (auto& p : buying) added += addToCart(p);
    if (added) logf("clothes: %d of %d pieces put in the cart", added, (int)buying.size());
    if (added < (int)buying.size()) weapons::say("Some pieces could not be put in the cart.");
    buying.clear(), now = {}, shop.set(nullptr);
    stage = Stage::InShop;
}

static void tick(const Frame& f) {
    if (dirty.exchange(false)) save();
    if (!il::alive(f.player)) return;
    if (stage == Stage::Leaving) leaving(f);
    else if (stage == Stage::Trying) fitting(f);
    else if (stage == Stage::Returning) returning(f);
    else {
        Object* found = on && weapons::contentOpen() ? openShop() : nullptr;
        if (found) stage = Stage::InShop;
        offered = found && !typing() && !il::value(il::call(il::get<Object*>(found, "ColorPicker", nullptr), "get_IsOpen"), false);
        if (stage == Stage::InShop) inShop(found);
        if (!found) asked = false;
        return;
    }
    offered = false;
}

static void leave() {
    trying = offered = asked = false;
    if (stage == Stage::Trying) character::studioClose(nullptr), outfits::endTrial();
    stage = Stage::Away, waited = 0;
    now = {}, worn.clear(), buying.clear(), shop.set(nullptr);
    std::lock_guard g(lock);
    orders.clear();
}
static void enter(const Frame&) { leave(); }

static bool covers() { return trying; }
static void close() {
    if (demoOnly) trying = false;
    else ask({Act::Back, "", 0});
}

static bool key(int vk) {
    if (!vk || vk != keyCode || !offered) return false;
    return asked = true;
}

static std::string keyText() {
    char name[32] = "";
    int vk = keyCode;
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, (char)vk);
    GetKeyNameTextA((LONG)(MapVirtualKeyA((UINT)vk, 0) << 16), name, sizeof name);
    return *name ? name : "Key";
}

static void draw() {
    ui::G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    if (offered) drawHint(keyText());
    if (trying) drawRoom(demoOnly);
}

static void settings() {
    bool value = on;
    if (ui::gameTick("Fitting room in the clothing shop", value)) on = value, dirty = true;
    if (camera::keyRow("Try clothes on", keyCode)) dirty = true;
    ui::hintText("Press the key while the clothing shop is open. What you like goes into the shop's cart and you pay there as always.");
}

static void demo() {
    char text[16] = "";
    GetEnvironmentVariableA("LEET_CLOTHES", text, sizeof text);
    static bool begun;
    if (!*text || begun) return;
    begun = demoOnly = true;
    if (std::string(text) == "hint") return void(offered = true);
    const char* tops[] = {"T-Shirt", "Button Up", "Flannel Shirt", "Hoodie", "Sweatshirt", "Striped T-Shirt", "Baseball T-Shirt", "Camo T-Shirt", "Denim Jacket", "Varsity Jacket", "Field Jacket", "Blazer", "Vest"};
    for (int i = 0; i < (int)std::size(tops); i++) now.all.push_back({tops[i], tops[i], "", i < 8 ? outfits::Top : outfits::Outerwear, 35.f + 15 * (float)i, i % 3 != 2, i != 9, 3, {}});
    now.all.push_back({"cap", "Cap", "", outfits::Head, 45, true, true, 4, {}});
    for (int i = 0; i < outfits::colourCount; i++) now.shades.push_back({"Colour", (float)(i % 3) / 2, (float)(i / 3 % 3) / 2, (float)(i / 9) / 2});
    for (const char* id : {"cap", "Hoodie", "Denim Jacket"}) toggle(now.all, now.tried, id);
    now.last = "Hoodie", now.cash = 640, trying = true;
    publish();
}
}

extern const Module clothesModule;
const Module clothesModule{.name = "Fitting room", .load = clothes::load, .save = clothes::save, .enter = clothes::enter, .tick = clothes::tick, .leave = clothes::leave, .draw = clothes::draw, .settings = clothes::settings, .covers = clothes::covers, .close = clothes::close, .key = clothes::key, .demo = clothes::demo};
