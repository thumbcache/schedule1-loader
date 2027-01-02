#include "fights_vault.hpp"
#include "gangs.hpp"
#include "il2cpp.hpp"
#include "inventory_slot.hpp"
#include "moves.hpp"
#include "moves_fall.hpp"
#include "moves_math.hpp"
#include "style.hpp"
#include "toll_game.hpp"
#include "toll_poses.hpp"
#include "spew.hpp"
#include "spew_core.hpp"
#include "trips.hpp"
#include "use_voice.hpp"
#include "weapons.hpp"
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <random>

namespace toll {
Options opt;

enum class Act { None, Sick, Kneel, Kit, Inject };
enum class Cause { Alcohol, Drugs, Both };
struct State {
    Crisis crisis;
    Fits fits;
    Taker taker;
    Giver giver;
    Act act = Act::None;
    float actTime = 0, sickRest = 0, told = 0, breathing = 0, out = 0, groggy = 0, holdTime = 0, offerAge = 9, checked = 0;
    bool applied = false, forced = false, roused = false, people = false, dead = false, stopped = false, letGo = true;
    V way{0, 0, 1}, stand;
    std::string title, under, shownCause;
    Cause cause = Cause::Alcohol;
    int minute = -1;
    std::vector<std::string> owed;
    std::string worry;
    float worryAge = 9;
};
static State s;
static Patient offered;
static nights::Vault vault{L"leet-toll.ini", "toll"};
static std::optional<std::pair<Loads, Crisis>> restored;
static std::atomic<int> stageNow{0}, pressed{0};
static std::atomic<float> dangerNow{0};
static std::atomic<bool> lying{false}, busy{false}, inWindow{false}, curable{false};

Stage alcoholStage() { return (Stage)stageNow.load(); }
float danger() { return dangerNow; }
bool down() { return lying; }
bool acting() { return busy; }

static bool flag(Object* o, const char* name) { return il::get<bool>(o, name, false); }
static float roll() {
    static std::mt19937 dice{std::random_device{}()};
    return std::uniform_real_distribution<float>(0, 1)(dice);
}
static Object* healthOf(Object* player) {
    Object* health = il::get<Object*>(player, "Health", nullptr);
    return il::alive(health) ? health : nullptr;
}
static bool alive(Object* player) {
    Object* health = healthOf(player);
    return !health || il::value(il::call(health, "get_IsAlive"), true);
}
static Rules rules() { return {opt.mode.load(), std::clamp(opt.strength.load() / 100, 0.5f, 2.f)}; }
static int minuteNow() {
    Object* time = il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager"));
    return time ? il::value(il::call(time, "GetTotalMinSum"), -1) : -1;
}
static Object* carOf(const Frame& f) {
    Object* car = il::get<Object*>(f.move, "<CurrentVehicle>k__BackingField", nullptr);
    return il::alive(car) ? car : nullptr;
}
static void say(const std::string& title, const std::string& under, float seconds) { s.title = title, s.under = under, s.told = seconds; }

namespace items {
static std::vector<Object*> slots() {
    Object* inventory = il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerInventory"));
    auto all = inventory ? il::list(il::get<Object*>(inventory, "hotbarSlots", nullptr)) : std::vector<Object*>{};
    if (inventory) inv::backpack(all);
    return all;
}
static Object* itemIn(Object* slot) { return slot ? il::call(slot, "get_ItemInstance") : nullptr; }

int count(const std::string& id) {
    int sum = 0;
    for (Object* slot : slots())
        if (Object* item = itemIn(slot); item && weapons::idOf(item) == id) sum += il::value(il::call(slot, "get_Quantity"), 0);
    return sum;
}

std::string held() {
    Object* inventory = il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerInventory"));
    Object* item = inventory ? il::call(inventory, "get_EquippedItem") : nullptr;
    return item ? weapons::idOf(item) : "";
}

bool useUp(const std::string& id) {
    Object* inventory = il::singleton(il::cls("ScheduleOne.PlayerScripts", "PlayerInventory"));
    Object* first = inventory && il::get<int>(inventory, "_equippedSlotIndex", -1) >= 0 ? il::call(inventory, "get_equippedSlot") : nullptr;
    auto all = slots();
    if (first) all.insert(all.begin(), first);
    for (Object* slot : all) {
        Object* item = itemIn(slot);
        if (!item || weapons::idOf(item) != id) continue;
        bool internal = false;
        int gone = -1;
        il::call(slot, "ChangeQuantity", {&gone, &internal});
        if (slot == first) il::call(inventory, "Reequip");
        return true;
    }
    return false;
}
}

static void settle(bool now = false) {
    if (s.owed.empty() || (nights::saving() && !now)) return;
    for (auto& id : s.owed) logf("toll: %s %s", id.c_str(), items::useUp(id) ? "used up" : "was gone");
    s.owed.clear();
}
static int carried(const std::string& id) { return items::count(id) - (int)std::count(s.owed.begin(), s.owed.end(), id); }

bool carriesNaloxone() { return carried(items::naloxone) > s.giver.open(); }
void offerHelp(const Patient& patient) { offered = patient, s.offerAge = 0; }

void holding(const substances::Dose* dose) {
    s.worryAge = 9;
    if (!dose || !couldKill(trips::loads(), *dose, rules())) return;
    s.worry = "This could kill you", s.worryAge = 0;
}

static std::string refusal(Answer a) {
    switch (a) {
    case Answer::NoNeed: return "Naloxone would do nothing right now.";
    case Answer::Already: return "A second one will not buy more time.";
    case Answer::TooLate: return "It is too late for that.";
    case Answer::Away: return "You were too far away.";
    default: return "";
    }
}

static Answer wouldHelp() {
    Loads loads = trips::loads();
    Crisis copy = s.crisis;
    return copy.inject(loads, rules(), true);
}

static Answer injected(bool self) {
    Answer a = Answer::None;
    trips::change([&](Loads& l) { a = s.crisis.inject(l, rules(), self); });
    if (a == Answer::Works) s.groggy = 25, say("The downers let go of you", "You are groggy. Take it slow.", 6);
    if (a == Answer::Stretches) say("That buys you some time", "It does not stop the drink or the uppers. Get them out of you.", 6);
    logf("toll: naloxone %s, answer %d", self ? "on yourself" : "from a friend", (int)a);
    return a;
}

static void begin(Act act) { s.act = act, s.actTime = 0, s.applied = false; }

static void cure(const Frame& f) {
    if (s.act != Act::None || substances::consuming() || carOf(f)) return;
    bool helps = refusal(wouldHelp()).empty();
    if (carried(items::naloxone) > s.giver.open() && helps) {
        auto done = [] {
            if (Answer a = injected(true); refusal(a).empty()) s.owed.push_back(items::naloxone);
            else say(refusal(a), "", 3);
        };
        if (substances::consume({substances::Kind::Weed, substances::Way::Swallow, 0, 1, items::naloxone}, done)) begin(Act::Inject);
        return;
    }
    if (!inWindow || carried(items::kit) <= 0) return void(helps ? void() : say(refusal(wouldHelp()), "", 3));
    auto done = [] {
        trips::change([](Loads& l) { l.treat(); });
        s.owed.push_back(items::kit);
        say("That helps a little", "", 4);
    };
    if (substances::consume({substances::Kind::Weed, substances::Way::Swallow, 0, 0.5f, items::kit}, done)) begin(Act::Kit);
}

static bool canBeSick(const Loads& l) { return l.of(Group::Alcohol) + l.coming(Group::Alcohol) > 2; }

static void throwUp(const Frame& f, bool forced) {
    if (s.act != Act::None || s.sickRest > 0 || substances::consuming()) return;
    s.forced = forced, s.stand = moves::feetNow();
    V ahead = camera::vec(camera::transformOf(f.player), "get_forward");
    s.way = use::unit({ahead.x, 0, ahead.z}, {0, 0, 1});
    begin(Act::Sick);
    logf("toll: sick%s", forced ? "" : " on purpose");
}

static void beSick(const Frame& f, float before) {
    if (!carOf(f) && moves::free()) {
        moves::Task t;
        t.figure = sick(s.actTime), t.root = {moves::feetNow(), camera::looking(s.way)}, t.stand = s.stand, t.hold = t.first = true;
        t.lean = use::turn(t.root.facing, sickLean(s.actTime));
        t.focus = t.root.at + use::turn(t.root.facing, {0, 0, 0.3f}), t.gaze = use::during(s.actTime, 0.1f, 0.7f, sickTime - 0.8f, sickTime);
        moves::work(t);
        spew::pour(t.root.at + use::turn(t.root.facing, sickMouth(s.actTime)), use::turn(t.root.facing, sickWay(s.actTime)), spew::muchAt(s.actTime), f.dt);
    }
    for (float at : {sickAt - 0.35f, sickAt + 0.95f, sickAt + 2.3f})
        if (before < at && s.actTime >= at) use::voice::retch(f.camera);
    if (!s.applied && s.actTime >= sickAt) {
        s.applied = true;
        trips::change([](Loads& l) { l.vomit(s.forced ? 0.88f : 0.6f); });
        if (!s.forced) say("That got some of it out", "", 3);
    }
    if (s.actTime >= sickTime) s.act = Act::None, s.sickRest = 10;
}

static bool interact(const Frame& f) { return f.focused && !f.covered && !f.paused && !il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "get_IsTyping"), true) && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 1) == 0 && (GetAsyncKeyState('E') & 0x8000); }

