#include "car_extra.hpp"
#include "car_seats.hpp"
#include "cars.hpp"
#include <cstring>

namespace cars::extra {
static constexpr const char *key = "leet.seats", *mark = "leet seat";
static constexpr int most = 4;
static DWORD strangerSince;

std::string codeOf(Object* vehicle) {
    std::string style = styleOf(vehicle);
    return style.empty() ? il::text(il::get<Object*>(vehicle, "vehicleCode", nullptr)) : style;
}

static uint64_t lobbyId() {
    Object* l = il::singleton(il::cls("ScheduleOne.Networking", "Lobby"));
    return l ? il::value(il::call(l, "get_LobbyID"), uint64_t(0)) : 0;
}
static Class* lobbies() { return il::cls("Steamworks", "SteamMatchmaking"); }
static bool hasSeats(uint64_t lobby, uint64_t who) { return il::text(il::callStatic(lobbies(), "GetLobbyMemberData", {&lobby, &who, il::str(key)})) == "1"; }

void share() {
    static DWORD looked;
    if (GetTickCount() - looked < 1000) return;
    looked = GetTickCount();
    uint64_t lobby = lobbyId(), me = lobby ? il::value(il::callStatic(il::cls("Steamworks", "SteamUser"), "GetSteamID"), uint64_t(0)) : 0;
    if (me && !hasSeats(lobby, me)) il::callStatic(lobbies(), "SetLobbyMemberData", {&lobby, il::str(key), il::str("1")});
}

static bool ask() {
    Object* players = nullptr;
    il::getStatic(il::cls("ScheduleOne.PlayerScripts", "Player"), "PlayerList", &players);
    uint64_t lobby = lobbyId();
    int count = lobby ? il::value(il::callStatic(lobbies(), "GetNumLobbyMembers", {&lobby}), 0) : 1;
    if ((int)il::list(players).size() > count) return false;
    for (int i = 0; lobby && i < count; i++) {
        uint64_t who = il::value(il::callStatic(lobbies(), "GetLobbyMemberByIndex", {&lobby, &i}), uint64_t(0));
        if (!who || !hasSeats(lobby, who)) return false;
    }
    return true;
}

bool everyone() {
    static DWORD asked;
    static bool known;
    if (!asked || GetTickCount() - asked > 500) asked = GetTickCount(), known = ask();
    return known;
}

static bool ours(Object* seat) { return il::text(il::call(seat, "get_name")) == mark; }

static int ownSeats(const std::vector<Object*>& seats) {
    int own = 0;
    for (Object* s : seats) own += il::alive(s) && !ours(s);
    return own;
}

static int open(Object* vehicle, const std::vector<Object*>& seats) {
    const seats::Cabin* cabin = seats::cabinLike(codeOf(vehicle));
    int own = ownSeats(seats), total = cabin ? (int)cabin->spots.size() : own;
    return std::min(seats::allowed(own, std::max(own, total), everyone()), (int)seats.size());
}

static void grow(Object* vehicle) {
    std::string code = il::text(il::get<Object*>(vehicle, "vehicleCode", nullptr));
    if (code != "cheetah" && code != "dinkler") return;
    il::Uncollected whole;
    std::vector<Object*> seats = il::array(il::get<Object*>(vehicle, "Seats", nullptr));
    if (seats.size() != 2 || !il::alive(seats[0]) || !il::alive(seats[1])) return;
    Class* type = il::classOf(seats[0]);
    Object* parent = il::call(transformOf(seats[0]), "get_parent");
    if (!il::alive(parent)) return;
    for (int i = 0; i < 2; i++) {
        Object* made = il::callStatic(il::cls("UnityEngine", "Object"), "Instantiate", {il::call(seats[i], "get_gameObject"), parent}, "Object,Transform");
        Object* seat = il::alive(made) ? il::call(made, "GetComponent", {il::typeOf(type)}, "Type") : nullptr;
        if (!il::alive(seat)) return logf("cars: %s keeps its two seats", code.c_str());
        il::call(made, "set_name", {il::str(mark)});
        il::write(seat, "isDriverSeat", false);
        Object* t = transformOf(seat);
        Vec3 at = il::value(il::call(t, "get_localPosition"), Vec3{});
        at.z -= 0.845f;
        il::call(t, "set_localPosition", {&at});
        seats.push_back(seat);
    }
    Object* array = il::newArray(type, most);
    if (!array) return;
    memcpy((char*)array + 0x20, seats.data(), most * sizeof(Object*)), il::stored(array, most * sizeof(Object*));
    il::setRef(vehicle, "Seats", array);
    static bool told;
    if (!told) told = true, logf("cars: room for two more in %s", code.c_str());
}

using VehicleFn = void (*)(Object*, Method*);
static VehicleFn originalAwake, originalHovered, originalInteracted;

static void onAwake(Object* self, Method* m) {
    grow(self);
    originalAwake(self, m);
}

static void limited(Object* self, Method* m, VehicleFn original) {
    Object* array = il::get<Object*>(self, "Seats", nullptr);
    std::vector<Object*> seats = il::array(array);
    int all = (int)seats.size(), free = all == most && ownSeats(seats) < all ? open(self, seats) : all;
    int32_t* length = array ? (int32_t*)((char*)array + 0x18) : nullptr;
    if (free < all) *length = free;
    original(self, m);
    if (free < all) *length = all;
}
static void onHovered(Object* self, Method* m) { limited(self, m, originalHovered); }
static void onInteracted(Object* self, Method* m) { limited(self, m, originalInteracted); }

void install() {
    static bool tried;
    if (tried) return;
    tried = true;
    Class* c = il::cls("ScheduleOne.Vehicles", "LandVehicle");
    bool hover = il::detour(il::code(il::method(c, "Hovered", 0)), (void*)onHovered, (void**)&originalHovered);
    bool use = il::detour(il::code(il::method(c, "Interacted", 0)), (void*)onInteracted, (void**)&originalInteracted);
    bool wake = hover && use && il::detour(il::code(il::method(c, "Awake", 0)), (void*)onAwake, (void**)&originalAwake);
    logf("cars: seat hooks %s", wake ? "ok" : "failed");
}

void step(const Frame& f) {
    share();
    Object* vehicle = il::get<Object*>(f.move, "<CurrentVehicle>k__BackingField", nullptr);
    if (!il::alive(vehicle) || everyone()) return void(strangerSince = 0);
    std::vector<Object*> seats = il::array(il::get<Object*>(vehicle, "Seats", nullptr));
    bool mine = false;
    for (Object* s : seats) mine |= il::alive(s) && ours(s) && il::get<Object*>(s, "Occupant", nullptr) == f.player;
    if (!mine) return void(strangerSince = 0);
    if (!strangerSince) strangerSince = GetTickCount();
    if (GetTickCount() - strangerSince < 5000) return;
    strangerSince = 0;
    logf("cars: somebody here has no back seats, stepping out");
    il::call(vehicle, "ExitVehicle");
}
}
