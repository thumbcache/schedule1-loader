#include "attach_items.hpp"
#include "attach_stage.hpp"
#include "inventory.hpp"
#include "inventory_slot.hpp"
#include "market.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <cmath>
#include <mutex>
#include <set>

namespace market {
static std::mutex guard;
static std::string wantedId;
static attach::stage::Pose wantedPose;
static bool showing;
static std::string posing;
static int frames;
static std::set<std::string> tried;
static std::map<std::string, Details> known;

void inspect(const std::string& id, const attach::stage::Pose& pose) {
    std::lock_guard g(guard);
    wantedId = id, wantedPose = pose;
}

static std::string text(const char* format, double value) {
    char out[48];
    snprintf(out, sizeof out, format, value);
    return out;
}

static void change(Details& d, const char* name, float factor) {
    int by = (int)std::lround((factor - 1) * 100);
    if (by) d.facts.push_back({name, (by > 0 ? "+" : "") + std::to_string(by) + "%"});
}

static std::string gunName(const std::string& id) {
    Object* def = weapons::findDefinition(id);
    return def ? il::text(il::call(def, "get_Name")) : "";
}

static void part(Details& d, const attach::Part& p) {
    std::set<std::string> seen;
    std::string guns;
    for (auto& s : attach::seats()) {
        if (!attach::fits(s.gun, p) || !seen.insert(s.gun).second) continue;
        if (std::string name = gunName(s.gun); !name.empty()) guns += (guns.empty() ? "" : ", ") + name;
    }
    const attach::Effect& e = p.effect;
    d.more = std::string(p.about) + (guns.empty() ? "" : " Fits " + guns + ".");
    if (e.zoom > 1) d.facts.push_back({"Zoom", text("%.0fx", e.zoom)});
    change(d, "Spread, aimed", e.aimedSpread), change(d, "Spread, hip", e.hipSpread);
    change(d, "Recoil", (e.climb + e.kick) / 2), change(d, "Damage", e.damage), change(d, "Range", e.range);
    change(d, "Noise", e.noise), change(d, "Time to aim", e.aimTime), change(d, "Reload time", e.reload);
}

static void gun(Details& d, const std::string& id) {
    weapons::shape(id);
    attach::Numbers n = attach::bareNumbers(id);
    d.facts.push_back({"Damage", text("%.0f", n.damage)});
    d.facts.push_back({"Range", text("%.0f m", n.range)});
    d.facts.push_back({"Magazine", std::to_string(n.magazine) + " rounds"});
    d.facts.push_back({"Spread, aimed", text("%.1f", n.minSpread)});
    d.facts.push_back({"Spread, hip", text("%.1f", n.maxSpread)});
    int fitting = (int)std::count_if(attach::parts().begin(), attach::parts().end(), [&](auto& p) { return p.slot != attach::Finish && attach::fits(id, p); });
    d.facts.push_back({"Parts that fit", std::to_string(fitting)});
}

static bool car(Details& d, const Good& g) {
    Object* manager = il::singleton(il::cls("ScheduleOne.Vehicles", "VehicleManager"));
    Object* made = manager ? il::call(manager, "GetVehiclePrefab", {il::str(carOf(g))}) : nullptr;
    if (!il::alive(made)) return false;
    Object* trunk = il::get<Object*>(made, "Storage", nullptr);
    d.facts.push_back({"Trunk", il::alive(trunk) ? std::to_string(il::get<int>(trunk, "SlotCount", 0)) + " slots" : "None"});
    if (float price = il::value(il::call(made, "get_VehiclePrice"), 0.f); price > 0) d.facts.push_back({"New from the dealer", text("$%.0f", price)});
    d.facts.push_back({"Police look for it", std::to_string(hotDays) + " days"});
    d.facts.push_back({"Colour", "You get what you get"});
    return true;
}

static void crate(Details& d) {
    d.more = "Three things from this pile, picked at random. You see what you got when you open it.";
    for (auto& g : goods())
        if (g.kind == Kind::Part || g.kind == Kind::Ammo)
            if (Object* def = weapons::findDefinition(g.id)) d.inside.push_back(inv::iconOf(nullptr, def));
}

Details detailsOf(const Good& g) {
    if (auto it = known.find(g.id); it != known.end()) return it->second;
    Details d;
    if (g.kind == Kind::Car && !car(d, g)) return d;
    if (g.kind == Kind::Gun) gun(d, g.id);
    if (g.kind == Kind::Crate) crate(d);
    if (const attach::Part* p = attach::partOf(g.id)) part(d, *p);
    if (g.id == "leet_break_tools") d = {"A pry bar and a thin blade in a case. Levers plain shop doors open twice as fast and gets you into the pharmacy. They are not used up.", {{"Work on a door", "3 s"}, {"Without tools", "6 s"}}, {}};
    if (g.kind == Kind::Ammo) {
        d.more = "Loose rounds. Hold the box and click to fill your magazines.";
        if (g.id == "leet_box_revolver") d.more = "Loose rounds. Hold the box and click to fill your cylinders.";
        if (g.id == "leet_box_shells") d.more = "Hold the box and click to take shells out.";
    }
    return known[g.id] = d;
}

static void stop() {
    if (std::exchange(showing, false)) attach::stage::close();
    posing.clear();
}

static void photograph(const View& v, float dt) {
    if (posing.empty())
        for (auto& s : v.stock)
            if (s.kind == Kind::Car && !inv::icons::known(s.id) && tried.insert(s.id).second) {
                posing = s.id, frames = 0;
                break;
            }
    if (posing.empty()) return stop();
    showing = true;
    attach::stage::show(posing, {35, -14, 1.1f}, dt);
    if (++frames == 10) inv::icons::offer(posing, attach::stage::texture(), {0.16f, 1}, {0.84f, 0});
    if (frames > 24) posing.clear();
}

void lookTick(const Frame& f) {
    std::string id;
    attach::stage::Pose pose;
    if (!screen().open) return inspect("", {}), stop();
    {
        std::lock_guard g(guard);
        id = wantedId, pose = wantedPose;
    }
    const Good* g = id.empty() ? nullptr : goodOf(id);
    if (!g || g->kind == Kind::Crate) return photograph(*view(), f.dt);
    posing.clear();
    showing = true;
    attach::stage::show(id, pose, f.dt);
}

void lookLeave() {
    stop();
    inspect("", {});
    tried.clear(), known.clear();
}
}
