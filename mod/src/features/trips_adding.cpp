#include "trips_adding.hpp"
#include "trips.hpp"
#include "trips_stack.hpp"
#include "il2cpp.hpp"
#include <algorithm>
#include <cmath>
#include <deque>
#include <utility>

namespace trips::adding {
struct Color { float r, g, b, a; };
using Consume = void (*)(Object*, Object*, Method*);
using Plain = void (*)(Object*, Method*);
using Effects = void (*)(Object*, Object*, Method*);
using AddFloat = void (*)(Object*, float, int, Object*, Method*);
using AddColor = void (*)(Object*, const Color*, int, Object*, Method*);
static Consume originalConsume;
static Plain originalClear, originalMinute;
static Effects originalApply, originalWipe;
static AddFloat originalFloat;
static AddColor originalSkin, originalTint;

static constexpr int rankStep = 16;
static constexpr float faintest = 0.05f;

struct Person {
    il::Held player;
    Stack stack;
    std::vector<std::pair<Key, il::Held>> items;
};
struct Note {
    il::Held smoother;
    std::string label;
    bool tint = false;
    Color value{};
    int priority = 0;
};
struct Scope {
    bool on = false, own = false, bare = false;
    int shift = 0;
    std::vector<Object*> bodily;
};
static std::deque<Person> people;
static std::vector<Note> notes;
static Scope scope;
static bool ready, aging, cleared;
static float shown = 1;

static const char* const consumed = "<ConsumedProduct>k__BackingField";
static const char* const minutes = "<_timeSinceProductConsumed>k__BackingField";

static float strength() { return std::clamp(opt.strength.load() / 100, 0.f, 1.f); }
static Object* current(Object* player) { return il::get<Object*>(player, consumed, nullptr); }

static Object* localPlayer() {
    Object* p = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "Local", &p);
    return p;
}

static Person* find(Object* player) {
    for (Person& p : people)
        if (p.player.object == player) return &p;
    return nullptr;
}

static Object* itemOf(const Person& p, Key product) {
    for (auto& [key, held] : p.items)
        if (key == product) return held.object;
    return nullptr;
}

static void drop(Person& p, Key product) {
    for (auto it = p.items.begin(); it != p.items.end(); ++it)
        if (it->first == product) {
            it->second.set(nullptr);
            p.items.erase(it);
            return;
        }
}

static void keep(Person& p, Key product, Object* item) {
    drop(p, product);
    p.items.push_back({product, {}});
    p.items.back().second.set(item);
}

static void forget(Object* player) {
    for (auto it = people.begin(); it != people.end(); ++it)
        if (it->player.object == player) {
            for (auto& [key, held] : it->items) held.set(nullptr);
            it->player.set(nullptr);
            people.erase(it);
            return;
        }
}

static std::string classIn(Object* o, const char* space, std::initializer_list<const char*> names) {
    for (const char* n : names)
        if (Class* c = il::cls(space, n); c && il::isA(o, c)) return n;
    return "";
}

static Part typeOf(Object* item) {
    std::string name = classIn(item, "ScheduleOne.Product", {"WeedInstance", "MethInstance", "CocaineInstance", "ShroomInstance"});
    return name.empty() ? Part{} : Part{il::classOf(item), touchedBy(name)};
}

static Part partOf(Object* effect) {
    return {effect, touchedBy(classIn(effect, "ScheduleOne.Effects", {"Athletic", "Energizing", "Sedating", "BrightEyed", "Electrifying", "Zombifying", "Schizophrenic"}))};
}

static bool describe(Object* item, Active& a) {
    Object* definition = item ? il::call(item, "get_Definition") : nullptr;
    Object* properties = nullptr;
    if (!il::alive(definition) || !il::read(definition, "PlayerEffectDuration", a.length) || !il::read(definition, "Properties", properties) || !properties) return false;
    a.product = definition, a.type = typeOf(item);
    std::vector<std::pair<int, Object*>> effects;
    for (Object* e : il::list(properties))
        if (il::alive(e)) effects.push_back({il::get<int>(e, "Tier", 0), e});
    std::stable_sort(effects.begin(), effects.end(), [](auto& x, auto& y) { return x.first < y.first; });
    for (auto& [tier, e] : effects)
        if (!a.has(e)) a.effects.push_back(partOf(e));
    return true;
}

