#include "swat.hpp"
#include "defence_arms.hpp"
#include "npcs.hpp"
#include "raid_road.hpp"
#include "swat_core.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <utility>

namespace swat {
struct Man { npcs::Id id = 0; bool aboard = false, armed = false; float asked = -99; };
struct Team {
    std::string who;
    il::Held van;
    std::vector<Man> men;
    Squad squad;
    Vec3 goal;
};
static auto& teams = *new std::vector<std::unique_ptr<Team>>;
static std::map<std::string, Alarm> alarms;
static float clockNow;
static unsigned serial;

static bool yes(Object* o, const char* getter) { return il::value(il::call(o, getter), false); }
static Object* bodyOf(const Man& m) {
    Object* body = npcs::object(m.id);
    return body && yes(body, "get_IsConscious") ? body : nullptr;
}
static Object* crimesOf(Object* player) {
    Object* c = il::alive(player) ? il::get<Object*>(player, "CrimeData", nullptr) : nullptr;
    return il::alive(c) ? c : nullptr;
}
static Vec3 lastSeen(const crime::Suspect& s) { return il::value(il::call(crimesOf(s.player), "get_LastKnownPosition"), s.at); }

static bool fighting(Object* body) {
    Object* mind = il::call(body, "get_Behaviour");
    Object* fight = il::alive(mind) ? il::get<Object*>(mind, "CombatBehaviour", nullptr) : nullptr;
    return il::alive(fight) && il::get<bool>(fight, "<Enabled>k__BackingField", false);
}
static void calm(Object* body) {
    Object* mind = il::call(body, "get_Behaviour");
    Object* fight = il::alive(mind) ? il::get<Object*>(mind, "CombatBehaviour", nullptr) : nullptr;
    if (il::alive(fight)) il::call(fight, "Disable_Server");
}

static road::Model vanModel() {
    road::Model best;
    for (auto& m : road::models())
        if (m.code == "veeper" || (best.code != "veeper" && m.seats > best.seats)) best = m;
    return best;
}

static Vec3 besides(Object* van, int seat) {
    Object* t = il::call(van, "get_transform");
    Vec3 right = il::value(il::call(t, "get_right"), Vec3{1, 0, 0}), ahead = il::value(il::call(t, "get_forward"), Vec3{0, 0, 1}), found;
    Vec3 at = road::spotOf(van) + right * (seat % 2 ? 2.2f : -2.2f) + ahead * (1.f - 1.1f * (float)(seat / 2));
    return road::ground(at, 2.5f, found) ? found : at;
}

static bool send(const crime::Suspect& s, const road::Model& model, std::vector<Vec3>& starts) {
    road::Spot from;
    if (!road::entry(lastSeen(s), starts, from)) return logf("swat: no hidden place on the road to start from"), false;
    Object* van = road::make(model.code, from);
    if (!van) return logf("swat: the van could not be made"), false;
    starts.push_back(from.at);
    auto t = std::make_unique<Team>();
    t->who = s.code, t->van.set(van);
    int black = 0;
    il::call(van, "SendOwnedColor", {&black});
    for (int i = 0; i < std::min(model.seats, menMost); i++) {
        npcs::Spec spec;
        spec.name = "SWAT Officer", spec.look = npcs::Look::Swat, spec.sex = npcs::Sex::Male, spec.health = 160, spec.place = besides(van, i), spec.seed = ++serial * 7919u + 29;
        if (npcs::Id id = npcs::spawn(spec)) t->men.push_back({id});
    }
    logf("swat: a %s with %d men starts %.0f m away", model.code.c_str(), (int)t->men.size(), road::flat(from.at, s.at));
    bool any = !t->men.empty();
    teams.push_back(std::move(t));
    return any;
}

static void board(Team& t) {
    for (auto& m : t.men) {
        Object* body = bodyOf(m);
        if (!body || (m.aboard = yes(body, "get_IsInVehicle"))) continue;
        Vec3 at = npcs::placeOf(m.id), van = road::spotOf(t.van.object);
        if (road::flat(at, van) < 5) npcs::wait(m.id), il::call(body, "EnterVehicle", {nullptr, t.van.object}), m.aboard = yes(body, "get_IsInVehicle");
        else if (clockNow - m.asked > 3) m.asked = clockNow, npcs::walk(m.id, besides(t.van.object, int(&m - t.men.data())), true);
    }
}

static void attack(Team& t, const crime::Suspect& s) {
    Object* local = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "Local", &local);
    bool seen = false;
    for (auto& m : t.men) {
        Object* body = bodyOf(m);
        if (!body) continue;
        if (!std::exchange(m.armed, true)) defence::arms::ready(body, 3);
        bool sees = crime::sees(body, s.at);
        seen |= sees;
        if (fighting(body) || clockNow - m.asked < 2) continue;
        m.asked = clockNow;
        defence::arms::hold(body, 3);
        if (sees && road::flat(npcs::placeOf(m.id), s.at) < 45) npcs::fight(m.id, s.player);
        else {
            int i = int(&m - t.men.data());
            Vec3 want = lastSeen(s) + Vec3{std::sin((float)i * 1.05f) * 3, 0, std::cos((float)i * 1.05f) * 3}, found;
            npcs::walk(m.id, road::ground(want, 4, found) ? found : want, true);
        }
    }
    bool fresh = true;
    if (seen && s.player == local) il::call(crimesOf(s.player), "RecordLastKnownPosition", {&fresh});
}

