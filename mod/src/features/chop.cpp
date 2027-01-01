#include "cars.hpp"
#include "garage.hpp"
#include "market.hpp"
#include "places.hpp"
#include "weapons.hpp"
#include <algorithm>

namespace garage {
static constexpr float yardRoom = 11;
static Object* pressed;

static bool atYard(Object* vehicle) {
    auto bays = places::bays();
    Vec3 at = placeOf(vehicle);
    return std::any_of(bays.begin(), bays.end(), [&](auto& b) { return apart(b.at, at) < yardRoom; });
}

static bool seatsFree(Object* vehicle) {
    if (il::get<bool>(vehicle, "_isOccupied", true) || il::value(il::call(vehicle, "get_CurrentPlayerOccupancy"), 1) > 0) return false;
    for (Object* npc : il::array(il::get<Object*>(vehicle, "<OccupantNPCs>k__BackingField", nullptr)))
        if (il::alive(npc)) return false;
    return true;
}

static bool empty(Object* vehicle) {
    Object* storage = il::get<Object*>(vehicle, "Storage", nullptr);
    if (!il::alive(storage)) return true;
    return il::value(il::call(storage, "get_ItemCount"), 1) == 0 && !il::alive(il::get<Object*>(storage, "<CurrentPlayerAccessor>k__BackingField", nullptr));
}

Scrap lookAt(Object* vehicle) {
    Scrap s;
    if (!il::alive(vehicle)) return s;
    const market::Good* good = market::goodOf("car_" + il::text(il::get<Object*>(vehicle, "vehicleCode", nullptr)));
    s.hot = market::hotCar(vehicle), s.owned = ownedCar(vehicle), s.ours = !cars::styleOf(vehicle).empty() || !good;
    s.atYard = atYard(vehicle), s.empty = empty(vehicle), s.seatsFree = seatsFree(vehicle);
    s.worth = worthOf(vehicle), s.cheapest = good ? good->price * 0.9f : 0, s.damage = carOf(vehicle).damage;
    return s;
}

static Object* stolenHere() {
    for (Object* v : vehicles())
        if (ownedCar(v) && market::hotCar(v) && atYard(v)) return v;
    return nullptr;
}

void chopTick(const Frame& f) {
    Object* manager = il::singleton(il::cls("ScheduleOne.Interaction", "InteractionManager"));
    Object* used = manager ? il::call(manager, "get_InteractedObject") : nullptr;
    if (used == pressed) return;
    pressed = used;
    if (!used || used != places::yardPrompt() || f.covered) return;
    if (!rulesNow().chop) return weapons::say("Nobody buys cars here right now.");
    if (Object* car = stolenHere()) return openScreen(car, true);
    weapons::say("They only take stolen cars. Park it in the yard first.");
}

void chopLeave() { pressed = nullptr; }
}
