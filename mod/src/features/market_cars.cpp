#include "game.hpp"
#include "garage.hpp"
#include "il2cpp.hpp"
#include "market.hpp"
#include "places.hpp"
#include "weapons.hpp"
#include <algorithm>
#include <cmath>
#include <deque>
#include <random>

namespace market {
struct Fresh { il::Held car; int colour = 0; float age = 0; };
static std::deque<Fresh> fresh;
static float quiet;

static Class* cPolice() { return il::cls("ScheduleOne.Police", "PoliceOfficer"); }
static Object* manager() { return il::singleton(il::cls("ScheduleOne.Vehicles", "VehicleManager")); }
static float apart(Vec3 a, Vec3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
static int colourOf(Object* car) { return il::value(il::call(car, "get_OwnedColor"), -1) + 100 * garage::paintOf(car); }

static Vec3 placeOf(Object* component) {
    Object* t = il::alive(component) ? il::call(component, "get_transform") : nullptr;
    return t ? il::value(il::call(t, "get_position"), Vec3{}) : Vec3{};
}

static std::string guidOf(Object* car) {
    int off = il::offset(il::classOf(car), "<GUID>k__BackingField");
    if (off <= 0) return {};
    char text[33] = {};
    bool any = false;
    for (int i = 0; i < 16; i++) {
        uint8_t b = ((const uint8_t*)car + off)[i];
        snprintf(text + i * 2, 3, "%02x", b), any |= b != 0;
    }
    return any ? text : "";
}

static std::vector<Object*> cars(const char* list) {
    Object* m = manager();
    std::vector<Object*> out = il::list(m ? il::get<Object*>(m, list, nullptr) : nullptr);
    std::erase_if(out, [](Object* o) { return !il::alive(o); });
    return out;
}

static std::string numberOf(Object* car) {
    int number = il::value(il::call(car, "get_ObjectId"), -1);
    return number < 0 ? "" : numbered(number);
}

bool isHotCar(const Board& board, Object* car, bool host) { return isHot(board, host ? guidOf(car) : numberOf(car)); }

Board forFriends(const Board& board) {
    std::map<std::string, std::string> names;
    if (!board.hot.empty())
        for (Object* car : cars("AllVehicles"))
            if (std::string guid = guidOf(car), number = numberOf(car); isHot(board, guid) && !number.empty()) names[guid] = number;
    return renamed(board, names);
}

static const places::Bay* freeBay() {
    static std::vector<places::Bay> all;
    all = places::bays();
    auto taken = cars("AllVehicles");
    for (auto& b : all)
        if (std::none_of(taken.begin(), taken.end(), [&](Object* c) { return apart(placeOf(c), b.at) < 2.6f; })) return &b;
    return nullptr;
}

bool yardFull() { return !freeBay(); }

bool dropCar(const std::string& code) {
    const places::Bay* bay = freeBay();
    if (!bay || !manager()) return false;
    Vec3 at{bay->at.x, bay->at.y + 0.35f, bay->at.z};
    float half = bay->yaw * 0.00872665f;
    Quat turn{0, std::sin(half), 0, std::cos(half)};
    bool mine = true;
    Object* made = il::call(manager(), "SpawnAndReturnVehicle", {il::str(code), &at, &turn, &mine});
    logf("market: stolen %s at the yard %s", code.c_str(), il::alive(made) ? "ok" : "failed");
    if (!il::alive(made)) return false;
    int colour = (int)(std::random_device{}() % 16);
    il::call(made, "SendOwnedColor", {&colour});
    fresh.push_back({{}, colour, 0});
    fresh.back().car.set(made);
    return true;
}

static void adopt(Board& board, int day, float dt) {
    std::erase_if(fresh, [&](Fresh& f) {
        std::string guid = il::alive(f.car.object) ? guidOf(f.car.object) : "";
        if (il::alive(f.car.object) && (f.age += dt) < 10 && (guid.empty() || colourOf(f.car.object) != f.colour)) return false;
        if (!guid.empty()) heat(board, guid, colourOf(f.car.object), day);
        f.car.set(nullptr);
        return true;
    });
}

void stealCar(Board& board, Object* car, int day) { heat(board, guidOf(car), colourOf(car), day); }

static bool sees(Object* officer, Object* player, Object* car, Vec3 at) {
    if (!il::value(il::call(officer, "get_IsConscious"), false) || !il::value(il::call(officer, "ShouldNoticeGeneralCrime", {player}), false)) return false;
    if (il::value(il::call(officer, "get_IgnorePlayers"), false)) return false;
    Object* mind = il::call(officer, "get_Awareness");
    Object* cone = il::alive(mind) ? il::get<Object*>(mind, "VisionCone", nullptr) : nullptr;
    bool through = false;
    return il::alive(cone) && il::value(il::call(cone, "IsPointWithinSight", {&at, &through, car}), false);
}

static Object* witness(Object* player, Object* car) {
    Vec3 at = placeOf(car);
    Object* all = nullptr;
    il::getStatic(cPolice(), "Officers", &all);
    Vec3 head{at.x, at.y + 1, at.z};
    for (Object* officer : il::list(all))
        if (il::alive(officer) && apart(placeOf(officer), at) < 22 && sees(officer, player, car, head)) return officer;
    return nullptr;
}

static void report(Object* player, Object* crimes, Object* officer) {
    int level = 2, quantity = 1;
    bool all = true;
    Object* crime = il::create(il::cls("ScheduleOne.Law", "Theft"));
    if (crime) il::call(crime, ".ctor"), il::call(crimes, "AddCrime", {crime, &quantity});
    il::call(crimes, "SetPursuitLevel", {&level});
    il::call(officer, "BeginFootPursuit_Networked", {il::str(il::text(il::call(player, "get_PlayerCode"))), &all});
    weapons::say("The police know this car is stolen. Get it painted.");
    logf("market: an officer noticed a stolen car");
}

static void watchPolice(const Board& board, bool host, float dt) {
    if ((quiet -= dt) > 0 || board.hot.empty()) return;
    Object* player = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "Local", &player);
    Object* crimes = il::alive(player) ? il::get<Object*>(player, "CrimeData", nullptr) : nullptr;
    if (!il::alive(crimes) || il::value(il::call(crimes, "get_CurrentPursuitLevel"), 0) != 0) return;
    for (Object* car : cars("AllVehicles")) {
        if (!il::get<bool>(car, "<LocalPlayerIsDriver>k__BackingField", false)) continue;
        if (!isHot(board, host ? guidOf(car) : numberOf(car))) return;
        if (Object* officer = witness(player, car)) report(player, crimes, officer), quiet = 60;
        return;
    }
}

static void forget(Board& board, int day) {
    if (board.hot.empty()) return;
    std::map<std::string, int> colours;
    for (Object* car : cars("AllVehicles"))
        if (std::string guid = guidOf(car); isHot(board, guid)) colours[guid] = colourOf(car);
    for (auto& h : std::vector<Hot>(board.hot)) {
        auto seen = colours.find(h.guid);
        if (cool(board, h.guid, seen == colours.end() ? h.colour : seen->second, day)) logf("market: a stolen car is clean now");
    }
}

void carsTick(Board& board, bool host, bool open, int day, float dt) {
    if (host) adopt(board, day, dt);
    if (host && open) forget(board, day);
    watchPolice(board, host, dt);
}

void carsLeave() {
    for (auto& f : fresh) f.car.set(nullptr);
    fresh.clear(), quiet = 0;
}
}
