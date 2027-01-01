#include "bar.hpp"
#include "defence_gear.hpp"
#include "drinks.hpp"
#include "game.hpp"
#include "il2cpp.hpp"
#include "npcs.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <cmath>
#include <map>

namespace bar {
struct Visit { npcs::Id id = 0; float close = 0; bool there = false; il::Held glass; };
static Room crowd;
static std::map<int, Visit> visits;
static std::vector<int> lost;
static State* current;
static int serial;

const Room& room() { return crowd; }

static Vec3 vec(Spot s) { return {s.x, s.y, s.z}; }
static float flat(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
static std::string nameOf(const std::string& id) {
    auto* r = drinks::cocktailOf(id);
    return r ? r->name : "drink";
}
static std::string withA(const std::string& name) { return (std::string("AEIOU").find(name[0]) != std::string::npos ? "an " : "a ") + name; }

static std::string orderLine(const Guest& g) {
    static const char* const lines[] = {"Evening. I would like %, please.", "% for me.", "Can you make me %?", "I heard you pour a good one. %, please."};
    std::string line = lines[(size_t)g.id % std::size(lines)], drink = withA(nameOf(g.drink));
    auto at = line.find('%');
    if (at == 0 || line[at - 2] == '.') drink[0] = (char)toupper(drink[0]);
    return line.replace(at, 1, drink);
}

struct Carried { Object *slot = nullptr, *item = nullptr; std::string id; int value = 0; };
static Carried carried(Object* slot) {
    Object* item = slot ? il::call(slot, "get_ItemInstance") : nullptr;
    if (!item) return {};
    std::string id = weapons::idOf(item);
    if (!drinks::cocktailOf(id) || il::value(il::call(slot, "get_IsRemovalLocked"), true)) return {};
    return {slot, item, id, il::get<int>(item, "Value", 0)};
}

static std::vector<Carried> glasses() {
    Object* inventory = il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerInventory"));
    std::vector<Carried> out;
    if (!inventory) return out;
    Object* held = il::call(inventory, "get_EquippedItem");
    for (Object* slot : il::list(il::get<Object*>(inventory, "hotbarSlots", nullptr)))
        if (Carried c = carried(slot); c.slot) out.insert(c.item == held ? out.begin() : out.end(), c);
    return out;
}

bool holdsDrink(const std::string& id) {
    auto all = glasses();
    return std::any_of(all.begin(), all.end(), [&](const Carried& c) { return c.id == id; });
}

static Carried bestFor(const Guest& g, Deal& deal) {
    Carried first;
    for (auto& c : glasses()) {
        Deal d = price(g, c.id, c.value);
        if (d.ok && (!deal.ok || d.price > deal.price)) deal = d, first = c;
        else if (!deal.ok && !first.slot) deal = d, first = c;
    }
    if (!first.slot) deal = {false, "I do not see a drink there. " + withA(nameOf(g.drink)).replace(0, 1, "A") + ", remember?", 0, 0};
    return first;
}

static bool takeGlass(Object* slot) {
    int before = il::value(il::call(slot, "get_Quantity"), 0), less = -1;
    bool internal = false;
    if (before < 1) return false;
    il::call(slot, "ChangeQuantity", {&less, &internal});
    return il::value(il::call(slot, "get_Quantity"), before) == before - 1;
}

static Object* partIn(Object* object, Class* type) {
    bool hidden = true;
    Object* found = type ? il::call(object, "GetComponentInChildren", {il::typeOf(type), &hidden}, "Type") : nullptr;
    return il::alive(found) ? found : nullptr;
}

static void setDown(Visit& v, const Counter& c, const Guest& g) {
    Object* def = weapons::findDefinition(g.drink);
    Object* stored = il::alive(def) ? il::get<Object*>(def, "StoredItem", nullptr) : nullptr;
    Object* mold = il::alive(stored) ? il::call(stored, "get_gameObject") : nullptr;
    Object* holder = mold ? defence::empty("leet served glass", nullptr) : nullptr;
    if (!holder) return;
    v.glass.set(holder);
    bool no = false, yes = true;
    il::call(holder, "SetActive", {&no});
    Object* copy = il::callStatic(defence::unity("Object"), "Instantiate", {mold, defence::transformOf(holder)}, "Object,Transform");
    if (!il::alive(copy)) return defence::destroy(v.glass);
    if (Object* script = partIn(copy, il::cls("ScheduleOne.Storage", "StoredItem"))) il::callStatic(defence::unity("Object"), "DestroyImmediate", {script}, "Object");
    for (int i = 0; i < 8; i++) {
        Object* solid = partIn(copy, defence::unity("Collider"));
        if (!solid) break;
        il::callStatic(defence::unity("Object"), "DestroyImmediate", {solid}, "Object");
    }
    Vec3 zero{}, at = vec(place(c, (float)(g.seat - 1) * 0.68f, 0.16f)) + Vec3{0, 1.062f, 0};
    il::call(defence::transformOf(copy), "set_localPosition", {&zero});
    il::call(defence::transformOf(holder), "set_position", {&at});
    il::call(copy, "SetActive", {&yes});
    il::call(holder, "SetActive", {&yes});
}

static void pay(int id) {
    Guest* g = guestOf(crowd, id);
    if (!g || !current || !visits.count(id)) return;
    Visit& v = visits[id];
    const Counter* c = counterOf(*current, g->counter);
    if (!c) return;
    if (!canServe()) return void(npcs::talk(v.id, "Hold on a second.", {{"Here you go.", [id] { pay(id); }}}));
    Deal deal;
    Carried glass = bestFor(*g, deal);
    if (!deal.ok || !takeGlass(glass.slot)) {
        std::string line = deal.ok ? "Hm, where did it go?" : deal.text;
        npcs::talk(v.id, line, {{"Here you go.", [id] { pay(id); }}, {"One moment.", {}}});
        return;
    }
    game::addCash((float)(deal.price + deal.tip));
    sold(*current, *g, deal);
    logf("bar: sold %s for %d and %d tip", g->drink.c_str(), deal.price, deal.tip);
    std::string line = deal.text + " Here is $" + std::to_string(deal.price) + (deal.tip ? ", and $" + std::to_string(deal.tip) + " for you." : ".");
    npcs::talk(v.id, line);
    setDown(v, *c, *g);
}

static void refuse(int id) {
    Guest* g = guestOf(crowd, id);
    if (!g) return;
    npcs::talk(visits[id].id, "Fine. Another time.");
    g->left = 2;
}

static void order(Guest& g, Visit& v) {
    int id = g.id;
    std::string line = orderLine(g);
    npcs::say(v.id, line, 7);
    npcs::talk(v.id, line, {{"Here you go.", [id] { pay(id); }}, {"One moment.", {}}, {"I am not making that.", [id] { refuse(id); }}});
}

static void come(State& s, const Now& now, const std::vector<std::string>& known) {
    const Counter* c = counterOf(s, now.counter);
    Vec3 start;
    if (!c || !pathTo(*c, start)) return logf("bar: no way in for a guest");
    std::string drink = drinkFor(s, crowd, known);
    npcs::Spec spec;
    spec.place = start, spec.look = serial % 3 ? npcs::Look::Party : npcs::Look::Casual;
    spec.seed = s.seed * 31 + (unsigned)(s.day * 64 + s.today) + 7;
    npcs::Id person = npcs::spawn(spec);
    if (!person) return;
    int id = ++serial;
    Guest& g = welcome(s, crowd, id, now.counter, drink);
    visits[id].id = person;
    npcs::whenOver(person, [id](npcs::End) { lost.push_back(id); });
    npcs::walk(person, vec(seatOf(*c, g.seat)));
    logf("bar: guest %d wants %s, seat %d", id, drink.c_str(), g.seat);
}

static void lastSteps(const State& s, Guest& g, Visit& v, float dt) {
    const Counter* c = counterOf(s, g.counter);
    Object* npc = npcs::object(v.id);
    if (!c || !npc || !npcs::arrived(v.id)) return;
    Object* legs = il::call(npc, "get_Movement");
    Vec3 seat = vec(seatOf(*c, g.seat)), at = npcs::placeOf(v.id);
    if (!v.there) v.there = true, il::call(legs, "SetDestination", {&seat}, "Vector3");
    v.close += dt;
    if (flat(at, seat) > 0.45f && v.close < 4) return;
    Vec3 bar = vec(c->at);
    float quick = 0.4f;
    il::call(legs, "Stop");
    il::call(legs, "FacePoint", {&bar, &quick});
    atTheBar(g);
    order(g, v);
}

static void goHome(State& s, int id, bool unhappy) {
    Guest* g = guestOf(crowd, id);
    auto it = visits.find(id);
    if (it == visits.end()) return dismiss(crowd, id);
    if (unhappy) s.walked++;
    if (unhappy && g && g->waited > 1) npcs::say(it->second.id, "Forget it.", 4);
    npcs::silence(it->second.id);
    npcs::leave(it->second.id);
    defence::destroy(it->second.glass);
    visits.erase(it);
    dismiss(crowd, id);
}

void guestsTick(State& s, const Now& now, float dt) {
    current = &s;
    for (int id : std::exchange(lost, {})) {
        if (auto it = visits.find(id); it != visits.end()) defence::destroy(it->second.glass), visits.erase(it);
        dismiss(crowd, id);
    }
    if (now.calm)
        for (auto& g : crowd.guests)
            if (g.stage == Stage::Walking) lastSteps(s, g, visits[g.id], dt);
    Step one = step(s, crowd, now, dt);
    if (one.what == Do::Come) come(s, now, drinks::learned());
    if (one.what == Do::Remind) npcs::say(visits[one.guest].id, "Is my drink coming?", 4);
    if (one.what == Do::Go || one.what == Do::GiveUp) goHome(s, one.guest, one.what == Do::GiveUp);
}

void guestsLeave() {
    for (auto& [id, v] : visits) defence::destroy(v.glass);
    visits.clear(), lost.clear();
    crowd = {}, current = nullptr;
}
}