struct Near { bool any = false; std::string name; V at; uint64_t id = 0; long long crisis = 0; std::function<void()> saved; };
static Near nearest(const std::vector<Friend>& friends) {
    Near n;
    V mine = moves::feetNow();
    float best = 2.6f;
    for (auto& friendly : friends)
        if (friendly.here && friendly.report.danger() && friendly.away < best) best = friendly.away, n = {true, friendly.name, friendly.at, friendly.id, friendly.report.crisis, {}};
    if (s.offerAge < 0.4f && use::length(offered.at - mine) < best) n = {true, offered.name, offered.at, 0, 0, offered.saved};
    return n;
}

static void nurse(const Frame& f, const std::vector<Friend>& friends, View& v) {
    s.offerAge += f.dt;
    Near who = lying || s.crisis.phase == Phase::Last || !moves::free() || substances::consuming() || (s.act != Act::None && s.act != Act::Kneel) ? Near{} : nearest(friends);
    bool waiting = who.any && who.id && s.giver.waitingFor(who.id), key = interact(f);
    if (!key) s.letGo = true;
    if (!who.any || waiting || !key || !s.letGo || !carriesNaloxone()) {
        if (s.act == Act::Kneel) s.act = Act::None, moves::rest();
        s.holdTime = 0;
        if (who.any) v.helpTip = waiting ? "Waiting for " + who.name : carriesNaloxone() ? "Give " + who.name + " naloxone" : who.name + " needs naloxone. You have none.", v.helpHold = !waiting && carriesNaloxone();
        return;
    }
    if (s.act == Act::None) {
        begin(Act::Kneel), s.stand = moves::feetNow();
        s.way = use::unit(V{who.at.x - s.stand.x, 0, who.at.z - s.stand.z}, {0, 0, 1});
    }
    s.holdTime += f.dt;
    moves::Task t;
    t.figure = kneeling(s.holdTime, use::ramp(s.holdTime, 1.2f, 1.6f)), t.root = {moves::feetNow(), camera::looking(s.way)}, t.stand = s.stand;
    t.lean = {0, -0.62f * use::ramp(s.holdTime, 0, 0.4f), 0}, t.hold = true;
    moves::work(t);
    v.helpTip = "Give " + who.name + " naloxone", v.helpHold = true, v.progress = use::clamp01(s.holdTime / kneelTime);
    if (s.holdTime < kneelTime) return;
    s.act = Act::None, s.holdTime = 0, s.letGo = false;
    moves::rest();
    if (who.id) return void(s.giver.start(who.id, who.crisis, share::number(), carried(items::naloxone)));
    s.owed.push_back(items::naloxone);
    if (who.saved) who.saved();
    logf("toll: naloxone given to somebody");
}

