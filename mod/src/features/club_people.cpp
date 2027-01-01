#include "club.hpp"
#include "npcs.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace club {
enum class Job { Buyer, Guest, Bar, Music, Bouncer, Door };
struct Place { Job job; float x, z, yaw; bool dances; };
struct Person {
    npcs::Id id = 0;
    il::Held body;
    float waited = 0;
    bool woken = false, placed = false, down = false, gone = false;
    std::string line;
};

static constexpr Place places[] = {
    {Job::Buyer, -3.6f, -1.6f, 40, true}, {Job::Buyer, -1.2f, 0.7f, 200, true}, {Job::Buyer, 0.4f, -2.2f, 310, true},
    {Job::Buyer, 1.6f, 2.5f, 0, false}, {Job::Buyer, 5.2f, -2.9f, 0, false}, {Job::Buyer, 2.2f, -2.9f, 30, false},
    {Job::Guest, -4.4f, 0.8f, 110, true}, {Job::Guest, -2.4f, -0.4f, 20, true}, {Job::Guest, -0.4f, -0.8f, 250, true},
    {Job::Guest, -2.6f, 1.6f, 160, true}, {Job::Guest, 3.4f, 2.5f, 10, false}, {Job::Guest, 5.9f, -2.7f, 270, false},
    {Job::Bar, 2.4f, 4.15f, 180, false}, {Job::Music, -6.9f, 0, 90, true}, {Job::Bouncer, 5.6f, 1.2f, 270, false}, {Job::Door, 9.6f, 1.6f, 90, false},
};
static constexpr int count = (int)std::size(places), barAt = 12, bouncer = 14;
static constexpr float rounds[][2] = {{5.6f, 1.2f}, {1.4f, 0.6f}, {0.9f, -3.2f}, {-4.9f, -3.2f}, {-5.2f, 2.2f}, {-0.1f, 2.3f}};
static constexpr const char* hellos[buyers] = {"You carrying anything tonight?", "I heard you are the one to ask.", "This music needs something extra.", "My usual guy did not show up.", "Quick, before the big one turns around.", "Whatever you have, keep it low."};

static constexpr Drink menu[] = {
    {"Beer", "leet_mix_beer", 9, 5, 5}, {"Shot", "leet_mix_shot", 12, 1, 38}, {"Long Island", "leet_mix_long_island", 48, 4, 22}, {"Soft drink", "leet_mix_soft", 6, 4, 0},
};
const Drink& drinkOf(int i) { return menu[std::clamp(i, 0, (int)std::size(menu) - 1)]; }

static Person people[count];
static Asked wish;
static bool here, trouble;
static float now, moveOn;
static int leg;

static Vec3 world(float x, float z) { return {floorAt.x + x, floorAt.y, floorAt.z + z}; }
static float flat(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }

static void aware(Object* npc, bool on) {
    Object* senses = il::alive(npc) ? il::call(npc, "get_Awareness") : nullptr;
    if (il::alive(senses)) il::call(senses, "SetAwarenessActive", {&on});
}

static void dismiss(Person& p) {
    if (p.woken) aware(p.body.object, true);
    npcs::Id id = std::exchange(p.id, 0);
    if (id) npcs::remove(id);
    p.body.set(nullptr);
    p = {};
}

static npcs::Spec specFor(int i) {
    static const char* names[] = {"Bartender", "DJ", "Bouncer", "Doorman"};
    const Place& at = places[i];
    npcs::Spec s;
    s.place = world(at.x, at.z), s.yaw = at.yaw, s.seed = 9300u + (unsigned)i;
    s.look = at.job == Job::Bouncer || at.job == Job::Door ? npcs::Look::Tough : at.job == Job::Bar ? npcs::Look::Casual : npcs::Look::Party;
    if (at.job >= Job::Bar) s.name = names[(int)at.job - (int)Job::Bar];
    if (at.job == Job::Door) s.place.y = streetAt.y;
    return s;
}

static void open() {
    int made = 0;
    for (int i = 0; i < count; i++) {
        Person& p = people[i];
        p = {};
        p.id = npcs::spawn(specFor(i));
        if (!p.id) continue;
        made++;
        npcs::whenOver(p.id, [&p, id = p.id](npcs::End how) {
            if (p.id != id) return;
            p.gone = how == npcs::End::Removed, p.down = !p.gone;
            trouble |= p.down;
        });
    }
    here = made > 0, leg = 0, moveOn = 0, trouble = false;
    logf("club: %d of %d people came", made, count);
}

