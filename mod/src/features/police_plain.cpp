#include "jobs_board.hpp"
#include "npcs.hpp"
#include "police.hpp"
#include <algorithm>
#include <random>
#include <utility>

namespace crime {
struct Work { Case now; npcs::Id id = 0; bool down = false; float move = 0, notice = 0; int turn = 0; };
enum class Meet { None, Coming, Talking, Going };
struct Guest { npcs::Id id = 0; Visitor who; Meet stage = Meet::None; float age = 0; bool muttered = false, answered = false; };

static std::vector<Case> open_;
static Work work;
static Guest guest;
static float untilGuest = 420;
static int honest;

static int dice(int n) {
    static std::mt19937 rng(std::random_device{}());
    return n > 0 ? int(rng() % n) : 0;
}

static bool placeBy(Vec3 at, float least, const std::vector<Suspect>& all, Vec3& out) {
    float best = 110;
    for (auto& p : jobs::places) {
        Vec3 v{p.at.x, p.at.y, p.at.z};
        float away = flat(spot(at), spot(v));
        bool watched = std::any_of(all.begin(), all.end(), [&](const Suspect& s) { return flat(spot(s.at), spot(v)) < least; });
        if (away < best && !watched) best = away, out = v;
    }
    return best < 110;
}

void open(const Case& c) {
    if (open_.size() < 3) open_.push_back(c);
}

static bool begin(const std::vector<Suspect>& all) {
    Vec3 from;
    if (!placeBy(vec(work.now.at), 25, all, from)) return false;
    static const char* const names[] = {"Detective Harlan", "Detective Voss", "Detective Quill"};
    npcs::Spec spec;
    spec.name = names[dice(3)], spec.place = from, spec.look = npcs::Look::Office;
    work.id = npcs::spawn(spec);
    if (!work.id) return false;
    npcs::whenOver(work.id, [id = work.id](npcs::End) {
        if (work.id == id) work.down = true;
    });
    npcs::talk(work.id, "I am looking into something that happened here. Did you see anything?", {{"No.", {}}});
    npcs::walk(work.id, vec(work.now.at));
    tell(work.now.who, std::string("A detective is looking into the ") + deedNames[(int)work.now.deed] + ". Stay away from there for a while.");
    logf("police: a detective comes for a %s", deedNames[(int)work.now.deed]);
    return true;
}

static void stroll(float dt) {
    static const float round[][2] = {{0, 0}, {6, 3}, {-4, 6}, {-6, -4}, {4, -6}};
    if ((work.move -= dt) > 0 || !npcs::arrived(work.id)) return;
    work.move = 9;
    auto& r = round[++work.turn % 5];
    npcs::walk(work.id, {work.now.at.x + r[0], work.now.at.y, work.now.at.z + r[1]});
}

static void endCase(const char* word) {
    logf("police: the detective's case is %s", word);
    if (work.id && !work.down) npcs::silence(work.id), npcs::leave(work.id);
    work = {};
}

static bool spotted(const std::vector<Suspect>& all) {
    const Suspect* s = suspectOf(all, work.now.who);
    Object* person = npcs::object(work.id);
    if (!s || !person || s->away || s->home) return false;
    Vec3 at = npcs::placeOf(work.id);
    return flat(spot(s->at), work.now.at) < 45 && flat(spot(at), spot(s->at)) < knowsWithin && sees(person, s->at);
}

static void detective(const std::vector<Suspect>& all, float dt) {
    if (work.now.who.empty()) {
        if (open_.empty()) return;
        work.now = open_.front(), open_.erase(open_.begin());
    }
    bool seen = work.id && spotted(all);
    work.notice -= dt;
    if (seen && work.notice <= 0) work.notice = 20, npcs::say(work.id, "Haven't I seen you before?");
    Turn t = step(work.now, work.id && !work.down && npcs::exists(work.id), seen, dt);
    if (t == Turn::Come && !begin(all)) return endCase("dropped, nobody could come");
    if (t == Turn::Go) {
        if (!work.down) tell(work.now.who, std::string("The detective gave up on the ") + deedNames[(int)work.now.deed] + ".");
        return endCase("cold");
    }
    if (t == Turn::Proven) {
        npcs::say(work.id, "It was you! Stay where you are!");
        take({0, work.now.who, work.now.deed, spot(npcs::placeOf(work.id)), 2, 0, true});
        return endCase("proven");
    }
    if (work.id) stroll(dt);
}

static bool free(const Frame& f, const Suspect& s) { return !f.covered && !s.away && !s.inCar && !s.home && !s.level; }

static void part(const char* line) {
    if (line) npcs::say(guest.id, line);
    npcs::silence(guest.id), npcs::leave(guest.id);
    guest.stage = Meet::Going, guest.age = 0;
}

static void deal(const std::string& code, Vec3 at, const npcs::Sale& sale) {
    if (guest.stage != Meet::Talking) return;
    if (!guest.who.police) return part(npcs::sellOne(sale, guest.who.factor) ? "Nice. See you around." : "Where did it go? Forget it.");
    logf("police: sold to an undercover officer");
    npcs::say(guest.id, "Police! Do not move!");
    npcs::silence(guest.id), npcs::follow(guest.id);
    guest.stage = Meet::Going, guest.age = -20;
    take({0, code, Deed::Dealing, spot(at), 2, 0, true});
}

static void bargain(const std::string& code, Vec3 at, const std::string& line) {
    npcs::Sale sale = npcs::saleFor(guest.who.factor);
    if (!sale.price) return part("You have nothing for me. Never mind.");
    std::vector<npcs::Choice> choices{{"Deal.", [code, at, sale] { deal(code, at, sale); }}};
    if (!guest.answered) choices.push_back({"Who sent you?", [code, at] { guest.answered = true, bargain(code, at, guest.who.answer); }});
    choices.push_back({"Not interested.", [] { part("Your loss."); }});
    npcs::talk(guest.id, line + " $" + std::to_string(sale.price) + " for one " + sale.name + ".", choices);
}

static void arrive(const Suspect& me) {
    npcs::Sale sale = npcs::saleFor(guest.who.factor);
    Vec3 from;
    if (!sale.price || !placeBy(me.at, 20, {me}, from)) return void(untilGuest = 45);
    guest = {};
    guest.who = visitor(sendPolice(bountyOf(me.code), honest, dice), dice);
    npcs::Spec spec;
    spec.place = from, spec.look = guest.who.police ? npcs::Look::Casual : dice(2) ? npcs::Look::Street : npcs::Look::Casual;
    guest.id = npcs::spawn(spec);
    untilGuest = 420.f + dice(300);
    if (!guest.id) return;
    honest = guest.who.police ? 0 : honest + 1;
    npcs::whenOver(guest.id, [id = guest.id](npcs::End) {
        if (guest.id == id) guest = {};
    });
    npcs::follow(guest.id, me.player);
    guest.stage = Meet::Coming;
    logf("police: a buyer comes over, %d signs", count(guest.who.signs));
}

static void meet(const Frame& f, const Suspect& me, float dt) {
    guest.age += dt;
    float away = flat(spot(npcs::placeOf(guest.id)), spot(me.at));
    if (guest.stage == Meet::Going) {
        if (guest.age > 0 && guest.age <= dt) npcs::leave(guest.id);
        if (guest.age > 5) guest = {};
        return;
    }
    if (me.level || me.away || me.inCar || me.home || guest.age > 75) return part(nullptr);
    if (guest.stage == Meet::Talking || !npcs::object(guest.id)) return;
    if (away < 14 && !guest.who.mutter.empty() && !std::exchange(guest.muttered, true)) npcs::say(guest.id, guest.who.mutter, 4);
    if (away > 3.5f || f.covered) return;
    guest.stage = Meet::Talking, guest.age = 0;
    npcs::wait(guest.id);
    npcs::say(guest.id, guest.who.greeting, 5);
    bargain(me.code, me.at, guest.who.greeting);
}

static void buyers(const Frame& f, const std::vector<Suspect>& all, float dt) {
    std::string code = codeOf(f.player);
    const Suspect* me = suspectOf(all, code);
    if (!me) return;
    if (guest.id) return meet(f, *me, dt);
    if (free(f, *me) && (untilGuest -= dt) <= 0) arrive(*me);
}

void plainTick(const Frame& f, const std::vector<Suspect>& all, float dt) {
    if (!options.enabled || !options.plain || !npcs::ready()) {
        if (work.id && !work.down) npcs::leave(work.id);
        if (guest.id) npcs::leave(guest.id);
        return plainLeave();
    }
    detective(all, dt);
    buyers(f, all, dt);
}

void plainLeave() {
    open_.clear();
    work = {}, guest = {};
    untilGuest = 420, honest = 0;
}
}