static void mail(const Frame& f, std::vector<Friend>& friends) {
    std::vector<uint64_t> here;
    long long crisis = s.crisis.phase == Phase::Calm || s.crisis.phase == Phase::Panic || s.dead || s.out > 0 ? 0 : s.crisis.number;
    for (auto& friendly : friends) {
        here.push_back(friendly.id);
        for (auto& ask : friendly.report.asks)
            if (ask.to == share::self()) s.taker.hear(friendly.id, ask, crisis, friendly.here && friendly.away < 3.8f, [] { return injected(false); });
        for (auto& n : s.giver.hear(share::self(), friendly.id, friendly.report)) {
            if (n.useUp) s.owed.push_back(items::naloxone);
            say(n.useUp ? friendly.name + (n.answer == Answer::Works ? " is coming round" : " has a little more time") : refusal(n.answer), n.useUp && n.answer != Answer::Works ? "It does not stop the drink or the uppers." : "", 4);
        }
    }
    s.giver.present(here);
    for (auto& n : s.giver.step(f.dt)) say("No answer", "You still have the naloxone.", 3), (void)n;
}

static Cause causeOf(const Risk& r) { return r.alcohol > 0.25f && r.downers + r.uppers > 0.25f ? Cause::Both : r.alcohol >= r.downers + r.uppers ? Cause::Alcohol : Cause::Drugs; }
static const char* const warnings[] = {"You have had far too much", "You have taken far too much", "That mix is far too much"};
static const char* const ends[] = {"You drank far too much.", "You took far too much.", "You mixed far too much."};