static std::vector<Object*> bodyParts(Object* player) {
    std::vector<Object*> out;
    Object* avatar = il::get<Object*>(player, "Avatar", nullptr);
    Object* effects = il::alive(avatar) ? il::get<Object*>(avatar, "Effects", nullptr) : nullptr;
    if (!il::alive(effects)) return out;
    std::vector<Object*> all = il::array(il::get<Object*>(effects, "MirrorEffectsTo", nullptr));
    all.push_back(effects);
    for (Object* one : all)
        for (const char* name : {"AdditionalWeightController", "AdditionalGenderController", "HeadSizeBoost", "NeckSizeBoost"})
            if (Object* s = il::alive(one) ? il::get<Object*>(one, name, nullptr) : nullptr) out.push_back(s);
    return out;
}

static void within(Object* player, int serial, bool adding, auto&& work) {
    scope.on = adding, scope.own = player == localPlayer(), scope.shift = serial * rankStep;
    scope.bodily = scope.own && adding ? bodyParts(player) : std::vector<Object*>{};
    work();
    scope = {};
}

static bool run(Object* on, const char* what, Object* player) {
    bool ok = false;
    if (on) il::call(on, what, {player}, nullptr, &ok);
    if (!ok) {
        static int told;
        if (told++ < 5) logf("adding: %s failed", what);
    }
    return ok;
}

static void typed(Object* item, const char* what, Object* player) {
    scope.bare = true;
    run(item, what, player);
    scope.bare = false;
}

static void applyType(Object* player, Object* item, int serial) {
    within(player, serial, true, [&] { typed(item, "ApplyEffectsToPlayer", player); });
}
static void clearType(Object* player, Object* item) {
    within(player, 0, false, [&] { typed(item, "ClearEffectsFromPlayer", player); });
}
static void applyEffect(Object* player, Key effect, int serial) {
    within(player, serial, true, [&] { run((Object*)effect, "ApplyToPlayer", player); });
}
static void clearEffect(Object* player, Key effect) {
    within(player, 0, false, [&] { run((Object*)effect, "ClearFromPlayer", player); });
}

static void faceOf(Object* player, Object* item, int serial) {
    Object* avatar = il::get<Object*>(player, "Avatar", nullptr);
    if (classIn(item, "ScheduleOne.Product", {"ShroomInstance"}).empty()) return applyType(player, item, serial);
    if (il::alive(avatar)) run(item, "ApplyEffectsToAvatar", avatar);
}

static void distort(bool on) {
    float time = 5;
    if (Object* audio = il::singleton(il::cls("ScheduleOne.Audio", "AudioManager"))) il::call(audio, "SetDistorted", {&on, &time});
    if (Object* music = il::singleton(il::cls("ScheduleOne.Audio", "MusicManager"))) il::call(music, "SetMusicDistorted", {&on, &time});
}

static bool uses(const Person& p, const char* name) {
    for (auto& [key, held] : p.items)
        if (!classIn(held.object, "ScheduleOne.Product", {name}).empty()) return true;
    return false;
}

static void settle(Person& p) {
    Object* camera = p.player.object == localPlayer() ? il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerCamera")) : nullptr;
    if (!camera) return;
    bool seen = strength() >= faintest;
    if (p.stack.touches(Sound)) distort(seen);
    il::write(camera, "<MethVisuals>k__BackingField", seen && uses(p, "MethInstance"));
    il::write(camera, "<CocaineVisuals>k__BackingField", seen && uses(p, "CocaineInstance"));
    Object* picture = uses(p, "ShroomInstance") ? il::singleton(il::cls("ScheduleOne.FX", "PostProcessingManager")) : nullptr;
    if (picture) il::call(picture, "SetPsychedelicEffectActive", {&seen});
}

static int serialOf(const Person& p, Key product) {
    for (const Active& a : p.stack.all())
        if (a.product == product) return a.serial;
    return 0;
}

static void finish(Person& p, const Ended& e) {
    Object* player = p.player.object;
    if (e.type) clearType(player, itemOf(p, e.product));
    for (Key effect : e.effects) clearEffect(player, effect);
    drop(p, e.product);
    for (const Return& r : e.back) {
        Object* item = itemOf(p, r.product);
        int serial = serialOf(p, r.product);
        if (r.effect) applyEffect(player, r.effect, serial);
        else if (item && r.whole) applyType(player, item, serial);
        else if (item) faceOf(player, item, serial);
    }
    logf("adding: one ended, %d effects cleared, %d brought back, %d still active", (int)e.effects.size(), (int)e.back.size(), (int)p.stack.all().size());
}

