#include "townjobs.hpp"
#include "defence_arms.hpp"
#include "npcs.hpp"
#include "police.hpp"
#include "raid_road.hpp"
#include "security_core.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace security {
struct Post { const char* name; Vec3 at; int most; };
static const Post posts[] = {{"bank", {80, 0, 36.59f}, 2}, {"casino", {8.14f, 0.1f, 92.95f}, 2}, {"dealership", {39.76f, 0, -42.2f}, 1}, {"corporate plaza", {57.23f, 0.1f, 79.61f}, 1}, {"courthouse", {71.71f, 0.09f, 24.63f}, 1}};
struct Guard {
    npcs::Id id = 0;
    int post = 0, step = 0;
    float wait = 0, asked = -99;
    Temper temper;
    std::string who;
};
struct Beat { std::vector<Vec3> points; bool tried = false; float rest[2] = {}; };
static auto& guards = *new std::vector<Guard>;
static Beat beats[std::size(posts)];
static float clockNow;
static unsigned serial;

static Object* fightOf(Object* body) {
    Object* mind = body ? il::call(body, "get_Behaviour") : nullptr;
    Object* fight = il::alive(mind) ? il::get<Object*>(mind, "CombatBehaviour", nullptr) : nullptr;
    return il::alive(fight) ? fight : nullptr;
}

static const std::vector<Vec3>& beatOf(int post) {
    Beat& b = beats[post];
    if (std::exchange(b.tried, true)) return b.points;
    for (float reach : {5.f, 9.f, 13.f})
        for (int i = 0; i < 8; i++) {
            float turn = (float)i * 0.7854f;
            Vec3 want = posts[post].at + Vec3{std::sin(turn) * reach, 0, std::cos(turn) * reach}, found;
            if (!road::ground(want, 1.2f, found) || std::fabs(found.y - posts[post].at.y) > 1.5f || road::blocked(posts[post].at + Vec3{0, 1, 0}, found + Vec3{0, 1, 0})) continue;
            if (std::none_of(b.points.begin(), b.points.end(), [&](Vec3 o) { return road::flat(o, found) < 4; })) b.points.push_back(found);
        }
    std::sort(b.points.begin(), b.points.end(), [&](Vec3 p, Vec3 q) { return std::atan2(p.x - posts[post].at.x, p.z - posts[post].at.z) < std::atan2(q.x - posts[post].at.x, q.z - posts[post].at.z); });
    if (b.points.empty()) b.points.push_back(posts[post].at);
    logf("security: %d points to walk at the %s", (int)b.points.size(), posts[post].name);
    return b.points;
}

static void hire(int post) {
    auto& points = beatOf(post);
    Guard g;
    g.post = post, g.step = rand() % (int)points.size();
    npcs::Spec s;
    s.name = "Security", s.look = npcs::Look::Guard2, s.health = 120, s.place = points[(size_t)g.step], s.seed = ++serial * 7919u + (unsigned)post * 31 + 5;
    g.id = npcs::spawn(s);
    if (!g.id) return;
    static const char* const lines[] = {"Private security. Keep it civil.", "Cameras are on, and so am I.", "Nothing to see here. Move along."};
    npcs::talk(g.id, lines[serial % 3]);
    npcs::whenOver(g.id, [post](npcs::End how) {
        if (how == npcs::End::Removed) return;
        auto& rest = beats[post].rest;
        (rest[0] > rest[1] ? rest[1] : rest[0]) = back;
    });
    guards.push_back(g);
}

void heard(Vec3 at, const std::string& who, bool seen) {
    for (auto& g : guards) {
        if (!npcs::object(g.id) || !g.temper.hear(road::flat(npcs::placeOf(g.id), at), seen)) continue;
        g.who = who, g.asked = -99;
        npcs::say(g.id, "Hey! Stop right there!", 3);
        logf("security: a guard at the %s reacts", posts[g.post].name);
    }
}

static void calm(Guard& g) {
    if (Object* fight = fightOf(npcs::object(g.id))) il::call(fight, "Disable_Server");
    g.who.clear(), g.wait = 2;
    npcs::walk(g.id, beatOf(g.post)[(size_t)g.step]);
}

static void chase(Guard& g, const std::vector<crime::Suspect>& all, float dt) {
    const crime::Suspect* s = crime::suspectOf(all, g.who);
    Object* body = npcs::object(g.id);
    float away = s ? road::flat(npcs::placeOf(g.id), s->at) : 1e9f;
    if (g.temper.step(away, !s || s->away, dt)) return calm(g);
    Object* fight = fightOf(body);
    if (!fight || clockNow - g.asked < 2 || il::get<bool>(fight, "<Enabled>k__BackingField", false)) return;
    g.asked = clockNow;
    defence::arms::ready(body, 2);
    npcs::fight(g.id, s->player);
}

static void stroll(Guard& g, float dt) {
    auto& points = beatOf(g.post);
    if (!npcs::arrived(g.id) && g.wait < 40) return void(g.wait += dt);
    if (g.wait < 40) g.wait = 40 + (float)(rand() % 12);
    if ((g.wait += dt) < 60) return;
    g.wait = 0, g.step = (g.step + 1) % (int)points.size();
    npcs::walk(g.id, points[(size_t)g.step]);
}

static void sendAway() {
    for (auto& g : guards) npcs::remove(g.id);
    guards.clear();
}

void tick(const Frame&, bool on, float dt) {
    clockNow += dt;
    for (auto& b : beats)
        for (float& r : b.rest) r = std::max(0.f, r - dt);
    if (!on || !npcs::ready()) return sendAway();
    std::erase_if(guards, [](const Guard& g) {
        bool stays = npcs::exists(g.id) && road::watcher(posts[g.post].at) < 120;
        if (!stays) npcs::remove(g.id);
        return !stays;
    });
    int clock = il::value(il::call(il::singleton(il::cls("ScheduleOne.GameTime", "TimeManager")), "get_CurrentTime"), 1200);
    for (int i = 0; i < (int)std::size(posts); i++) {
        float near_ = road::watcher(posts[i].at);
        if (near_ > 80 || near_ < 20) continue;
        int here = (int)std::count_if(guards.begin(), guards.end(), [&](const Guard& g) { return g.post == i; }), resting = (beats[i].rest[0] > 0) + (beats[i].rest[1] > 0);
        if (here + resting < guardsAt(clock, posts[i].most)) hire(i);
    }
    bool any = std::any_of(guards.begin(), guards.end(), [](const Guard& g) { return g.temper.angry(); });
    auto all = any ? crime::suspects() : std::vector<crime::Suspect>{};
    for (auto& g : guards) {
        if (!npcs::object(g.id)) continue;
        if (g.temper.angry()) chase(g, all, dt);
        else stroll(g, dt);
    }
}

void leave() {
    guards.clear();
    for (auto& b : beats) b = {};
}
}