static void die(const Frame& f) {
    Object* health = healthOf(f.player);
    float none = 0;
    bool ok = false;
    s.shownCause = ends[(int)s.cause];
    if (health) il::call(health, "SetHealth", {&none}, nullptr, &ok);
    logf("toll: died of it %s", ok ? "ok" : "failed");
}

static void passOut(bool alone) {
    trips::change([](Loads& l) { l.sleepOff(4); });
    s.crisis.clear();
    float lost = nights::saving() ? 0 : cashLost(gangs::cashNow(), roll());
    if (lost > 0 && !gangs::payCash((int)lost)) lost = 0;
    s.out = 7.5f, s.roused = false, s.under = lost > 0 ? "About $" + std::to_string((int)lost) + " is missing from your pocket." : alone ? "Your head is pounding." : "Your friends let you lie there.";
    logf("toll: passed out, %d dollars gone", (int)lost);
}

static void fell(const Frame& f) {
    s.stand = moves::feetNow();
    V ahead = camera::vec(camera::transformOf(f.player), "get_forward");
    s.way = use::unit({ahead.x, 0, ahead.z}, {0, 0, 1});
    if (Object* car = carOf(f)) il::call(car, "ExitVehicle"), s.stopped = true;
    if (il::alive(il::get<Object*>(f.move, "<CurrentLadder>k__BackingField", nullptr))) il::call(f.move, "DismountLadder"), s.stopped = true;
    s.act = Act::None, s.actTime = 0;
}

static void lie(const Frame& f) {
    if (carOf(f) || !moves::free()) return;
    if (s.stopped) s.stopped = false, s.stand = moves::feetNow();
    float flatNow = lyingAt(s.actTime);
    moves::Task t;
    t.figure = collapsing(s.actTime), t.root = {moves::feetNow() - s.way * (0.35f * flatNow), camera::looking(s.way)}, t.stand = s.stand;
    t.lean = {0, -1.32f * flatNow, 0}, t.hold = true, t.shared = "fall";
    moves::work(t);
}