static void follow(Person& p) {
    Object* player = p.player.object;
    const Active* a = p.stack.newest();
    il::setRef(player, consumed, a ? itemOf(p, a->product) : nullptr);
    if (a) il::write(player, minutes, a->length - a->left);
}

static bool current(const Person& p) {
    const Active* a = p.stack.newest();
    return a && itemOf(p, a->product) == current(p.player.object);
}

static void wipe(Object* player) {
    Person* p = find(player);
    if (!p) return;
    bool ours = current(*p);
    for (const Ended& e : p->stack.endAll()) finish(*p, e);
    if (ours) follow(*p);
    forget(player);
}

static Person& personOf(Object* player) {
    if (Person* p = find(player)) {
        if (current(*p)) return *p;
        wipe(player);
    }
    people.emplace_back();
    Person& p = people.back();
    p.player.set(player);
    Active a;
    Object* item = current(player);
    if (item && describe(item, a)) {
        a.left = std::max(1, a.length - il::get<int>(player, minutes, 0));
        keep(p, a.product, item);
        p.stack.take(a);
    }
    return p;
}

static void add(Object* player, Object* item, const Active& a) {
    Person& p = personOf(player);
    Taken t = p.stack.take(a);
    if (t.oldType) clearType(player, itemOf(p, t.oldType));
    keep(p, a.product, item);
    follow(p);
    applyType(player, item, t.serial);
    for (const Part& e : a.effects) {
        if (std::find(t.held.begin(), t.held.end(), e.key) != t.held.end()) clearEffect(player, e.key);
        applyEffect(player, e.key, t.serial);
    }
    settle(p);
    logf("adding: taken, %d effects, %d products active, %d minutes left", (int)a.effects.size(), (int)p.stack.all().size(), p.stack.newest()->left);
}

static void onConsume(Object* player, Object* item, Method* m) {
    Active a;
    if (opt.adds && describe(item, a)) return add(player, item, a);
    wipe(player);
    within(player, 0, true, [&] { originalConsume(player, item, m); });
}

static void onClear(Object* player, Method* m) {
    if (!aging && player == localPlayer()) cleared = true;
    wipe(player);
    originalClear(player, m);
}

static void onMinute(Object* player, Method* m) {
    Person* p = find(player);
    if (p && !current(*p)) wipe(player), p = nullptr;
    if (!p) {
        aging = true;
        originalMinute(player, m);
        aging = false;
        return;
    }
    std::vector<Ended> ended = p->stack.step();
    if (!opt.adds)
        for (Ended& e : p->stack.keepNewest()) ended.push_back(std::move(e));
    for (const Ended& e : ended) finish(*p, e);
    follow(*p);
    if (!ended.empty()) settle(*p);
    if (p->stack.empty()) forget(player);
}

static void onApply(Object* item, Object* player, Method* m) {
    if (!scope.bare) originalApply(item, player, m);
}
static void onWipe(Object* item, Object* player, Method* m) {
    if (!scope.bare) originalWipe(item, player, m);
}

template <class T> static T usual(Object* smoother) {
    for (Object* o : il::list(il::get<Object*>(smoother, "overrides", nullptr)))
        if (il::get<int>(o, "Priority", 1) == 0) return il::get<T>(o, "Value", T{});
    return il::get<T>(smoother, "DefaultValue", T{});
}

static float faded(Object* smoother, float value) {
    float k = strength(), from = usual<float>(smoother);
    return k >= 1 ? value : from + (value - from) * k;
}

static Color faded(Object* smoother, Color c) {
    float k = strength();
    if (k >= 1) return c;
    Color from = usual<Color>(smoother);
    auto step = [k](float a, float b) { return a + (b - a) * k; };
    return {step(from.r, c.r), step(from.g, c.g), step(from.b, c.b), step(from.a, c.a)};
}

static void note(Object* smoother, Object* label, Color value, bool tint, int priority) {
    std::string name = il::text(label);
    auto it = std::find_if(notes.begin(), notes.end(), [&](const Note& n) { return n.smoother.object == smoother && n.label == name; });
    if (it == notes.end()) {
        notes.push_back({{}, name});
        it = notes.end() - 1;
        it->smoother.set(smoother);
    }
    it->value = value, it->tint = tint, it->priority = priority;
}

static void onFloat(Object* smoother, float value, int priority, Object* label, Method* m) {
    if (scope.on && smoother && label) {
        priority += scope.shift;
        if (scope.own && std::find(scope.bodily.begin(), scope.bodily.end(), smoother) == scope.bodily.end()) {
            note(smoother, label, {value, 0, 0, 0}, false, priority);
            value = faded(smoother, value);
        }
    }
    originalFloat(smoother, value, priority, label, m);
}

