#include "drugs_model.hpp"
#include "goods.hpp"
#include "il2cpp.hpp"
#include "inventory_slot.hpp"
#include "module.hpp"
#include "servers.hpp"
#include "style.hpp"
#include "use_models.hpp"
#include "use_play.hpp"
#include "use_stage.hpp"
#include "use_swig.hpp"
#include "use_treat.hpp"
#include "swig.hpp"
#include <atomic>

namespace use {
struct Order {
    substances::Dose dose;
    std::function<void()> taken;
    bool own = false;
};
struct Product {
    il::Held object;
    void* native = nullptr;
    substances::Dose dose;
    float delay = 0;
    bool dressed = false;
};
enum Block { Free, Soft, Hard };

static Play play;
static Tracker tracker;
static Tilt tilt;
static Order order;
static Swigger swigger;
static substances::Swallow swallow;
static Product product;
static substances::Dose following;
static il::Held camera;
static std::atomic<bool> busy{false};
static bool open, tilted, demoing;
static bool pressed[2];
static std::atomic<float> hint{0};
static float followDelay;
static int begunSlot = -1;

static Object* transformOf(Object* o) {
    Object* t = il::alive(o) ? il::call(o, "get_transform") : nullptr;
    return il::alive(t) ? t : nullptr;
}
static bool flag(Object* o, const char* getter) { return il::value(il::call(o, getter), false); }
static Object* inventoryOf() { return il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerInventory")); }
static int slotOf(Object* inventory) { return il::get<int>(inventory, "_equippedSlotIndex", -1); }
static Object* itemIn(Object* slot) { return slot ? il::call(slot, "get_ItemInstance") : nullptr; }

static std::vector<Object*> carried(Object* inventory) {
    std::vector<Object*> slots;
    if (!inventory) return slots;
    if (Object* first = slotOf(inventory) >= 0 ? il::call(inventory, "get_equippedSlot") : nullptr) slots.push_back(first);
    for (Object* slot : il::list(il::get<Object*>(inventory, "hotbarSlots", nullptr)))
        if (slot && (slots.empty() || slot != slots[0])) slots.push_back(slot);
    inv::backpack(slots);
    return slots;
}

static Object* slotWith(Object* inventory, const std::string& id) {
    for (Object* slot : carried(inventory))
        if (Object* item = itemIn(slot); item && inv::idOf(item) == id) return slot;
    return nullptr;
}

static int countOf(Object* inventory, const std::string& id) {
    int count = 0;
    for (Object* slot : carried(inventory))
        if (Object* item = itemIn(slot); item && inv::idOf(item) == id) count += il::value(il::call(slot, "get_Quantity"), 0);
    return count;
}

static void removeOne(Object* inventory, Object* slot) {
    bool internal = false, equipped = slotOf(inventory) >= 0 && slot == il::call(inventory, "get_equippedSlot");
    int gone = -1;
    il::call(slot, "ChangeQuantity", {&gone, &internal});
    if (equipped) il::call(inventory, "Reequip");
}

static void landed() {
    Order now = std::move(order);
    order = {};
    if (!now.own) return;
    Object* inventory = demoing ? nullptr : inventoryOf();
    Object* slot = inventory && !now.dose.item.empty() ? slotWith(inventory, now.dose.item) : nullptr;
    bool there = demoing || now.dose.item.empty() || slot;
    static bool told;
    if (!told || !there) told = true, logf("use: %s %s", now.dose.item.c_str(), there ? "taken" : "was gone, nothing taken");
    if (!there) return;
    if (now.taken) now.taken();
    else if (slot) removeOne(inventory, slot);
    if (!treat::plain(now.dose.item)) substances::hit(now.dose);
}

static bool overridden(Object* c) {
    for (const char* state : {"<transformOverriden>k__BackingField", "<FreeCamEnabled>k__BackingField", "<ViewingAvatar>k__BackingField"})
        if (il::get<bool>(c, state, false)) return true;
    return false;
}

static bool canLook(Object* c) { return il::get<bool>(c, "<CanLook>k__BackingField", false) && !overridden(c) && !il::get<Object*>(c, "focusRoutine", nullptr); }

static void cleanSaved(Object* c) {
    V ahead = turn(il::get<Q>(c, "cameraLocalRot_PriorOverride", Q{}), V{0, 0, 1});
    float pitch = -std::asin(std::clamp(ahead.y, -1.f, 1.f)) / turnsToRadians;
    il::write(c, "cameraLocalRot_PriorOverride", around(V{1, 0, 0}, tilt.angles({pitch, 0, 0}, {}).x));
}

static void lean(Object* c, V want) {
    if (overridden(c)) {
        if (tilted) cleanSaved(c);
        tilted = false;
        return tilt.forget();
    }
    Object* t = transformOf(c);
    if (!t) return;
    camera.set(c);
    V angles = tilt.angles(il::value(il::call(t, "get_localEulerAngles"), V{}), want);
    il::call(t, "set_localEulerAngles", {&angles});
    tilted = true;
}

static void straighten() {
    if (tilted && il::alive(camera.object)) lean(camera.object, {});
    tilted = false;
    tilt.forget();
}

static void finish(bool armsTaken) {
    hint = 0;
    play.stop();
    swigger.stop();
    swallow = {};
    straighten();
    stage::end(armsTaken);
    order = {};
    busy = tracker.active();
}

static bool holdsWeapon(Object* held) { return held && il::isA(held, il::cls("ScheduleOne.Equipping", "Equippable_AvatarViewmodel")); }

static Block blocked(const Frame& f, Object* held) {
    if (f.gun || holdsWeapon(held) || f.paused) return Hard;
    for (const char* state : {"get_IsInVehicle", "get_IsArrested", "get_IsUnconscious", "get_IsSleeping", "get_IsRagdolled"})
        if (flag(f.player, state)) return Hard;
    Object* health = il::get<Object*>(f.player, "Health", nullptr);
    if (il::alive(health) && !flag(health, "get_IsAlive")) return Hard;
    if (f.covered || flag(f.player, "get_IsTased") || flag(f.player, "get_IsSkating")) return Soft;
    if (!canLook(f.camera) || il::value(il::call(f.camera, "get_ActiveUIElementCount"), 0) > 0) return Soft;
    return Free;
}

static std::string trayFor() {
    std::vector<std::string> ids;
    for (Object* slot : carried(inventoryOf()))
        if (Object* item = itemIn(slot)) ids.push_back(inv::idOf(item));
    return goods::pickTray(ids, goods::chosenTray());
}

static bool begin(const substances::Dose& dose) {
    Look look = lookFor(dose);
    if (look.way == substances::Way::Snort && !demoing) look.tray = trayFor();
    drugs::Model model;
    bool known = !demoing && drugs::modelOf(dose.item, model);
    bool worn = known && wear(look, model.mesh, {model.r, model.g, model.b});
    if (!play.start(look)) return false;
    busy = pressed[0] = pressed[1] = true;
    begunSlot = demoing ? -1 : slotOf(inventoryOf());
    if (!demoing) stage::begin(play.look(), worn ? &model : nullptr);
    return true;
}

static int drugOf(Object* item) {
    auto kinds = il::list(il::get<Object*>(inv::definitionOf(item), "DrugTypes", nullptr));
    return kinds.empty() ? 0 : il::get<int>(kinds[0], "DrugType", 0);
}

static void quiet(Object* animation) {
    for (const char* event : {"onPrepareStart", "onPrepareCancel", "onConsume"}) il::setRef(animation, event, nullptr);
    float none = 0;
    Object* sound = il::get<Object*>(animation, "ConsumeSound", nullptr);
    if (il::alive(sound)) il::call(sound, "set_VolumeMultiplier", {&none});
}

static void learnProduct(Object* held) {
    Object* item = il::get<Object*>(held, "itemInstance", nullptr);
    Object* animation = il::get<Object*>(held, "consumeAnimation", nullptr);
    if (!item || !il::alive(animation)) return;
    product.object.set(held), product.native = il::nativePtr(held);
    std::string id = inv::idOf(item);
    const substances::Dose* known = substances::doseOf(id);
    product.dose = known ? *known : usual(drugOf(item), id);
    product.dose.item = id;
    product.dressed = supported(product.dose.way) && stage::hooked();
    float prepare = il::get<float>(animation, "<PrepareDuration>k__BackingField", 1.5f);
    if (product.dressed) {
        quiet(animation);
        il::write(animation, "<EffectsApplyDelay>k__BackingField", std::max(0.5f, clipFor(lookFor(product.dose)).hit - prepare));
    }
    product.delay = il::get<float>(animation, "<EffectsApplyDelay>k__BackingField", 0);
    static bool told;
    if (!told) logf("use: %s %s, effect after %.1f s", id.c_str(), product.dressed ? "gets the new animation" : "keeps the game's animation", prepare + product.delay);
    told = true;
}

static Object* productHeld(Object* held) {
    if (!held || !il::isA(held, il::cls("ScheduleOne.Product", "Product_Equippable"))) return nullptr;
    if (il::nativePtr(held) != product.native) product.native = nullptr;
    if (!product.native) learnProduct(held);
    return product.native ? held : nullptr;
}

static void follow(const Frame& f, Object* held, Block block) {
    Object* p = productHeld(held);
    if (!p) product.object.set(nullptr), product.native = nullptr;
    Tracker::Seen seen{p ? product.native : nullptr};
    if (p) seen.held = il::get<float>(p, "consumeTime", 0), seen.busy = il::get<bool>(p, "consumingInProgress", false);
    if (p && !tracker.active()) following = product.dose, followDelay = product.delay;
    bool wanted = tracker.active() || seen.held > 0 || seen.busy;
    seen.left = wanted ? countOf(f.inventory, following.item) : 0;
    auto event = tracker.see(seen, followDelay, f.dt);
    if (event == Tracker::Begin && product.dressed && block == Free) begin(following);
    if (event == Tracker::Cancel && !order.own) play.cancel();
    if (event == Tracker::Done) {
        static bool told;
        if (!told) told = true, logf("use: %s hits", following.item.c_str());
        substances::hit(following);
    }
    if (p && play.active() && !tracker.active()) il::write(p, "mouseUp", false);
    busy = play.active() || tracker.active();
}

static bool pushed(const Frame& f, int button) {
    bool now = f.focused && !f.covered && !f.paused && il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "GetButton", {&button}), false);
    bool edge = now && !pressed[button];
    pressed[button] = now;
    return edge;
}