bool peopleNear(const Frame&, V at) {
    Object* all = nullptr;
    il::getStatic(il::cls("ScheduleOne.NPCs", "NPCManager"), "NPCRegistry", &all);
    for (Object* npc : il::list(all)) {
        if (!il::alive(npc) || !il::value(il::call(npc, "get_IsConscious"), false)) continue;
        Object* t = camera::transformOf(npc);
        if (t && use::length(camera::vec(t, "get_position") - at) < 9) return true;
    }
    return false;
}

static void event(const Frame& f, Event e, const Risk& risk, bool alone) {
    bool deadly = risk.deadly >= 0.8f;
    if (e == Event::Warned || e == Event::LastCall) s.cause = causeOf(risk);
    switch (e) {
    case Event::Warned:
        s.crisis.number = std::max(s.crisis.number + 1, share::number());
        return say(deadly ? warnings[(int)s.cause] : "This is getting too much for you", deadly ? "Stop now and let it wear off." : "It will pass. Sit it out.", 9);
    case Event::Panicked: return say("Everything is closing in on you", "It cannot kill you. It only feels like it.", 8);
    case Event::PanicOver: return say("It is letting go of you", "", 5);
    case Event::Fell: return fell(f);
    case Event::Eased: return say("You pull through", "Leave it at that for tonight.", 5);
    case Event::Woke:
        moves::rest();
        return say("You come round", "You are still weak.", 5);
    case Event::Died: return die(f);
    case Event::PassedOut: {
        fell(f);
        if (lying) s.actTime = 2;
        return passOut(alone);
    }
    default: return;
    }
}

static void fits(const Frame& f, bool calm) {
    Object* controller = il::get<Object*>(f.move, "Controller", nullptr);
    V speed = il::alive(controller) ? camera::vec(controller, "get_velocity") : V{};
    bool moving = std::hypot(speed.x, speed.z) > 1 && moves::free();
    Fit fit = opt.fits ? s.fits.step(alcoholStage(), moving, flag(f.move, "<IsSprinting>k__BackingField"), f.dt, roll()) : Fit::None;
    if (fit == Fit::None) return;
    if (fit == Fit::Hiccup) {
        float shake = trips::opt.gentle ? 0.05f : 0.18f, time = 0.14f;
        bool fade = true;
        use::voice::hiccup(f.camera);
        if (!f.covered) il::call(f.camera, "StartCameraShake", {&shake, &time, &fade});
    }
    if (!calm || carOf(f) || f.gun || f.covered || moves::doing().act != moves::Act::None) return;
    if (fit == Fit::Stumble) walk::kick(f, alcoholStage() >= Stage::Wasted ? 1.7f : 1.0f);
    if (fit == Fit::Fall) moves::fall::start({speed.x, 0, speed.z}, 0.12f, 1.3f);
    if (fit == Fit::Sick) throwUp(f, true);
}

static void waking(const Frame& f, bool alone) {
    float before = s.out;
    s.out = std::max(0.f, s.out - f.dt), s.actTime += f.dt;
    if (!s.roused && s.out < 4.2f) {
        s.roused = true;
        wake::rouse(f, alone);
        s.minute = minuteNow(), s.stopped = true;
    }
    if (s.out > 1.8f) lie(f);
    if (before > 1.8f && s.out <= 1.8f) {
        moves::rest();
        s.title = "You wake up with no idea what happened", s.told = 7;
    }
}

static void passTime() {
    int now = minuteNow();
    if (now >= 0 && s.minute >= 0 && now - s.minute > 5) trips::slept((float)(now - s.minute));
    if (now >= 0) s.minute = now;
}

