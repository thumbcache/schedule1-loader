#include "npcs_internal.hpp"

namespace npcs {
struct Goods { Object *slot = nullptr, *item = nullptr; std::string name; int price = 0; };

static float regular(int bought) { return 0.8f + 0.02f * std::min(bought, 10); }

static int priceOf(Object* item, Object* definition, float factor) {
    int units = il::value(il::call(item, "get_Amount"), 0);
    float each = il::get(definition, "MarketValue", 0.f);
    if (units < 1 || units > 5 || !(each > 0) || each > 10000) return 0;
    return (int)std::lround(each * units * factor);
}

static Goods goodsFor(float factor) {
    Object* inventory = il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerInventory"));
    Class* product = il::cls("ScheduleOne.Product", "ProductItemInstance");
    for (Object* slot : il::list(inventory ? il::get<Object*>(inventory, "hotbarSlots", nullptr) : nullptr)) {
        Object* item = slot ? il::call(slot, "get_ItemInstance") : nullptr;
        if (!item || !il::isA(item, product) || il::text(il::get<Object*>(item, "PackagingID", nullptr)).empty()) continue;
        if (il::value(il::call(slot, "get_IsRemovalLocked"), true)) continue;
        Object* definition = il::call(item, "get_Definition");
        int price = il::alive(definition) ? priceOf(item, definition, factor) : 0;
        if (price > 0) return {slot, item, il::text(il::call(item, "get_Name")), price};
    }
    return {};
}

static bool takeOne(Object* slot) {
    int before = il::value(il::call(slot, "get_Quantity"), 0), less = -1;
    if (before < 1) return false;
    bool internal = false;
    il::call(slot, "ChangeQuantity", {&less, &internal});
    return il::value(il::call(slot, "get_Quantity"), before) == before - 1;
}

static bool sell(const std::string& name, int price, float factor) {
    Object* bank = il::singleton(il::cls("ScheduleOne.Money", "MoneyManager"));
    Goods goods = goodsFor(factor);
    if (!bank || !goods.slot || goods.name != name || goods.price != price || !takeOne(goods.slot)) return false;
    float pay = (float)price;
    bool yes = true;
    il::call(bank, "ChangeCashBalance", {&pay, &yes, &yes});
    return true;
}

static void close(Id id, const std::string& name, int price) {
    Person* p = find(id);
    if (!p || p->named < 0) return;
    const Named& n = cast()[p->named];
    Memory& m = memoryOf(n);
    if (m.lastBuy == today() || !sell(name, price, regular(m.bought))) return void(answer(*p, "Hm. No. Something's changed. Forget it."));
    m.bought++, m.lastBuy = today();
    remember();
    logf("npcs: %s bought one %s for %d", n.id, name.c_str(), price);
    answer(*p, n.thanks);
}

void askToBuy(Id id) {
    Person* p = find(id);
    if (!p || p->named < 0) return;
    const Named& n = cast()[p->named];
    const Memory& m = memoryOf(n);
    if (m.lastBuy == today()) return answer(*p, n.enough);
    Goods goods = goodsFor(regular(m.bought));
    if (!goods.slot) return answer(*p, std::string(n.wants) + " Bring me something packed, and keep it handy.");
    std::string offer = std::string(n.wants) + " $" + std::to_string(goods.price) + " for one " + goods.name + "?";
    p->asked = now;
    talk(id, offer, {{"Deal.", [id, name = goods.name, price = goods.price] { close(id, name, price); }}, {"Not today.", {}}});
}

Sale saleFor(float factor) {
    Goods goods = goodsFor(factor);
    return {goods.name, goods.price};
}
bool sellOne(const Sale& sale, float factor) { return sale.price > 0 && sell(sale.name, sale.price, factor); }
}
