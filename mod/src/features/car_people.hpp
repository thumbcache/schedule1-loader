#pragma once
#include "car_seats.hpp"

struct Object;

namespace cars::people {
bool eye(Object* vehicle, int seat, use::V& out);
int seatOf(Object* player, Object* vehicle);
void ownEyes(bool on);
}
