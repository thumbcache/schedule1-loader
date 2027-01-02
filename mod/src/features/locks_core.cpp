#include "locks_core.hpp"
#include "breakin_core.hpp"
#include "insides_core.hpp"
#include "loot_core.hpp"
#include <cstring>

namespace locks {
const std::vector<Tool> tools = {{"leet_break_tools", Bar}, {"leet_picks", Picks}, {"leet_picks_pro", Smith}, {"leet_pliers", Pliers}, {"leet_grinder", Grinder}};

bool strongShop(int shop) { return shop == 4 || shop == 5 || shop == 9; }
bool strongHome(int home) { return home >= 0 && home < (int)robbery::loot::homes.size() && robbery::loot::homes[home].wealth >= 20; }
bool strongRoom(const std::string& id) { return id == "courthouse" || id == "law_office" || id == "pharmacy"; }
bool shuttered(int shop) { return shop >= 0 && shop < (int)robbery::shops.size() && robbery::shops[shop].closes; }

Plan doorOf(int kit, bool strong, const std::string& force, const std::string& pick) {
    if (kit & Smith || (!strong && kit & Picks)) return {true, "Pick the lock", pick, Game::Pins, strong};
    if (strong) return {false, kit & Picks ? "This lock is too good for simple picks. It needs a locksmith set" : "A strong lock. It needs a locksmith set", "", Game::None, true};
    return {true, kit & Bar ? "Lever the door open" : "Force the door", kit & Bar ? pick : force, Game::None, false};
}
Plan safeOf(int kit, bool strong) {
    if (kit & Smith) return {true, "Listen for the combination", "", Game::Dial, strong};
    if (kit & Grinder) return {true, "Cut the safe open", "", Game::None, strong};
    return {false, "A locksmith set or an angle grinder opens this safe", "", Game::None, strong};
}
Plan shutterOf(int kit) {
    if (kit & Pliers) return {true, "Cut the padlock of the shutter", "snip", Game::None, false};
    if (kit & Grinder) return {true, "Cut through the shutter", "grind", Game::None, false};
    return {false, "The shutter is down. Cutting pliers or an angle grinder open it", "", Game::None, false};
}

Spot shackleOf(const Gate& g) {
    float s = std::sin(g.yaw), c = std::cos(g.yaw);
    return {g.at.x + c * shackle.x + s * shackle.z, g.at.y + shackle.y, g.at.z - s * shackle.x + c * shackle.z};
}

static bool sells(const insides::Inside& r) {
    return r.home < 0 && r.place.id != "pharmacy" && std::any_of(r.takes.begin(), r.takes.end(), [](auto& t) { return !std::strcmp(t.goods->kind, "till"); });
}

struct Door { Spot at; float yaw = 0, width = 1.3f; };

static Door roomDoor(const insides::Inside& r) {
    Door d;
    float x = 0, z = 0;
    for (auto& l : r.leaves) x += l.hinge.x, z += l.hinge.z;
    const insides::Leaf& first = r.leaves[0];
    float turn = first.yaw * 0.0174533f;
    places::Spot along{std::cos(turn), 0, -std::sin(turn)}, out{-along.z, 0, along.x};
    x /= r.leaves.size(), z /= r.leaves.size();
    if (r.leaves.size() == 1) x += along.x * 0.53f, z += along.z * 0.53f;
    if ((x - r.span.at.x) * out.x + (z - r.span.at.z) * out.z < 0) out = {-out.x, 0, -out.z};
    places::Spot w = places::toWorld(r.place, {x, first.hinge.y, z}), o = places::toWorld(r.place, {x + out.x, first.hinge.y, z + out.z});
    d.at = {w.x, w.y, w.z}, d.yaw = std::atan2(o.x - w.x, o.z - w.z), d.width = 1.15f * r.leaves.size() + 0.1f;
    return d;
}

static Door frontDoor(const breakin::Front& f, Spot door) {
    Door d;
    float across = (door.x - f.lock.x) * f.out.x + (door.z - f.lock.z) * f.out.z;
    d.at = {door.x - f.out.x * across, door.y, door.z - f.out.z * across}, d.yaw = std::atan2(f.out.x, f.out.z);
    return d;
}

static Spot ahead(const Door& d, float far_, float side, float high) {
    float s = std::sin(d.yaw), c = std::cos(d.yaw);
    return {d.at.x + s * far_ + c * side, d.at.y + high, d.at.z + c * far_ - s * side};
}

std::vector<Gate> gates() {
    std::vector<Gate> out;
    for (int i = 0; i < (int)robbery::shops.size(); i++)
        if (const breakin::Front* f = shuttered(i) ? breakin::frontOf(i, -1) : nullptr) {
            Door d = frontDoor(*f, robbery::shops[i].door);
            out.push_back({shutterKeys + i, ahead(d, 0.16f, 0, 0), d.yaw, d.width, i, -1});
        }
    for (int i = 0; i < (int)insides::rooms().size(); i++) {
        const insides::Inside& r = insides::rooms()[i];
        if (!sells(r) || r.leaves.empty()) continue;
        Door d = roomDoor(r);
        out.push_back({shutterKeys + 100 + i, ahead(d, 0.2f, 0, 0), d.yaw, d.width, -1, i});
    }
    return out;
}

static void addEyes(std::vector<Eye>& out, const Door& d, int shop, int room, int home) {
    constexpr float half = 3.1415927f;
    out.push_back({cameraKeys + (int)out.size(), ahead(d, 0.3f, d.width / 2 + 0.35f, 2.65f), d.yaw, shop, room, home, false});
    out.push_back({cameraKeys + (int)out.size(), ahead(d, -0.3f, d.width / 2 + 0.25f, 2.3f), d.yaw + half, shop, room, home, true});
}

std::vector<Eye> eyes() {
    std::vector<Eye> out;
    for (int i = 0; i < (int)robbery::shops.size(); i++)
        if (const breakin::Front* f = strongShop(i) ? breakin::frontOf(i, -1) : nullptr) addEyes(out, frontDoor(*f, robbery::shops[i].door), i, -1, -1);
    for (int i = 0; i < (int)insides::rooms().size(); i++) {
        const insides::Inside& r = insides::rooms()[i];
        if ((strongRoom(r.place.id) || strongHome(r.home)) && !r.leaves.empty()) addEyes(out, roomDoor(r), -1, i, r.home);
    }
    return out;
}

bool sees(const Eye& e, Spot body) {
    float x = body.x - e.at.x, z = body.z - e.at.z, away = std::hypot(x, z);
    if (away > (e.inside ? 11.f : 7.f) || std::fabs(body.y - e.at.y) > 4) return false;
    return away < 0.8f || (x * std::sin(e.yaw) + z * std::cos(e.yaw)) / away > 0.5f;
}

bool doneToday(const robbery::Ledger& l, int key, int day) {
    auto it = l.taken.find(key);
    return it != l.taken.end() && it->second == day;
}
void mark(robbery::Ledger& l, int key, int day) {
    std::erase_if(l.taken, [&](auto& e) { return e.first >= shutterKeys && e.second != day; });
    l.taken[key] = day;
}

static bool near(Spot a, Spot b, float reach) { return std::hypot(a.x - b.x, a.z - b.z) < reach && std::fabs(a.y - b.y) < 4; }

bool act(robbery::Board& b, const robbery::World& w, uint64_t who, const std::string& verb, int key, const robbery::Deed& d) {
    auto p = std::find_if(w.people.begin(), w.people.end(), [&](auto& x) { return x.who == who; });
    if (p == w.people.end() || p->down) return false;
    auto call = [&](Spot at, int chance, int stars, float delay) {
        bool seen = w.witness && w.witness(at);
        if (d.dice(100) < (seen ? 90 : chance)) d.call({robbery::Kind::Break, at, stars, seen ? 4.f : delay, seen, {who}});
    };
    if (verb == "snip" || verb == "grind") {
        for (auto& g : gates()) {
            if (g.key != key || !near(g.at, p->at, 4) || doneToday(b.loot, key, w.day)) continue;
            mark(b.loot, key, w.day);
            call(g.at, verb == "grind" ? 60 : 5, 1, verb == "grind" ? 14 : 25);
            return true;
        }
        return false;
    }
    if (verb == "blind" || verb == "cctv") {
        for (auto& e : eyes()) {
            if (e.key != key || !near(e.at, p->at, verb == "blind" ? 80 : 16) || doneToday(b.loot, key + blinded, w.day)) continue;
            if (verb == "blind") return mark(b.loot, key + blinded, w.day), true;
            if (doneToday(b.loot, key, w.day)) return false;
            mark(b.loot, key, w.day);
            d.note("A camera has you on tape. The police are on their way.");
            d.call({robbery::Kind::Break, e.at, 2, 9, true, {who}});
            return true;
        }
        return false;
    }
    if (verb == "botch") return call(p->at, 35, 1, 15), true;
    if (verb == "racket") return call(p->at, 60, 1, 12), true;
    return false;
}

static float part(unsigned seed, int step) {
    unsigned v = seed * 2654435761u + (unsigned)step * 40503u + 977;
    v ^= v >> 13, v *= 1274126177u, v ^= v >> 16;
    return float(v % 1000) / 1000;
}
int Play::steps() const { return game == Game::Dial ? strong ? 4 : 3 : strong ? 6 : 4; }
float Play::target(int step) const { return game == Game::Dial ? std::floor(part(seed, step) * 100) : 0.4f + part(seed, step) * 0.45f; }
float Play::slack() const { return game == Game::Dial ? strong ? 1.6f : 2.4f : strong ? 0.05f : 0.08f; }
static float around(float a, float b) {
    float d = std::fabs(a - b);
    return std::min(d, 100 - d);
}
float Play::heat() const { return game == Game::Dial && !over() ? std::clamp(1 - around(at, target(set)) / 16, 0.f, 1.f) : 0; }

void Play::pins(float dt, bool hold) {
    if (over()) return;
    if (!hold) out = false;
    if (hold && !out) {
        holding = true, lift += dt * (strong ? 0.62f : 0.48f) * (0.6f + lift);
        if (lift > 1) misses++, lift = 0, holding = false, out = true;
        return;
    }
    if (holding) {
        holding = false;
        if (std::fabs(lift - target(set)) <= slack()) return void((set++, lift = 0));
        if (lift > 0.12f) misses++;
    }
    lift = std::max(0.f, lift - dt * 2.5f);
}

void Play::dial(float dt, float way, bool press) {
    if (over()) return;
    turn += (way * 26 - turn) * std::min(1.f, dt * 7);
    at = std::fmod(at + turn * dt + 100, 100.f);
    if (!press) return;
    if (around(at, target(set)) <= slack()) set++;
    else misses++;
}
}