static void shortenGameWait(Object* p) {
    Object *animation = il::get<Object*>(p, "consumeAnimation", nullptr), *routine = il::get<Object*>(p, "consumeRoutine", nullptr);
    if (!il::alive(animation) || !routine) return;
    float left = play.untilHit();
    bool ok = false;
    il::call(p, "StopCoroutine", {routine}, "Coroutine", &ok);
    if (!ok) return logf("use: the game's wait could not be shortened");
    il::write(p, "consumingInProgress", false);
    il::write(animation, "<EffectsApplyDelay>k__BackingField", left);
    il::call(p, "Consume");
    il::write(animation, "<EffectsApplyDelay>k__BackingField", product.delay);
    followDelay = tracker.waited() + left;
}

static void shortcuts(const Frame& f, Object* held) {
    bool skip = pushed(f, 0), stop = pushed(f, 1);
    bool early = play.preparing(), game = tracker.active(), waiting = game && held && il::get<bool>(held, "consumingInProgress", false);
    hint = early && (!game || waiting) ? 1.f : 0.f;
    if (!early || (game && !waiting)) return;
    if (stop) {
        if (game) il::call(f.inventory, "Reequip");
        return play.cancel();
    }
    if (skip && play.rush() && game) shortenGameWait(held);
}

static void advance(const Frame& f, Object* held, Block block) {
    bool switched = begunSlot != slotOf(f.inventory);
    if (block == Hard) return finish(holdsWeapon(held) || f.gun);
    if (block == Soft || switched) play.cancel();
    else shortcuts(f, held);
    Beat beat = play.step(f.dt);
    if (beat.hit) landed();
    if (beat.ended) return finish(false);
    if (!play.active()) return;
    if (play.lowering()) order = {};
    for (int i = 0; i < beat.soundCount; i++) stage::sound(beat.sounds[i]);
    play.aim(mouthFor(stage::tangent()));
    Scene s = play.scene();
    stage::show(s, play.look().mouth);
    stage::hide(il::call(f.inventory, "get_Equippable"));
    lean(f.camera, s.view);
}