static void onSkin(Object* smoother, const Color* value, int priority, Object* label, Method* m) {
    originalSkin(smoother, value, priority + (scope.on ? scope.shift : 0), label, m);
}

static void onTint(Object* smoother, const Color* value, int priority, Object* label, Method* m) {
    if (!scope.on || !smoother || !value) return originalTint(smoother, value, priority, label, m);
    Color c = *value;
    priority += scope.shift;
    if (scope.own && label) note(smoother, label, c, true, priority), c = faded(smoother, c);
    originalTint(smoother, &c, priority, label, m);
}

static bool listed(const Note& n) {
    for (Object* o : il::list(il::get<Object*>(n.smoother.object, "overrides", nullptr)))
        if (il::text(il::get<Object*>(o, "Label", nullptr)) == n.label) return true;
    return false;
}

static void restrength(Object* player) {
    for (Note& n : notes) {
        if (!listed(n)) {
            n.smoother.set(nullptr);
            continue;
        }
        Color tint = n.tint ? faded(n.smoother.object, n.value) : Color{};
        float value = n.tint ? 0 : faded(n.smoother.object, n.value.r);
        il::call(n.smoother.object, "AddOverride", {n.tint ? (void*)&tint : &value, &n.priority, il::str(n.label)});
    }
    std::erase_if(notes, [](const Note& n) { return !n.smoother.object; });
    if (Person* p = find(player)) settle(*p);
}

static bool over(Object* player) {
    Object* health = il::get<Object*>(player, "Health", nullptr);
    bool dead = il::alive(health) && !il::get<bool>(health, "<IsAlive>k__BackingField", true);
    return dead || il::get<bool>(player, "<IsArrested>k__BackingField", false) || il::get<bool>(player, "<IsSleeping>k__BackingField", false);
}

void tick(const Frame& f) {
    if (!ready) return;
    scope = {};
    aging = false;
    static float next;
    if (std::fabs(f.seconds - next) > 1) next = f.seconds;
    if (strength() != shown && f.seconds >= next) shown = strength(), next = f.seconds + 0.25f, restrength(f.player);
    std::vector<Object*> done, gone;
    for (Person& p : people) {
        if (!il::alive(p.player.object)) gone.push_back(p.player.object);
        else if (over(p.player.object)) done.push_back(p.player.object);
    }
    for (Object* p : gone) forget(p);
    for (Object* p : done) wipe(p);
}

void leave() {
    while (!people.empty()) forget(people.front().player.object);
    for (Note& n : notes) n.smoother.set(nullptr);
    notes.clear();
    scope = {};
    aging = cleared = false;
}

void sober(Object* player) {
    if (current(player)) il::call(player, "ClearProduct");
}

bool washed() { return std::exchange(cleared, false); }

bool muffles(Object* player) {
    Person* p = find(player);
    return p ? p->stack.touches(Sound) : current(player) != nullptr;
}

template <class F> static bool hook(const char* space, const char* name, const char* what, int argc, F* mine, F** original) {
    Method* m = il::method(il::cls(space, name), what, argc);
    return m && il::detour(il::code(m), (void*)mine, (void**)original);
}

static bool helpers() {
    return hook("ScheduleOne.Tools", "FloatSmoother", "AddOverride", 3, onFloat, &originalFloat) &&
           hook("ScheduleOne.Tools", "ColorSmoother", "AddOverride", 3, onSkin, &originalSkin) &&
           hook("ScheduleOne.Tools", "HDRColorSmoother", "AddOverride", 3, onTint, &originalTint) &&
           hook("ScheduleOne.Product", "ProductItemInstance", "ApplyEffectsToPlayer", 1, onApply, &originalApply) &&
           hook("ScheduleOne.Product", "ProductItemInstance", "ClearEffectsFromPlayer", 1, onWipe, &originalWipe);
}

void install() {
    static bool tried;
    if (tried) return;
    tried = true;
    const char *space = "ScheduleOne.PlayerScripts", *name = "Player";
    ready = helpers() && hook(space, name, "ClearProduct", 0, onClear, &originalClear) && hook(space, name, "OnUncappedMinutePass", 0, onMinute, &originalMinute) &&
            hook(space, name, "ConsumeProductInternal", 1, onConsume, &originalConsume);
    logf("adding: drug effects add up %s", ready ? "ready" : "not available, the game's own rule stays");
}
}
