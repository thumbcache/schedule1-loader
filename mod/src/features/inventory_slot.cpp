#include "inventory_slot.hpp"
#include "drinks.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>

namespace inv {
Item keep(Object* object) {
    if (!object) return nullptr;
    void* handle = il::pin(object);
    return Item(object, [handle](void*) { il::unpin(handle); });
}

static Class* cCash() { return il::cls("ScheduleOne.ItemFramework", "CashInstance"); }
static Class* cQuality() { return il::cls("ScheduleOne.ItemFramework", "QualityItemInstance"); }
static Class* cProduct() { return il::cls("ScheduleOne.Product", "ProductItemInstance"); }
static Class* cInteger() { return il::cls("ScheduleOne.ItemFramework", "IntegerItemInstance"); }
static Class* cClothing() { return il::cls("ScheduleOne.Clothing", "ClothingInstance"); }

int countOf(Object* item) { return item ? il::get<int>(item, "<Quantity>k__BackingField", 0) : 0; }
bool isCash(Object* item) { return il::isA(item, cCash()); }
float cashOf(Object* item) { return isCash(item) ? il::get<float>(item, "<Balance>k__BackingField", 0.f) : 0; }
Object* definitionOf(Object* item) { return item ? il::get<Object*>(item, "_definition", nullptr) : nullptr; }

std::string idOf(Object* item) {
    Object* def = definitionOf(item);
    return def ? il::text(il::get<Object*>(def, "_id", nullptr)) : "";
}

struct Known { il::Held definition; DWORD at = 0; };
static std::map<std::string, Known>& definitions = *new std::map<std::string, Known>;

Object* definitionById(const std::string& id) {
    auto& known = definitions[id];
    if (il::alive(known.definition.object)) return known.definition.object;
    if (known.at && GetTickCount() - known.at < 5000) return nullptr;
    known.at = GetTickCount();
    bool warn = false;
    Object* def = il::call(il::singleton(il::cls("ScheduleOne", "Registry")), "_GetItem", {il::str(id), &warn});
    known.definition.set(il::alive(def) ? def : nullptr);
    return known.definition.object;
}

void forgetDefinitions() {
    for (auto& [id, known] : definitions) known.definition.set(nullptr);
    definitions.clear();
}

static std::string packaging(Object* item) { return il::isA(item, cProduct()) ? il::text(il::get<Object*>(item, "PackagingID", nullptr)) : ""; }

std::string keyOf(Object* item) {
    if (!item) return "";
    std::string key = idOf(item);
    if (il::isA(item, cQuality())) key += "|q" + std::to_string(il::get<int>(item, "Quality", 0)) + "|" + packaging(item);
    if (il::isA(item, cInteger())) key += "|v" + std::to_string(il::get<int>(item, "Value", 0));
    if (il::isA(item, cClothing())) key += "|c" + std::to_string(il::get<int>(item, "Color", 0));
    return key;
}

std::string iconOf(Object* item, Object* definition) {
    std::string id = item ? idOf(item) + "|" + packaging(item) : il::text(il::get<Object*>(definition, "_id", nullptr)) + "|";
    if (icons::known(id)) return id;
    Object* sprite = item ? il::call(item, "get_Icon") : il::get<Object*>(definition, "_icon", nullptr);
    Object* texture = il::alive(sprite) ? il::call(sprite, "get_texture") : nullptr;
    if (!il::alive(texture)) return id;
    struct Rect { float x, y, w, h; } rect{};
    static auto native = (void* (*)(Object*))il::engine("UnityEngine.Texture::GetNativeTexturePtr");
    static auto area = (void (*)(Object*, Rect*))il::engine("UnityEngine.Sprite::GetTextureRect_Injected");
    float w = (float)il::value(il::call(texture, "get_width"), 0), h = (float)il::value(il::call(texture, "get_height"), 0);
    if (area) area(sprite, &rect);
    if (rect.w < 1 || rect.h < 1) rect = {0, 0, w, h};
    if (native && w > 0 && h > 0) icons::offer(id, native(texture), {rect.x / w, (rect.y + rect.h) / h}, {(rect.x + rect.w) / w, rect.y / h});
    return id;
}

Cell cellOf(Object* item) {
    static const char* cats[] = {"Product", "Packaging", "Agriculture", "Tools", "Furniture", "Lighting", "Cash",
                                 "Consumable", "Equipment", "Ingredient", "Decoration", "Clothing", "Storage"};
    Cell c;
    if (!item) return c;
    Object* def = definitionOf(item);
    c.key = keyOf(item);
    c.count = countOf(item);
    c.name = il::text(il::call(item, "get_Name"));
    if (c.name.empty()) c.name = idOf(item);
    int cat = def ? il::get<int>(def, "Category", -1) : -1;
    c.category = cat >= 0 && cat < (int)std::size(cats) ? cats[cat] : "Other";
    c.limit = il::value(il::call(item, "get_StackLimit"), 1);
    c.value = il::value(il::call(item, "GetMonetaryValue"), 0.f);
    if (il::isA(item, cQuality())) c.grade = std::clamp(il::get<int>(item, "Quality", 0), 0, 4);
    if (std::string pack = packaging(item); !pack.empty())
        if (Object* box = definitionById(pack)) c.detail = "Packed in " + il::text(il::call(box, "get_Name"));
    if (il::isA(item, cInteger())) c.detail = "Loaded " + std::to_string(il::get<int>(item, "Value", 0));
    if (std::string own = drinks::detail(idOf(item), il::get<int>(item, "Value", 0)); !own.empty()) c.detail = own;
    if (isCash(item)) c.cash = cashOf(item), c.frozen = true;
    c.icon = iconOf(item, def);
    return c;
}

Object* GameSlot::item() const { return slot.object ? il::get<Object*>(slot.object, "<ItemInstance>k__BackingField", nullptr) : nullptr; }
Item GameSlot::held() const { return keep(item()); }
int GameSlot::count() const { return countOf(item()); }
int GameSlot::limit(const Item& i) const { return std::max(1, il::value(il::call((Object*)i.get(), "get_StackLimit"), 1)); }

static bool locked(Object* slot) { return il::get<Object*>(slot, "<ActiveLock>k__BackingField", nullptr) != nullptr; }

static std::map<Object*, std::chrono::steady_clock::time_point>& recent = *new std::map<Object*, std::chrono::steady_clock::time_point>;

void GameSlot::expectEcho() {
    auto now = std::chrono::steady_clock::now();
    std::erase_if(recent, [&](auto& r) { return now - r.second > std::chrono::seconds(1); });
    echoes = true, settling = recent.count(slot.object) > 0;
}
void GameSlot::touched() {
    if (echoes) recent[slot.object] = std::chrono::steady_clock::now();
}

bool GameSlot::canGive() const {
    return !settling && slot.object && !locked(slot.object) && !il::get<bool>(slot.object, "<IsRemovalLocked>k__BackingField", true) && !isCash(item());
}
bool GameSlot::canTake() const { return !settling && slot.object && !locked(slot.object) && !il::get<bool>(slot.object, "<IsAddLocked>k__BackingField", true); }

bool GameSlot::allows(const Item& i) const {
    Object* o = (Object*)i.get();
    return !isCash(o) && il::value(il::call(slot.object, "DoesItemMatchHardFilters", {o}), false) && il::value(il::call(slot.object, "DoesItemMatchPlayerFilters", {o}), false);
}

bool GameSlot::stacks(const Item& i) const {
    bool amounts = false;
    Object* mine = item();
    return mine && mine != i.get() && keyOf(mine) == keyOf((Object*)i.get()) && il::value(il::call(mine, "CanStackWith", {i.get(), &amounts}, "ItemInstance"), false);
}

Item GameSlot::copy(const Item& i, int amount) const { return keep(il::call((Object*)i.get(), "GetCopy", {&amount})); }

void GameSlot::put(const Item& i) {
    touched();
    bool internal = false;
    il::call(slot.object, "SetStoredItem", {i.get(), &internal});
}
void GameSlot::change(int by) {
    touched();
    bool internal = false;
    if (by) il::call(slot.object, "ChangeQuantity", {&by, &internal});
}
void GameSlot::clear() {
    touched();
    bool internal = false;
    il::call(slot.object, "ClearStoredInstance", {&internal});
}

static bool changeCash(GameSlot& slot, float by) {
    Object* cash = slot.item();
    float before = cashOf(cash);
    il::call(cash, "ChangeBalance", {&by});
    if (cashOf(cash) == before) return false;
    il::call(slot.slot.object, "ReplicateStoredInstance");
    return true;
}

float takeCash(GameSlot& slot, bool half) {
    float all = cashOf(slot.item()), amount = half ? std::min(all, std::ceil(all / 2)) : all;
    if (amount <= 0 || locked(slot.slot.object) || il::get<bool>(slot.slot.object, "<IsRemovalLocked>k__BackingField", true)) return 0;
    if (amount < all) return changeCash(slot, -amount) ? amount : 0;
    slot.clear();
    return slot.item() ? 0 : amount;
}

float putCash(GameSlot& slot, float amount) {
    if (amount <= 0 || !slot.canTake()) return 0;
    if (slot.item()) return isCash(slot.item()) && changeCash(slot, amount) ? amount : 0;
    int one = 1;
    bool keepEmpty = false;
    Item cash = keep(il::call(definitionById("cash"), "GetDefaultInstance", {&one}));
    Object* object = (Object*)cash.get();
    if (!isCash(object) || !il::value(il::call(slot.slot.object, "DoesItemMatchHardFilters", {object}), false) || !il::value(il::call(slot.slot.object, "DoesItemMatchPlayerFilters", {object}), false)) return 0;
    il::call(object, "SetBalance", {&amount, &keepEmpty});
    if (cashOf(object) != amount) return 0;
    slot.put(cash);
    return cashOf(slot.item()) == amount ? amount : 0;
}
std::string GameSlot::key() const { return keyOf(item()); }
std::string GameSlot::id() const { return idOf(item()); }

std::string GameSlot::order() const {
    Object* i = item();
    Object* def = definitionOf(i);
    char front[32];
    snprintf(front, sizeof front, "%02d", def ? il::get<int>(def, "Category", 99) : 99);
    return front + il::text(il::call(i, "get_Name")) + "|" + keyOf(i);
}
}