void clearPeople() {
    for (auto& p : people) dismiss(p);
    here = trouble = false, wish = {};
}

static bool wake(Person& p) {
    Object* npc = p.id && !p.gone && !p.down ? npcs::object(p.id) : nullptr;
    if (!npc || p.woken) return npc != nullptr;
    p.body.set(npc);
    aware(npc, false);
    return p.woken = true;
}

static void settle(Person& p, int i) {
    const Place& at = places[i];
    Vec3 post = specFor(i).place;
    if (p.placed && flat(npcs::placeOf(p.id), post) < 1.2f) return;
    if (now - p.waited < 5) return;
    p.waited = now;
    if (flat(npcs::placeOf(p.id), post) > 1.2f) return p.placed = false, void(npcs::walk(p.id, post));
    p.placed = npcs::act(p.id, at.dances ? "Dancing" : "Idle", post, at.yaw);
    static bool told;
    if (at.dances && !told) told = true, logf("club: dancing %s", p.placed ? "ok" : "failed");
}

static void patrol(Person& p) {
    if (now < moveOn) return;
    auto& to = rounds[leg % (int)std::size(rounds)];
    moveOn = now + 9 + float(leg % 3) * 3, leg++;
    npcs::walk(p.id, world(to[0], to[1]));
}

static void say(Person& p, const std::string& line, const std::vector<npcs::Choice>& choices) {
    if (p.line == line) return;
    p.line = line;
    npcs::talk(p.id, line, choices);
}

static void offer(Person& p, int buyer, const Night& n) {
    if (!wants(n, buyer)) return say(p, n.barred ? "Not now. They are watching." : "I am good for tonight.", {});
    npcs::Sale sale = npcs::saleFor(factorOf(n, buyer));
    if (!sale.price) return say(p, std::string(hellos[buyer]) + " Bring something packed and keep it handy.", {});
    std::string line = std::string(hellos[buyer]) + " $" + std::to_string(sale.price) + " for one " + sale.name + ".";
    say(p, line, {{"Deal.", [buyer, sale] { wish = {buyer, -1, sale.price, sale.name}; }}, {"Not here.", {}}});
}

static void serve(Person& p) {
    std::vector<npcs::Choice> choices;
    for (int i = 0; i < (int)std::size(menu); i++) choices.push_back({std::string(menu[i].name) + ", $" + std::to_string(menu[i].price), [i] { wish = {-1, i, menu[i].price, {}}; }});
    choices.push_back({"Nothing, thanks.", {}});
    say(p, "What can I get you?", choices);
}

void peopleTick(const Frame& f, const Night& n, bool wanted) {
    static float wait;
    now = f.seconds;
    if ((wait += f.dt) < 0.35f) return;
    wait = 0;
    if (!wanted) return here ? clearPeople() : void();
    if (!here) open();
    bool busy = nights::talking(f);
    for (int i = 0; i < count; i++) {
        Person& p = people[i];
        if (!wake(p)) continue;
        if (i == bouncer) patrol(p);
        else settle(p, i);
        if (busy) continue;
        if (places[i].job == Job::Buyer) offer(p, i, n);
        if (places[i].job == Job::Bar) serve(p);
    }
}

bool peopleHere() { return here; }
bool troubled() { return std::exchange(trouble, false); }
Asked asked() { return std::exchange(wish, {}); }

float bouncerAway(Vec3 from, bool& looks) {
    Person& p = people[bouncer];
    looks = false;
    if (!p.woken || p.down || p.gone) return 99;
    Vec3 at = npcs::placeOf(p.id), way = il::value(il::call(il::call(p.body.object, "get_transform"), "get_forward"), Vec3{0, 0, 1});
    float away = flat(at, from);
    looks = way.x * (from.x - at.x) + way.z * (from.z - at.z) > 0.3f * away;
    return away;
}

static void speak(Person& p, const std::string& line) {
    if (p.id && !p.down && !p.gone) npcs::say(p.id, line, 5);
}
void buyerSays(int buyer, const std::string& line) {
    if (buyer >= 0 && buyer < buyers) speak(people[buyer], line);
}
void bouncerSays(const std::string& line) { speak(people[bouncer], line); }
void barSays(const std::string& line) { speak(people[barAt], line); }
}