static void restore() {
    if (!restored) return;
    trips::change([](Loads& l) { l = restored->first; });
    s.crisis = restored->second, restored.reset();
    s.crisis.number = share::number(), s.minute = minuteNow();
    s.cause = causeOf(riskOf(trips::loads(), rules()));
    if (s.crisis.phase == Phase::Last) say(warnings[(int)s.cause], "", 6);
    logf("toll: levels read, phase %d", (int)s.crisis.phase);
}

static void sounds(const Frame& f, const Signs& signs) {
    s.breathing -= f.dt;
    if (signs.breath < 0.2f || s.breathing > 0) return;
    use::voice::slowBreath(f.camera, std::min(0.9f, 0.35f + 0.6f * signs.breath));
    s.breathing = 3.6f + 1.4f * signs.breath;
}

static void words(const std::vector<Friend>& friends, const Loads& loads, View& v) {
    if (s.told > 0) v.title = s.title, v.under = s.under, v.strength = std::min(1.f, s.told * 2);
    Phase phase = s.crisis.phase;
    if (phase == Phase::Last) {
        v.title = "You are about to pass out", v.under = "Do something now. " + std::to_string((int)std::ceil(s.crisis.left)) + " seconds.", v.strength = 1;
        v.sick = canBeSick(loads) && s.sickRest <= 0 && s.act == Act::None;
    }
    bool free = s.act == Act::None && (phase == Phase::Last || phase == Phase::Signs) && s.out <= 0;
    if (free && carried(items::naloxone) > 0 && refusal(wouldHelp()).empty()) v.cure = true, v.cureText = "Use naloxone";
    else if (free && phase == Phase::Last && carried(items::kit) > 0) v.cure = true, v.cureText = "Use the first aid kit";
    curable = v.cure;
    if (phase == Phase::Down) {
        bool someone = std::any_of(friends.begin(), friends.end(), [](const Friend& o) { return o.here; });
        v.title = "You collapsed", v.under = someone ? "A friend can still reach you. " + std::to_string((int)std::ceil(s.crisis.left)) + " seconds." : "", v.strength = 1;
    }
    if (s.dead && !s.shownCause.empty()) v.title = s.shownCause, v.under = "", v.strength = 1;
    if (s.worryAge < 0.5f && phase != Phase::Down && !s.dead) v.deadly = true;
    for (auto& o : friends)
        if (o.here && o.report.danger() && o.away < 120) v.friends = o.name + (o.report.phase == Phase::Signs ? " has had far too much" : " is overdosing") + ", " + std::to_string((int)o.away) + " m away";
}

static bool clicked(const Frame& f) {
    static bool was;
    int primary = 0;
    bool now = f.focused && !f.covered && !f.paused && il::value(il::callStatic(il::cls("ScheduleOne", "GameInput"), "GetButton", {&primary}), false), edge = now && !was;
    was = now;
    return edge;
}

static void inHand(const Frame& f, View& v) {
    static float age;
    bool click = clicked(f), mine = items::held() == items::naloxone;
    age = mine ? age + f.dt : 0;
    if (!mine || s.act != Act::None || lying || s.out > 0 || s.dead || substances::consuming()) return;
    std::string no = refusal(wouldHelp());
    v.tip = !no.empty() ? "You do not need this now. Hold E next to somebody who does." : "Left click to use";
    if (click && age > 0.25f && il::value(il::call(f.camera, "get_ActiveUIElementCount"), 1) == 0) cure(f);
}