static Look lookOf(const substances::Swallow& s) {
    using substances::Vessel;
    Look l = lookFor(s.dose);
    l.way = substances::Way::Drink;
    l.model = s.vessel == Vessel::Bottle ? Bottle : s.vessel == Vessel::Can ? Can : s.vessel == Vessel::Flask ? Liquor : s.vessel == Vessel::Shot ? ShotGlass : s.vessel == Vessel::Stem ? WineGlass : Tumbler;
    l.tint = V{float(s.colour >> 16 & 255), float(s.colour >> 8 & 255), float(s.colour & 255)} * (1 / 255.f);
    return l;
}

static void swallowed() {
    int left = swallow.take ? swallow.take() : -1;
    if (left < 0) return swigger.cancel();
    swigger.leftNow(left);
    substances::Dose dose = swallow.dose;
    dose.amount *= std::min(1 + 0.12f * (swigger.gulps() - 1), 1.6f);
    substances::hit(dose);
}

static void swig(const Frame& f, Object* held, Block block) {
    if (block == Hard) return finish(holdsWeapon(held) || f.gun);
    if (block == Soft || begunSlot != slotOf(f.inventory)) swigger.cancel();
    int primary = 0;
    bool down = f.focused && !f.covered && il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "GetButton", {&primary}), false);
    SwigBeat beat = swigger.step(f.dt, down);
    for (int i = 0; i < beat.soundCount; i++) stage::sound(beat.sounds[i]);
    if (beat.swallowed) swallowed();
    if (beat.ended) return finish(false);
    swigger.aim(mouthFor(stage::tangent()));
    Scene s = swigger.scene();
    stage::show(s, swigger.look().mouth);
    stage::hide(il::call(f.inventory, "get_Equippable"));
    lean(f.camera, s.view);
}

