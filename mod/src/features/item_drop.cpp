#include "cleanup.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "inventory_slot.hpp"
#include "item_drop.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <set>
#include <sstream>

namespace inv::drops {
static constexpr const char* markKey = "leet.drops";
static constexpr const char* askKey = "leet.drop.ask";
static constexpr const char* soonKey = "leet.drop.soon";

struct Thing {
    il::Held object, body, prompt;
    std::string item, label;
    float seen[3] = {}, spawned = 0, check = 0;
    bool home = false, warned = false;
};

struct State {
    Ground ground;
    std::map<unsigned, Thing> things;
    std::map<unsigned, float> retry;
    std::deque<Ask> asks;
    std::vector<std::string> owed;
    std::set<unsigned> soon;
    std::string soonSent;
    cleanup::Cursor cursor;
    std::vector<std::string> sent = std::vector<std::string>(dropCap);
    Turn turn;
    il::Held holder;
    Object* pressed = nullptr;
    bool ready = false, saves = false, waiting = false, moved = false, primed = false;
    uint64_t marked = 0;
    float sinceNet = 0, sinceOwed = 0;
    unsigned seq = 0;
    int layer = -1;
};
static State& state = *new State;

static Class* unity(const char* name) { return il::cls("UnityEngine", name); }
static Class* lobbies() { return il::cls("Steamworks", "SteamMatchmaking"); }
static Object* transformOf(Object* o) { return il::alive(o) ? il::call(o, "get_transform") : nullptr; }
static Object* objectOf(Object* o) { return il::alive(o) ? il::call(o, "get_gameObject") : nullptr; }
static Vec3 vec(Object* t, const char* getter) { return t ? il::value(il::call(t, getter), Vec3{}) : Vec3{}; }

static void tell(const std::string& text) {
    say(text);
    weapons::say(text);
}

static uint64_t lobbyId() {
    Object* l = il::singleton(il::cls("ScheduleOne.Networking", "Lobby"));
    return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0;
}
static uint64_t myId() { return il::value(il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID"), uint64_t(0)); }
static std::string lobbyData(uint64_t lobby, const std::string& key) { return il::text(il::callStatic(lobbies(), "GetLobbyData", {&lobby, il::str(key)})); }
static void setLobbyData(uint64_t lobby, const std::string& key, const std::string& value) { il::callStatic(lobbies(), "SetLobbyData", {&lobby, il::str(key), il::str(value)}); }
static std::string answerKey(uint64_t who) { return "leet.drop.to." + std::to_string(who); }
static std::string slotKey(int i) { return "leet.d" + std::to_string(i); }

static bool hostHasDrops() {
    uint64_t lobby = lobbyId();
    return lobby && lobbyData(lobby, markKey) == "1";
}

static std::string unavailable(bool many = false) {
    if (!state.ready || !state.saves) return "Items cannot be dropped in this world.";
    if (state.turn.host) return state.ground.full() ? "There are too many things on the ground." : "";
    if (!hostHasDrops()) return "The host does not have item dropping.";
    bool full = (int)(state.ground.all.size() + state.asks.size()) >= dropCap || (!many && state.asks.size() >= 8);
    return full ? "Wait a moment before dropping more." : "";
}

static int interactionMask() {
    Object* manager = il::singleton(il::cls("ScheduleOne.Interaction", "InteractionManager"));
    return manager ? il::value(il::call(manager, "get_InteractionMask"), 0) : 0;
}

static int dropLayer() {
    if (state.layer >= 0) return state.layer;
    int mask = interactionMask(), layer = -1;
    Object* trash = il::singleton(il::cls("ScheduleOne.Trash", "TrashManager"));
    auto prefabs = il::array(trash ? il::get<Object*>(trash, "TrashPrefabs", nullptr) : nullptr);
    if (!prefabs.empty()) layer = il::value(il::call(objectOf(prefabs[0]), "get_layer"), -1);
    if (!mask) return layer < 0 ? 0 : layer;
    if (layer < 0 || !(mask >> layer & 1))
        for (layer = 0; layer < 31 && !(mask >> layer & 1); layer++) {}
    logf("drops: layer %d, interaction mask %08x", layer, mask);
    return state.layer = layer;
}

static Object* holder() {
    if (!il::alive(state.holder.object)) {
        Object* made = il::create(unity("GameObject"));
        bool ok = false, no = false;
        il::call(made, ".ctor", {il::str("leet drops")}, "String", &ok);
        if (!ok) return nullptr;
        il::call(made, "SetActive", {&no});
        state.holder.set(made);
    }
    return transformOf(state.holder.object);
}

static std::vector<Object*> partsOf(Object* object, Class* type) {
    bool yes = true, no = false;
    if (!type) return {};
    return il::array(il::call(object, "GetComponentsInternal", {il::typeOf(type), &yes, &yes, &yes, &no, nullptr}));
}

static Object* partOn(Object* object, Class* type) { return type ? il::call(object, "GetComponent", {il::typeOf(type)}, "Type") : nullptr; }
static Object* addTo(Object* object, Class* type) { return type ? il::call(object, "AddComponent", {il::typeOf(type)}, "Type") : nullptr; }

static void shape(Object* copy, Object* item) {
    Object* stored = partOn(copy, il::cls("ScheduleOne.Storage", "StoredItem"));
    if (il::alive(stored)) {
        if (isCash(item))
            if (Object* looks = il::get<Object*>(stored, "Visuals", nullptr); il::alive(looks)) {
                float amount = cashOf(item);
                il::call(looks, "ShowAmount", {&amount});
            }
        if (il::isA(stored, il::cls("ScheduleOne.Packaging", "FilledPackaging_StoredItem")) || il::isA(stored, il::cls("ScheduleOne.Product", "Product_Stored")))
            if (Object* looks = il::get<Object*>(stored, "Visuals", nullptr); il::alive(looks)) il::call(looks, "ApplyVisuals", {item}, "ProductItemInstance");
        il::callStatic(unity("Object"), "Destroy", {stored}, "Object");
    }
    bool no = false;
    for (Object* tile : partsOf(copy, il::cls("ScheduleOne.Tiles", "FootprintTile")))
        if (Object* o = objectOf(tile)) il::call(o, "SetActive", {&no});
    for (Object* c : partsOf(copy, unity("Collider"))) il::call(c, "set_enabled", {&no});
}

struct Box { Vec3 center, extents; };

static bool boundsOf(Object* copy, Vec3& low, Vec3& high) {
    bool any = false;
    for (Object* r : partsOf(copy, unity("Renderer"))) {
        Object* o = objectOf(r);
        if (!o || !il::value(il::call(r, "get_enabled"), false) || !il::value(il::call(o, "get_activeInHierarchy"), false)) continue;
        Box b = il::value(il::call(r, "get_bounds"), Box{});
        Vec3 a = b.center - b.extents, z = b.center + b.extents;
        low = any ? Vec3{std::min(low.x, a.x), std::min(low.y, a.y), std::min(low.z, a.z)} : a;
        high = any ? Vec3{std::max(high.x, z.x), std::max(high.y, z.y), std::max(high.z, z.z)} : z;
        any = true;
    }
    return any;
}

static float side(float size, float scale) { return std::max(0.07f, size) / std::max(0.01f, std::fabs(scale)); }

static Object* collide(Object* copy, Vec3 at) {
    Vec3 low, high;
    if (!boundsOf(copy, low, high)) return nullptr;
    Vec3 scale = vec(transformOf(copy), "get_localScale"), middle = (low + high) * 0.5f - at, size = high - low;
    if (!scale.x || !scale.y || !scale.z) return nullptr;
    Vec3 center{middle.x / scale.x, middle.y / scale.y, middle.z / scale.z}, full{side(size.x, scale.x), side(size.y, scale.y), side(size.z, scale.z)};
    Object* box = addTo(copy, unity("BoxCollider"));
    if (!il::alive(box)) return nullptr;
    il::call(box, "set_center", {&center});
    il::call(box, "set_size", {&full});
    return box;
}

static void prompt(Thing& t, Object* copy, Object* box, Object* item) {
    bool no = false, yes = true;
    il::call(copy, "SetActive", {&no});
    Object* interact = addTo(copy, il::cls("ScheduleOne.Interaction", "InteractableObject"));
    if (!il::alive(interact)) return;
    int count = countOf(item);
    std::string text = isCash(item) ? "Pick up $" + std::to_string((int)cashOf(item)) : "Pick up " + il::text(il::call(item, "get_Name")) + (count > 1 ? " (" + std::to_string(count) + ")" : "");
    il::call(interact, "SetMessage", {il::str(text)}, "String");
    il::write(interact, "MaxInteractionRange", 3.f);
    il::setRef(interact, "displayLocationCollider", box);
    t.prompt.set(interact);
    t.label = text;
    il::call(copy, "SetActive", {&yes});
}

static void destroy(Thing& t) {
    if (il::alive(t.object.object)) il::callStatic(unity("Object"), "Destroy", {t.object.object}, "Object");
    t.object.set(nullptr), t.body.set(nullptr), t.prompt.set(nullptr);
}

static bool build(Thing& t, const Drop& drop) {
    Object* item = itemFrom(drop.item);
    Item pinned = keep(item);
    Object* prefab = item ? il::call(item, "get_StoredItemPrefab") : nullptr;
    Object *source = objectOf(prefab), *parent = holder();
    if (!source || !parent) return false;
    Object* copy = il::callStatic(unity("Object"), "Instantiate", {source, parent}, "Object,Transform");
    if (!il::alive(copy)) return false;
    t.object.set(copy);
    il::call(copy, "set_name", {il::str("leet drop")});
    shape(copy, item);
    Object* at = transformOf(copy);
    Vec3 position{drop.at[0], drop.at[1], drop.at[2]}, speed{drop.speed[0], drop.speed[1], drop.speed[2]};
    Quat flat;
    il::call(at, "SetParent", {nullptr}, "Transform");
    il::call(at, "set_position", {&position});
    il::call(at, "set_rotation", {&flat});
    bool yes = true;
    il::call(copy, "SetActive", {&yes});
    Object* box = collide(copy, position);
    if (box) prompt(t, copy, box, item);
    Object* body = il::alive(t.prompt.object) ? addTo(copy, unity("Rigidbody")) : nullptr;
    if (!il::alive(body)) return destroy(t), false;
    int layer = dropLayer(), continuous = 2;
    for (Object* child : partsOf(copy, unity("Transform")))
        if (Object* o = objectOf(child)) il::call(o, "set_layer", {&layer});
    float half = drop.yaw * 0.0087266f;
    Quat turned{0, std::sin(half), 0, std::cos(half)};
    il::call(at, "set_rotation", {&turned});
    il::call(body, "set_collisionDetectionMode", {&continuous});
    il::call(body, "set_velocity", {&speed});
    t.body.set(body);
    t.item = drop.item;
    std::copy(drop.at, drop.at + 3, t.seen);
    t.spawned = drop.at[1];
    return true;
}

static void moveTo(Thing& t, Vec3 position) {
    Vec3 still;
    il::call(transformOf(t.object.object), "set_position", {&position});
    if (il::alive(t.body.object)) il::call(t.body.object, "set_velocity", {&still});
}

static void follow(Thing& t, Drop& drop) {
    Vec3 now = vec(transformOf(t.object.object), "get_position"), at{drop.at[0], drop.at[1], drop.at[2]}, gap = now - at;
    t.home = state.turn.host && cleanup::owned(now);
    float apart = std::sqrt(gap.x * gap.x + gap.y * gap.y + gap.z * gap.z);
    if (now.y < t.spawned - 25) return moveTo(t, {at.x, t.spawned + 0.3f, at.z});
    if (!state.turn.host) {
        if (!std::equal(drop.at, drop.at + 3, t.seen) && apart > 1) moveTo(t, at);
        std::copy(drop.at, drop.at + 3, t.seen);
        return;
    }
    if (apart < 0.4f) return;
    drop.at[0] = now.x, drop.at[1] = now.y, drop.at[2] = now.z;
    drop.speed[0] = drop.speed[1] = drop.speed[2] = 0;
}

static void remove(unsigned id) {
    if (auto it = state.things.find(id); it != state.things.end()) destroy(it->second), state.things.erase(it);
    state.retry.erase(id);
}

static void sync(float dt) {
    std::vector<unsigned> gone;
    for (auto& [id, t] : state.things)
        if (Drop* d = state.ground.find(id); !d || d->item != t.item) gone.push_back(id);
    for (unsigned id : gone) remove(id);
    int budget = 2;
    for (auto& drop : state.ground.all) {
        auto it = state.things.find(drop.id);
        if (it != state.things.end() && il::alive(it->second.object.object)) {
            if ((it->second.check += dt) > 3) it->second.check = 0, follow(it->second, drop);
            continue;
        }
        float& wait = state.retry[drop.id];
        if ((wait -= dt) > 0 || budget <= 0) continue;
        budget--;
        Thing& t = state.things[drop.id];
        if (build(t, drop)) continue;
        destroy(t);
        state.things.erase(drop.id);
        wait = 5;
        logf("drops: item %u could not be shown, it stays saved", drop.id);
    }
}

static void spot(Drop& drop) {
    Object* camera = transformOf(state.turn.camera);
    Vec3 eye = vec(camera, "get_position"), look = vec(camera, "get_forward");
    Vec3 to = eye + look * 0.8f;
    int playerLayer = il::value(il::call(objectOf(state.turn.player), "get_layer"), 0), mask = ~(1 << playerLayer), ignoreTriggers = 1;
    if (il::value(il::callStatic(unity("Physics"), "Linecast", {&eye, &to, &mask, &ignoreTriggers}, "Vector3"), false)) to = eye + look * 0.1f;
    Vec3 speed = look * 2.5f + Vec3{0, 1, 0};
    drop.at[0] = to.x, drop.at[1] = to.y - 0.15f, drop.at[2] = to.z;
    drop.speed[0] = speed.x, drop.speed[1] = speed.y, drop.speed[2] = speed.z;
    drop.yaw = std::atan2(look.x, look.z) * 57.29578f;
}

static void around(Drop& drop, int number) {
    Vec3 body = il::value(il::call(state.turn.player, "get_PlayerBasePosition"), Vec3{}) + Vec3{0, 0.9f, 0};
    float angle = number * 2.39996f, reach = 0.35f + 0.035f * (number % dropCap);
    Vec3 to = body + Vec3{std::sin(angle) * reach, 0, std::cos(angle) * reach};
    int playerLayer = il::value(il::call(objectOf(state.turn.player), "get_layer"), 0), mask = ~(1 << playerLayer), ignoreTriggers = 1;
    if (il::value(il::callStatic(unity("Physics"), "Linecast", {&body, &to, &mask, &ignoreTriggers}, "Vector3"), false)) to = body;
    drop.at[0] = to.x, drop.at[1] = to.y, drop.at[2] = to.z;
    drop.yaw = angle * 57.29578f;
}

static std::string put(Object* item, Drop& drop) {
    drop.item = itemText(item);
    if (drop.item.empty() || !objectOf(il::call(item, "get_StoredItemPrefab"))) return "That item cannot be dropped.";
    if (!decodeDrop(encodeDrop(drop))) return "That item cannot be dropped.";
    state.moved = true;
    if (!state.turn.host) {
        state.asks.push_back({++state.seq, false, drop});
        return "";
    }
    Thing made;
    if (!build(made, drop)) return "That item cannot be dropped.";
    unsigned id = state.ground.add(drop);
    state.things[id] = made;
    logf("drops: dropped %s, %d on the ground", idOf(item).c_str(), (int)state.ground.all.size());
    return "";
}

std::string place(Object* item) {
    if (std::string why = unavailable(); !why.empty()) return why;
    Drop drop;
    spot(drop);
    return put(item, drop);
}

std::string spill(Object* item, int number) {
    if (std::string why = unavailable(true); !why.empty()) return why;
    if (!il::alive(state.turn.player)) return "Items cannot be dropped right now.";
    Drop drop;
    around(drop, number);
    drop.kept = true;
    return put(item, drop);
}

std::string lay(Object* item, float x, float y, float z) {
    if (!state.turn.host || state.turn.frozen) return "Items cannot be dropped right now.";
    if (std::string why = unavailable(true); !why.empty()) return why;
    Drop drop;
    float side = 0.12f * ((int)(state.ground.next % 3) - 1);
    drop.at[0] = x + side, drop.at[1] = y, drop.at[2] = z - side;
    drop.yaw = state.ground.next * 47 % 360;
    drop.kept = true;
    return put(item, drop);
}

std::vector<std::string> forfeit() { return std::exchange(state.owed, {}); }

static void takeHere(unsigned id, Object* item) {
    if (std::string problem = state.turn.give(item); !problem.empty()) return tell(problem);
    state.ground.remove(id);
    remove(id);
    state.moved = true;
}

static void take(unsigned id) {
    Drop* drop = state.ground.find(id);
    if (!drop) return;
    Object* item = itemFrom(drop->item);
    Item pinned = keep(item);
    if (!item) return tell("That item cannot be picked up.");
    if (!state.turn.fits(item)) return tell("There is no room for that.");
    if (state.turn.host) return takeHere(id, item);
    for (auto& a : state.asks)
        if (a.take && a.drop.id == id) return;
    Ask ask{++state.seq, true, {}};
    ask.drop.id = id;
    state.asks.push_back(ask);
}

static Thing* shown(unsigned id) {
    auto it = state.things.find(id);
    return it != state.things.end() && il::alive(it->second.object.object) ? &it->second : nullptr;
}

static bool clearDrop(int index) {
    Drop& drop = state.ground.all[index];
    Thing* t = shown(drop.id);
    if (!t) return false;
    Vec3 at = vec(transformOf(t->object.object), "get_position");
    if (cleanup::sheltered(at)) return false;
    unsigned id = drop.id;
    logf("drops: item %u cleared after %d seconds", id, (int)drop.age);
    state.ground.remove(id);
    remove(id);
    state.moved = true;
    return true;
}

static std::set<unsigned> overflow(const cleanup::Options& o) {
    std::set<unsigned> out;
    int excess = (int)state.ground.all.size() - o.dropMost;
    for (auto& d : state.ground.all)
        if ((int)out.size() < excess && !cleanup::guarded(d.age, d.kept, o.dropMinutes)) out.insert(d.id);
    return out;
}

static void age(float dt) {
    cleanup::Options o = cleanup::options();
    std::set<unsigned> over = overflow(o);
    for (auto& d : state.ground.all) {
        d.age += dt;
        Thing* t = shown(d.id);
        d.notice = cleanup::noticed(d.notice, t && !t->home && (over.count(d.id) || cleanup::warns(d.age, o.dropMinutes)), dt);
    }
    auto count = [] { return (int)state.ground.all.size(); };
    auto expire = [&](int i) {
        Drop& d = state.ground.all[i];
        return cleanup::ripe(d.notice) && (over.count(d.id) || cleanup::expired(d.age, o.dropMinutes)) && clearDrop(i);
    };
    cleanup::sweep(state.cursor, dropCap, 1, count, expire, {});
}

static void warn() {
    for (auto& drop : state.ground.all) {
        Thing* t = shown(drop.id);
        if (!t || !il::alive(t->prompt.object)) continue;
        bool soon = state.turn.host ? drop.notice > 0 : state.soon.count(drop.id) > 0;
        if (soon == t->warned) continue;
        t->warned = soon;
        il::call(t->prompt.object, "SetMessage", {il::str(soon ? t->label + " - clears soon" : t->label)}, "String");
    }
}

static std::string soonList() {
    std::string out;
    for (auto& d : state.ground.all)
        if (d.notice > 0) out += std::to_string(d.id) + " ";
    return out;
}

static void watchPrompts() {
    Object* manager = il::singleton(il::cls("ScheduleOne.Interaction", "InteractionManager"));
    Object* used = manager ? il::call(manager, "get_InteractedObject") : nullptr;
    if (used == state.pressed) return;
    state.pressed = used;
    if (!used || state.turn.frozen) return;
    for (auto& [id, t] : state.things)
        if (t.prompt.object == used) return take(id);
}

static void mark(uint64_t lobby) {
    if (state.marked != lobby) {
        setLobbyData(lobby, markKey, "1");
        state.sent.assign(dropCap, "");
        state.soonSent.clear();
        state.marked = lobby;
    }
    for (int i = 0; i < dropCap; i++) {
        std::string text = i < (int)state.ground.all.size() ? encodeDrop(state.ground.all[i]) : "";
        if (text == state.sent[i]) continue;
        setLobbyData(lobby, slotKey(i), text);
        state.sent[i] = text;
    }
    if (std::string soon = soonList(); soon != state.soonSent) setLobbyData(lobby, soonKey, state.soonSent = soon);
}

static bool readable(const std::string& text) {
    Object* item = itemFrom(text);
    return item && !isCash(item) && countOf(item) <= std::max(1, il::value(il::call(item, "get_StackLimit"), 1));
}

static void serve(uint64_t lobby) {
    uint64_t me = myId();
    int count = il::value(il::callStatic(lobbies(), "GetNumLobbyMembers", {&lobby}), 0);
    for (int i = 0; i < count; i++) {
        uint64_t who = il::value(il::callStatic(lobbies(), "GetLobbyMemberByIndex", {&lobby, &i}), uint64_t(0));
        if (!who || who == me) continue;
        std::string ask = il::text(il::callStatic(lobbies(), "GetLobbyMemberData", {&lobby, &who, il::str(askKey)}));
        if (ask.empty()) continue;
        if (!state.primed) {
            if (auto old = decodeAsk(ask)) state.ground.served[who] = old->seq;
            continue;
        }
        auto answer = state.ground.serve(who, ask, readable);
        if (!answer) continue;
        setLobbyData(lobby, answerKey(who), encodeAnswer(*answer));
        state.moved = true;
        logf("drops: friend %s, %s", answer->ok ? "served" : "refused", ask.substr(0, ask.find(' ', ask.find(' ') + 1)).c_str());
    }
    state.primed = true;
}

static void mirror(uint64_t lobby) {
    std::vector<Drop> all;
    if (lobbyData(lobby, markKey) == "1")
        for (int i = 0; i < dropCap; i++)
            if (auto d = decodeDrop(lobbyData(lobby, slotKey(i)))) all.push_back(*d);
    state.ground.all = all;
    std::istringstream soon(lobbyData(lobby, soonKey));
    state.soon.clear();
    for (unsigned id; soon >> id;) state.soon.insert(id);
}

static void settle(const Ask& ask, const Answer& answer) {
    if (!ask.take && !answer.ok) {
        state.owed.push_back(ask.drop.item);
        tell("The host refused the drop. The item comes back to you.");
    } else if (ask.take && answer.ok) state.owed.push_back(answer.item);
    else if (ask.take) tell("That item is already gone.");
    state.moved = true;
}

static void ask(uint64_t lobby) {
    if (state.asks.empty()) return;
    if (state.waiting) {
        auto answer = decodeAnswer(lobbyData(lobby, answerKey(myId())));
        if (!answer || answer->seq != state.asks.front().seq) return;
        settle(state.asks.front(), *answer);
        state.asks.pop_front();
        state.waiting = false;
    }
    il::callStatic(lobbies(), "SetLobbyMemberData", {&lobby, il::str(askKey), il::str(state.asks.empty() ? "" : encodeAsk(state.asks.front()))});
    if (state.asks.empty()) return;
    state.waiting = true;
}

static void deliver() {
    for (size_t i = 0; i < state.owed.size(); i++) {
        Object* item = itemFrom(state.owed[i]);
        Item pinned = keep(item);
        if (!item || !state.turn.give(item).empty()) continue;
        state.owed.erase(state.owed.begin() + i--);
        state.moved = true;
    }
}

static void network(float dt) {
    if ((state.sinceNet += dt) < 0.25f) return;
    state.sinceNet = 0;
    uint64_t lobby = lobbyId();
    if (!lobby) return;
    if (!state.turn.host) return mirror(lobby), ask(lobby);
    if (!state.saves) return;
    if (!state.turn.frozen) serve(lobby);
    mark(lobby);
}

void load(const std::vector<std::string>& lines, const std::string& ages) {
    std::istringstream times(ages);
    for (auto& line : lines) {
        std::string token;
        times >> token;
        auto d = decodeDrop(line);
        if (!d) continue;
        d->age = std::max(0.f, (float)std::atof(token.c_str()));
        d->kept = !token.empty() && token.back() == 'k';
        state.ground.add(*d);
    }
    if (!lines.empty()) logf("drops: %d items loaded", (int)state.ground.all.size());
}

void enter(bool saves) {
    state.ready = true;
    state.saves = saves;
    state.seq = GetTickCount();
}

void tick(const Turn& turn) {
    if (!state.ready) return;
    state.turn = turn;
    if (turn.host && state.saves && !turn.frozen && !turn.paused) age(turn.dt);
    network(turn.dt);
    sync(turn.dt);
    warn();
    watchPrompts();
    if ((state.sinceOwed += turn.dt) > 1 && !turn.frozen) state.sinceOwed = 0, deliver();
}

static void unpublish() {
    uint64_t lobby = lobbyId();
    if (!lobby || state.marked != lobby) return;
    setLobbyData(lobby, markKey, "");
    setLobbyData(lobby, soonKey, "");
    for (int i = 0; i < dropCap; i++)
        if (!state.sent[i].empty()) setLobbyData(lobby, slotKey(i), "");
}

void leave() {
    if (state.ready) unpublish();
    for (auto& [id, t] : state.things) destroy(t);
    if (il::alive(state.holder.object)) il::callStatic(unity("Object"), "Destroy", {state.holder.object}, "Object");
    state.holder.set(nullptr);
    state = {};
}

std::vector<std::string> save() {
    std::vector<std::string> out;
    for (auto& d : state.ground.all) out.push_back(encodeDrop(d));
    return out;
}

std::vector<std::string> owed() {
    std::vector<std::string> out = state.owed;
    for (auto& a : state.asks)
        if (!a.take) out.push_back(a.drop.item);
    return out;
}

std::string ages() {
    std::string out;
    for (auto& d : state.ground.all) out += std::to_string((int)d.age) + (d.kept ? "k " : " ");
    return out;
}

bool changed() { return std::exchange(state.moved, false); }
}