static void tick(const Frame& f) {
    if (!f.host) vault.close();
    if (!il::alive(f.player) || !il::alive(f.move) || !il::alive(f.camera) || !il::alive(f.inventory)) return;
    restore();
    settle();
    bool wiped = trips::wiped();
    bool gone = !alive(f.player);
    if (s.dead && !gone) s.shownCause.clear();
    s.dead = gone;
    if (wiped) s.crisis.clear(), s.act = Act::None, s.out = 0, s.told = 0;
    bool asleep = flag(f.player, "<IsSleeping>k__BackingField");
    if (!f.paused) passTime();
    s.told = std::max(0.f, s.told - f.dt), s.sickRest = std::max(0.f, s.sickRest - f.dt), s.groggy = std::max(0.f, s.groggy - f.dt), s.worryAge += f.dt;
    Loads loads = trips::loads();
    Rules now = rules();
    Risk risk = riskOf(loads, now);
    stageNow = (int)stageOf(loads.of(Group::Alcohol)), dangerNow = std::min(std::max(risk.deadly, risk.mind * 0.7f), 1.5f);

    View v;
    auto& friends = share::tick(f, {s.dead ? Phase::Calm : s.crisis.phase, s.crisis.number, (int)s.crisis.left, s.giver.asks(), s.taker.replies()});
    mail(f, friends);
    bool alone = friends.empty(), helped = s.act == Act::Sick || ((s.act == Act::Kit || s.act == Act::Inject) && substances::consuming());
    if (s.crisis.phase == Phase::Down && (s.checked -= f.dt) <= 0) s.checked = 1, s.people = peopleNear(f, moves::feetNow());
    if (s.crisis.phase != Phase::Down) s.checked = 0;
    if (!s.dead && !asleep && !f.paused && s.out <= 0) {
        bool someone = std::any_of(friends.begin(), friends.end(), [](const Friend& o) { return o.here; });
        event(f, s.crisis.step(loads, now, {someone, s.people, helped, roll()}, f.dt), risk, alone);
    }
    lying = s.crisis.phase == Phase::Down || s.out > 1.8f, inWindow = s.crisis.phase == Phase::Last;
    if (s.out > 0) waking(f, alone);
    else if (s.crisis.phase == Phase::Down) s.actTime += f.dt, lie(f);
    else if (s.act != Act::None && s.act != Act::Kneel) {
        float before = s.actTime;
        s.actTime += f.dt;
        if (s.act == Act::Sick) beSick(f, before);
        else if (!substances::consuming()) s.act = Act::None;
    }
    if (int key = pressed.exchange(0); key && !lying && !s.dead) key == 'X' ? inWindow && canBeSick(loads) ? throwUp(f, false) : void() : cure(f);
    bool calm = !lying && !s.dead && !asleep && !f.paused && s.act == Act::None;
    if (!s.dead && !asleep && !f.paused && !lying) fits(f, calm && s.crisis.phase != Phase::Last);
    if (calm) wake::remember(f);
    walk::tick(f, loads, calm);
    walk::steer(f, alcoholStage());
    busy = s.act != Act::None || lying;

    Signs signs = signsOf(s.crisis, risk);
    if (s.groggy > 0) signs.dim = std::max(signs.dim, 0.35f * use::ramp(s.groggy, 0, 20)), signs.blur = std::max(signs.blur, 0.3f * use::ramp(s.groggy, 0, 20));
    if (s.out > 0) signs = {}, signs.black = s.out > 1.8f ? 0.5f + 0.5f * use::ramp(s.out, 7.5f, 6.5f) : use::ramp(s.out, 0, 1.8f), signs.breath = 0.6f, signs.heart = 0.2f;
    if (s.dead) signs = {};
    trips::warnWith(signs);
    if (!s.dead && !f.paused) sounds(f, signs);
    if (!s.dead && !asleep) inHand(f, v), nurse(f, friends, v);
    words(friends, loads, v);
    if (f.covered && s.crisis.phase != Phase::Last && s.crisis.phase != Phase::Down) v = {};
    show(std::move(v));
}

static void enter(const Frame&) {
    s = {}, stageNow = 0, dangerNow = 0, lying = busy = inWindow = curable = false;
    walk::begin(), wake::forget(), share::clear();
}