static void tick(const Frame& f) {
    if (!il::alive(f.player) || !il::alive(f.camera) || !il::alive(f.inventory)) return;
    static float next;
    if (f.seconds >= next || f.seconds < next - 5) next = f.seconds + 2, stage::prepare();
    Object* held = il::call(f.inventory, "get_Equippable");
    if (!il::alive(held)) held = nullptr;
    Block block = blocked(f, held);
    stage::eye(f.camera);
    open = block == Free && f.focused;
    follow(f, held, block);
    if (play.active()) advance(f, held, block);
    else if (swigger.active()) swig(f, held, block);
    busy = play.active() || swigger.active() || tracker.active();
}

static void leave() {
    finish(false);
    tracker.forget();
    product.object.set(nullptr), product.native = nullptr;
    camera.set(nullptr);
    stage::leave();
    open = busy = false;
}

static void draw() {
    static float shown;
    ImGuiIO& io = ImGui::GetIO();
    shown = std::clamp(shown + (hint > 0 ? 1.f : -1.f) * io.DeltaTime * 5, 0.f, 1.f);
    if (shown <= 0) return;
    ui::G = servers::uiScale(io.DisplaySize.y);
    const char* text = "Left click to skip     Right click to put it away";
    ImVec2 size = ui::measure(text, 14), at{(io.DisplaySize.x - size.x) / 2, io.DisplaySize.y - 128 * ui::G};
    ImDrawList* d = ImGui::GetForegroundDrawList();
    d->AddText(ui::semi, ui::em(14), {at.x + ui::G, at.y + ui::G}, ui::tone(0, 0.7f * shown), text);
    d->AddText(ui::semi, ui::em(14), at, ui::tone(0xFFFFFF, shown), text);
}

static void demo() {
    static DWORD last;
    DWORD now = GetTickCount();
    float dt = last ? (now - last) / 1000.f : 0;
    last = now, demoing = open = true;
    Beat beat = play.step(dt);
    if (beat.hit) landed();
    busy = play.active();
}
}

namespace substances {
bool consume(const Dose& dose, std::function<void()> taken) {
    using namespace use;
    if (!open || consuming() || !supported(dose.way)) return false;
    Object* inventory = demoing ? nullptr : inventoryOf();
    if (!demoing && (!inventory || (!dose.item.empty() && !slotWith(inventory, dose.item)))) return false;
    if (!begin(dose)) return false;
    order = {dose, std::move(taken), true};
    return true;
}
bool consuming() { return use::busy; }

bool drink(const Swallow& next) {
    using namespace use;
    if (!open || consuming() || next.left <= 0 || demoing) return false;
    swallow = next;
    swigger.start(lookOf(next), next.left, next.full, next.abv, next.sealed);
    busy = true;
    begunSlot = slotOf(inventoryOf());
    stage::begin(swigger.look(), nullptr);
    return true;
}
bool drinking() { return use::swigger.active(); }
}

extern const Module useModule;
const Module useModule = {
    .name = "Use",
    .tick = use::tick,
    .leave = use::leave,
    .draw = use::draw,
    .demo = use::demo,
};
