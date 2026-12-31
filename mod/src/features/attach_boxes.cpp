#include "attach_boxes.hpp"
#include "attach_ammo.hpp"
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
#include <mutex>

namespace attach::boxed {
static std::mutex lock;
static std::string hint, said;
static DWORD saidAt;
static bool pressed;
static float again;

struct Counter { void* native = nullptr; std::vector<il::Held> listings; std::vector<std::string> ids; };
static Counter counter;

static void show(const std::string& text) {
    std::lock_guard g(lock);
    hint = text;
}
static void tell(const std::string& text) {
    std::lock_guard g(lock);
    said = text, saidAt = GetTickCount();
}

static Object* itemIn(Object* slot) { return slot ? il::call(slot, "get_ItemInstance") : nullptr; }

static bool load(Object* slot, const Box& box, const Fill& f) {
    bool internal = false, ok = false;
    int count = box.each > 1 ? 1 : f.makeRounds;
    if (f.onStack) return il::call(slot, "ChangeQuantity", {&count, &internal}, nullptr, &ok), ok;
    Object* def = weapons::findDefinition(box.ammo);
    Object* item = def ? il::call(def, "GetDefaultInstance", {&count}) : nullptr;
    if (!item) return false;
    if (box.each > 1) il::write(item, "Value", f.makeRounds);
    il::call(slot, "SetStoredItem", {item, &internal}, nullptr, &ok);
    return ok && weapons::idOf(itemIn(slot)) == box.ammo;
}

static void setRounds(Object* slot, int value) {
    Object* item = itemIn(slot);
    if (item) il::call(item, "SetValue", {&value});
}

static void use(const Frame& f, int at, const Box& box) {
    auto all = il::list(il::get<Object*>(f.inventory, "hotbarSlots", nullptr));
    inv::backpack(all, true);
    auto bags = stacksIn(all);
    Fill plan = fill(bags, at);
    if (!plan.any()) return tell(plan.problem);
    if (plan.makeIn >= 0 && !load(all[plan.makeIn], box, plan)) return tell("That did not work, nothing was used");
    int left = bags[at].value - plan.used, gone = -1;
    bool internal = false;
    left > 0 ? setRounds(all[at], left) : void(il::call(all[at], "ChangeQuantity", {&gone, &internal}));
    for (auto& c : plan.refills) setRounds(all[c.slot], c.to.value);
    inv::carriedChanged();
    std::string what = plan.refills.empty() ? "Loaded " + std::to_string(plan.used) : "Filled your " + std::string(box.filled) + " with " + std::to_string(plan.used);
    tell(what + (plan.used == 1 ? " round, " : " rounds, ") + std::to_string(left) + " left");
    static bool told;
    if (!told) told = true, logf("attach: %s gave %d, %d left", box.id, plan.used, left);
}

static bool handsFree(const Frame& f) {
    if (f.covered || f.paused || !f.focused || !weapons::contentOpen()) return false;
    return !il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_IsTyping"), true) && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 1) == 0;
}

static bool clicked(const Frame& f) {
    int primary = 0;
    bool now = il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "GetButton", {&primary}), false), first = now && !pressed;
    pressed = now;
    if (first) return again = 0.6f, true;
    if (!now || (again -= f.dt) > 0) return false;
    return again = 0.35f, true;
}

static void hold(const Frame& f) {
    int at = il::alive(f.inventory) ? il::get<int>(f.inventory, "_equippedSlotIndex", -1) : -1;
    Object* item = at >= 0 && !f.gun ? il::call(f.inventory, "get_EquippedItem") : nullptr;
    const Box* box = item ? boxOf(weapons::idOf(item)) : nullptr;
    if (!box || !handsFree(f)) return pressed = true, show("");
    int left = il::get<int>(item, "Value", 0);
    show(box->each > 1 ? "Click to fill " + std::string(box->filled) + ", " + std::to_string(left) + " rounds left" : "Click to take shells, " + std::to_string(left) + " left");
    if (clicked(f)) use(f, at, *box);
}

static void clear() {
    for (auto& l : counter.listings) l.set(nullptr);
    counter = {};
}

static void sell(bool open) {
    Object* dealer = weapons::armsDealer();
    if (!dealer || !il::get<bool>(dealer, "_listingUICreated", false)) return;
    if (il::nativePtr(dealer) != counter.native) clear(), counter.native = il::nativePtr(dealer), counter.listings.reserve(parts().size() + boxes().size());
    for (auto& l : counter.listings) il::write(l.object, "ConditionalVisibility", !open);
    Object* listings = il::get<Object*>(dealer, "Listings", nullptr);
    if (!open || !listings) return;
    auto add = [&](const std::string& id, const char* name) {
        if (std::find(counter.ids.begin(), counter.ids.end(), id) != counter.ids.end()) return;
        Object* def = weapons::findDefinition(id);
        Object* hiddenBy = def ? il::create(il::cls("ScheduleOne.Variables", "BoolVariable")) : nullptr;
        if (!hiddenBy) return;
        counter.ids.push_back(id);
        Object* listing = weapons::makeListing(dealer, listings, hiddenBy, def, name);
        if (listing) counter.listings.emplace_back().set(listing), il::write(listing, "ConditionalVisibility", false);
        logf("attach: %s at the arms dealer %s", id.c_str(), listing ? "ok" : "failed");
    };
    for (auto& p : parts())
        if (!p.rare && p.slot != Finish) add(p.id, p.name);
    for (auto& b : boxes()) add(b.id, b.name);
}

void tick(const ::Frame& f) {
    static float wait;
    hold(f);
    if ((wait += f.dt) < 0.5f) return;
    wait = 0;
    static bool opened;
    bool open = weapons::contentOpen();
    if (open || opened) sell(open);
    opened = open;
}

void leave() {
    clear();
    show("");
    pressed = true;
}

static void line(const std::string& text, float height, float alpha) {
    ImGuiIO& io = ImGui::GetIO();
    ImVec2 size = ui::measure(text.c_str(), 14), at{(io.DisplaySize.x - size.x) / 2, io.DisplaySize.y * height};
    ImDrawList* d = ImGui::GetForegroundDrawList();
    d->AddText(ui::semi, ui::em(14), {at.x + ui::G, at.y + ui::G}, ui::tone(0, 0.7f * alpha), text.c_str());
    d->AddText(ui::semi, ui::em(14), at, ui::tone(0xFFFFFF, alpha), text.c_str());
}

void draw() {
    std::string now, last;
    DWORD at;
    {
        std::lock_guard g(lock);
        now = hint, last = said, at = saidAt;
    }
    if (now.empty()) return;
    ui::G = servers::uiScale(ImGui::GetIO().DisplaySize.y);
    line(now, 0.6f, 1);
    float age = (GetTickCount() - at) / 1000.f;
    if (!last.empty() && age < 2.5f) line(last, 0.63f, std::min(1.f, (2.5f - age) * 2));
}
}