static void leave() {
    if (s.act != Act::None || lying) moves::rest();
    trips::warnWith({});
    walk::leave(), wake::forget(), share::clear();
    vault.close();
    restored.reset(), offered = {};
    s = {}, stageNow = 0, dangerNow = 0, lying = busy = inWindow = curable = false;
    show({});
}

static bool key(int vk) {
    if (lying || !(vk == 'X' ? inWindow.load() : vk == 'R' && curable.load())) return false;
    pressed = vk;
    return true;
}

void worldOpened(const std::string& name, unsigned long long worldTime) {
    vault.open(name, worldTime, [](const std::string& text) {
        std::pair<Loads, Crisis> read;
        if (!unpack(text, read.first, read.second)) return false;
        return restored = read, true;
    });
}
void beforeSave(const std::string& name, unsigned long long stamp, unsigned long long worldTime) {
    settle(true);
    vault.before(name, stamp, worldTime, restored ? pack(restored->first, restored->second) : pack(trips::loads(), s.crisis));
}
void afterSave(const std::string& name, unsigned long long worldTime) { vault.after(name, worldTime); }

static std::filesystem::path file() { return std::filesystem::path(gameDir()) / L"leet-toll.cfg"; }
static void load() {
    std::ifstream f(file());
    for (std::string line; std::getline(f, line);) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string name = line.substr(0, eq);
        float v = (float)std::atof(line.c_str() + eq + 1);
        if (!std::isfinite(v)) continue;
        if (name == "mode") opt.mode = std::clamp((int)v, 0, 2);
        if (name == "strength") opt.strength = std::clamp(v, 50.f, 200.f);
        if (name == "weave") opt.weave = std::clamp(v, 0.f, 150.f);
        if (name == "fits") opt.fits = v != 0;
    }
}
static void save() { std::ofstream(file()) << "mode=" << opt.mode << "\nstrength=" << opt.strength << "\nweave=" << opt.weave << "\nfits=" << opt.fits << '\n'; }

static void settings() {
    static bool moved;
    int mode = opt.mode;
    if (ui::gameDropdown("Taking far too much", {"Does nothing", "You can pass out", "You can die"}, mode)) opt.mode = mode, moved = true;
    ui::hintText("You are always warned first, and there is time to do something about it.");
    moved |= ui::gameSlider("How fast it gets dangerous", opt.strength, 50, 200, "%.0f%%");
    moved |= ui::gameSlider("Trouble walking straight", opt.weave, 0, 150, "%.0f%%");
    ui::hintText("Drink and drugs pull you off your line while you walk. 0% turns it off.");
    bool on = opt.fits;
    if (ui::gameTick("Hiccups, stumbling and being sick", on)) opt.fits = on, moved = true;
    ui::hintText("Swaying view and flashing are turned down under Drugs and drinks.");
    if (moved && !ImGui::IsMouseDown(0)) moved = false, save();
}

static void demo() {
    char text[16] = "";
    GetEnvironmentVariableA("LEET_TOLL", text, sizeof text);
    int scene = atoi(text);
    if (!scene) return;
    if (scene > 4) scene = 1 + GetTickCount() / 1500 % 4;
    View v;
    v.strength = 1;
    if (scene == 1) v.title = warnings[0], v.under = "Stop now and let it wear off.", v.deadly = true;
    if (scene == 2) v.title = "You are about to pass out", v.under = "Do something now. 23 seconds.", v.sick = v.cure = true, v.cureText = "Use naloxone";
    if (scene == 3) v.friends = "Alex is overdosing, 2 m away", v.helpTip = "Give Alex naloxone", v.helpHold = true, v.progress = 0.4f;
    if (scene == 4) v.title = "You collapsed", v.under = "A friend can still reach you. 31 seconds.";
    show(std::move(v));
}
}

extern const Module tollModule;
const Module tollModule{.name = "Overdose", .load = toll::load, .save = toll::save, .enter = toll::enter, .tick = toll::tick, .leave = toll::leave, .draw = toll::draw, .settings = toll::settings, .key = toll::key, .demo = toll::demo};