static void getOut(Team& t) {
    road::halt(t.van.object);
    for (auto& m : t.men)
        if (Object* body = bodyOf(m); body && yes(body, "get_IsInVehicle")) il::call(body, "ExitVehicle"), m.aboard = false, m.asked = clockNow - 1;
    logf("swat: the men get out");
}

static void retreat(Team& t) {
    for (auto& m : t.men)
        if (Object* body = bodyOf(m)) calm(body), m.asked = -99;
}

static void driveOff(Team& t) {
    road::Spot to;
    if (road::away(road::spotOf(t.van.object), to)) road::drive(t.van.object, to.at, false, true);
}

static void end(Team& t) {
    bool gone = il::alive(t.van.object) && road::watcher(road::spotOf(t.van.object)) > 90 && road::hidden(road::spotOf(t.van.object));
    for (auto& m : t.men) {
        if (!bodyOf(m)) continue;
        if (m.aboard && gone) npcs::remove(m.id);
        else npcs::leave(m.id);
    }
    if (il::alive(t.van.object)) road::abandon(t.van.object);
    t.van.set(nullptr);
    logf("swat: over");
}

static bool live(Team& t, const std::vector<crime::Suspect>& all, bool on, float dt) {
    const crime::Suspect* s = crime::suspectOf(all, t.who);
    Eye e;
    e.van = il::alive(t.van.object), e.wanted = on && s && s->level > 0 && !s->away;
    if (e.van && (t.squad.phase == Phase::Load || t.squad.phase == Phase::Back)) board(t);
    for (auto& m : t.men)
        if (npcs::exists(m.id) && (!npcs::object(m.id) || bodyOf(m))) e.standing++, e.aboard += m.aboard;
    if (e.van) {
        Vec3 at = road::spotOf(t.van.object);
        e.speed = road::speedOf(t.van.object), e.watcher = road::watcher(at), e.hidden = t.squad.phase == Phase::Leaving && road::hidden(at);
        if (s) e.away = road::flat(at, lastSeen(*s));
    }
    if (s) {
        e.driving = s->inCar;
        Object* net = s->inCar ? il::call(s->player, "get_CurrentVehicle") : nullptr;
        if (il::alive(net)) e.target = road::speedOf(il::call(net, "GetComponent", {il::typeOf(il::cls("ScheduleOne.Vehicles", "LandVehicle"))}, "Type"));
    }
    switch (step(t.squad, e, dt)) {
        case Act::Drive: {
            Vec3 to = s ? lastSeen(*s) : t.goal;
            road::drive(t.van.object, to, true, road::flat(to, t.goal) > 12), road::lights(t.van.object);
            t.goal = to;
            break;
        }
        case Act::GetOut: getOut(t); break;
        case Act::GoBack: retreat(t); break;
        case Act::DriveOff: driveOff(t); break;
        case Act::End: end(t); return false;
        default: break;
    }
    if (t.squad.phase == Phase::Out && s) attack(t, *s);
    return true;
}

void tick(const std::vector<crime::Suspect>& all, bool on, float dt) {
    clockNow += dt;
    for (auto& s : all) {
        bool due = alarms[s.code].step(on && !s.away ? s.level : 0, dt);
        if (!due || !npcs::ready() || std::any_of(teams.begin(), teams.end(), [&](auto& t) { return t->who == s.code; })) continue;
        road::Model model = vanModel();
        int count = vans(crime::bountyOf(s.code), menMost * vansMost - menMost * (int)teams.size(), model.seats), came = 0;
        std::vector<Vec3> starts;
        for (int i = 0; i < count; i++) came += send(s, model, starts);
        if (came) crime::tell(s.code, "SWAT has been called in.");
    }
    std::erase_if(teams, [&](auto& t) { return !live(*t, all, on, dt); });
}

void leave() {
    for (auto& t : teams) t->van.set(nullptr);
    teams.clear(), alarms.clear();
}
}
